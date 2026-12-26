using System;
using System.Drawing;
using System.Drawing.Imaging;
using System.Drawing.Drawing2D;
using System.IO;
using System.Net;
using System.Net.Sockets;
using System.Runtime.InteropServices;
using System.Security.Cryptography;
using System.Text;
using System.Threading;
using System.Threading.Tasks;

namespace Emite {
    // All clients share the same encoded frame. HLS uses a temporary rolling playlist when enabled.
    sealed class Session : IDisposable {
        readonly TcpListener server;
        sealed class Invitation {
            public readonly string Route=NewRoute();
            public long LastViewer;
        }
        volatile Invitation audience=new Invitation();
        readonly string receiverRoute=NewRoute();
        readonly string host;
        readonly SemaphoreSlim slots = new SemaphoreSlim(48);
        readonly byte[] hidden;
        // Publish the revision and pixels together so a viewer cannot miss a privacy change.
        sealed class Frame {
            public readonly byte[] Data;
            public readonly int Id;
            public readonly bool Silent;
            public Frame(byte[] data,int id,bool silent=true) {Data=data;Id=id;Silent=silent;}
        }
        volatile Frame current;
        readonly object updates=new object();
        // Keep 16 HTTP slots available for new connections and media requests.
        readonly SemaphoreSlim waitingFrames=new SemaphoreSlim(32);
        TaskCompletionSource<bool> frameChanged;
        internal int PendingFrames {get {return 32-waitingFrames.CurrentCount;}}

        void WakeViewers() {
            TaskCompletionSource<bool> signal;
            lock(updates) {signal=frameChanged;frameChanged=null;}
            if(signal!=null) signal.TrySetResult(true);
        }

        async Task WaitForChange(Frame seen,Invitation link) {
            if(!waitingFrames.Wait(0)) return;
            try {
                Task changed;
                lock(updates) {
                    if(stopped || seen!=current || link!=audience) return;
                    if(frameChanged==null)
                        frameChanged=new TaskCompletionSource<bool>(TaskCreationOptions.RunContinuationsAsynchronously);
                    changed=frameChanged.Task;
                }
                await Task.WhenAny(changed,Task.Delay(1000));
            } finally {waitingFrames.Release();}
        }
        internal byte[] PublishedFrame {get {return current.Data;}}
        readonly Func<long> milliseconds;
        volatile bool web;
        bool webAudio;
        public bool HasViewer {
            get {
                var link=audience;
                if(link==null) return false;
                long seen=Interlocked.Read(ref link.LastViewer);
                return seen!=0 && milliseconds()+1-seen<(web?30000:5000);
            }
        }
        volatile bool stopped;
        volatile Media media;
        bool frozen,muted;
        [DllImport("msvcrt.dll",CallingConvention=CallingConvention.Cdecl)]
        static extern int memcmp(byte[] left,byte[] right,UIntPtr length);
        // Called by the UI thread, which also owns worker start/stop.
        internal IntPtr WorkerHandle {get {return media==null?IntPtr.Zero:media.ProcessHandle;}}
        public string MediaStatus {get {return media==null?"":media.Status;}}
        public void EnableMedia(string kind,string target,int port,bool audio) {
            media=new Media(kind,target,port,audio,ReceiverUrl,current.Data);
        }
        public void EnableWeb(bool audio) {
            webAudio=audio;
            web=true;
        }
        // Only the UI thread starts or disposes workers. HTTP readers signal demand
        // on their own invitation and use a local reference during each request.
        public void RefreshWeb() {
            if(!web || stopped) return;
            if(HasViewer) {
                if(media==null) {
                    EnableMedia("web","-",0,webAudio);
                    media.Update(current.Data,IsSilent);
                }
            } else if(media!=null) {
                var previous=media;
                media=null;
                previous.Dispose();
            }
        }
        public void Freeze(bool value) {
            frozen=value;
            if(media!=null && value) media.Update(current.Data,true);
        }
        public void Mute(bool value) {
            muted=value;
            if(media!=null) media.Update(current.Data,IsSilent);
        }
        internal bool IsSilent {get {return muted || frozen || current.Silent;}}
        public bool IsOpen {get {return audience!=null;}}
        public string Url {
            get {
                var link=audience;
                return link==null?null:"http://"+host+link.Route;
            }
        }
        internal string ReceiverUrl {get {return "http://"+host+receiverRoute;}}

        static string NewRoute() {
            var key=new byte[24];
            using(var rng=RandomNumberGenerator.Create()) rng.GetBytes(key);
            return "/"+BitConverter.ToString(key).Replace("-","")+"/";
        }

        public void ReplaceInvitation(bool open) {
            audience=open?new Invitation():null;
            WakeViewers();
            // End an on-demand worker immediately. Cast and AirPlay keep playing.
            if(web && media!=null) {
                var old=media;
                media=null;
                old.Dispose();
            }
        }

        public Session(IPAddress address):this(address,null) {}

        internal Session(IPAddress address,Func<long> clock) {
            var age=System.Diagnostics.Stopwatch.StartNew();
            milliseconds=clock ?? (()=>age.ElapsedMilliseconds);
            hidden = Card();
            current = new Frame(hidden,0);
            server = new TcpListener(address, 0);
            server.Start(48);
            host = server.LocalEndpoint.ToString();
            new Thread(Accept) { IsBackground = true }.Start();
        }

        public static byte[] Encode(Bitmap source, bool zoom) {
            var factor = Math.Min(1.0, Math.Min(1280.0/source.Width, 800.0/source.Height));
            if(!zoom && factor==1.0) return Jpeg(source);
            using (var scaled = new Bitmap(Math.Max(1, (int)(source.Width*factor)),
                                           Math.Max(1, (int)(source.Height*factor))))
            using (var g = Graphics.FromImage(scaled)) {
                var rect = new Rectangle(0,0,source.Width,source.Height);
                if (zoom) rect.Inflate(-rect.Width/4, -rect.Height/4);
                g.InterpolationMode = InterpolationMode.HighQualityBilinear;
                g.DrawImage(source, new Rectangle(0,0,scaled.Width,scaled.Height), rect, GraphicsUnit.Pixel);
                return Jpeg(scaled);
            }
        }

        static byte[] Jpeg(Bitmap image) {
            using(var output = new MemoryStream()) {
                image.Save(output, ImageFormat.Jpeg);
                return output.ToArray();
            }
        }

        static byte[] Card() {
            using (var image = new Bitmap(800,450))
            using (var g = Graphics.FromImage(image))
            using (var font = new Font("Segoe UI", 30, FontStyle.Bold)) {
                g.Clear(Color.FromArgb(16,35,42));
                g.DrawString("Emite   /   II",font,Brushes.Aquamarine,250,195);
                return Encode(image,false);
            }
        }

        public bool Show(byte[] bytes,bool privateCard=false) {
            if(stopped) return false;
            var old=current;
            var next=bytes ?? hidden;
            bool silent=privateCard || bytes==null;
            bool changed=old.Silent!=silent || (old.Data!=next && (next==hidden || old.Data==hidden ||
                old.Data.Length!=next.Length || memcmp(old.Data,next,(UIntPtr)next.Length)!=0));
            if(changed) {
                current=new Frame(next,old.Id+1,silent);
                WakeViewers();
            }
            if(media!=null) media.Update(current.Data,IsSilent);
            return changed;
        }
        public void Dispose() {
            stopped = true;
            current = new Frame(hidden,0);
            WakeViewers();
            server.Stop();
            if(media!=null) media.Dispose();
        }

        void Accept() {
            while (!stopped) {
                try {
                    var client = server.AcceptTcpClient();
                    if (!slots.Wait(0)) { client.Close(); continue; }
                    ThreadPool.QueueUserWorkItem(async delegate {
                        try { using (client) await Serve(client); }
                        catch (IOException) {}
                        catch (SocketException) {}
                        catch (ObjectDisposedException) {}
                        finally { slots.Release(); }
                    });
                } catch (SocketException) { if (!stopped) Thread.Sleep(100); }
                  catch (ObjectDisposedException) { return; }
            }
        }

        async Task Serve(TcpClient client) {
            client.ReceiveTimeout = 2500;
            client.SendTimeout = 2500;
            var stream = client.GetStream();
            var buffer = new byte[8192];
            int count=0;
            string header;
            do {
                int n=stream.Read(buffer,count,buffer.Length-count);
                if(n==0 || stopped) return;
                count+=n;
                header=Encoding.ASCII.GetString(buffer,0,count);
            } while (!header.Contains("\r\n\r\n") && count<buffer.Length);
            var first=header.Split('\r')[0].Split(' ');
            bool ok = first.Length==3 && (first[0]=="GET" || first[0]=="HEAD" || first[0]=="OPTIONS") &&
                header.IndexOf("\r\nHost: "+host+"\r\n",StringComparison.OrdinalIgnoreCase)>=0;
            string path=ok ? first[1].Split('?')[0] : "";
            var link=audience;
            bool receiver=!web && media!=null && path.StartsWith(receiverRoute,StringComparison.Ordinal);
            string file=receiver ? path.Substring(receiverRoute.Length) :
                link!=null && path.StartsWith(link.Route,StringComparison.Ordinal)?path.Substring(link.Route.Length):null;
            if(receiver && file!="video.m3u8" && !file.EndsWith(".ts",StringComparison.Ordinal)) file=null;
            byte[] body=null;
            string type="text/html; charset=utf-8";
            bool cors=false;
            FileStream asset=null;
            string revision="";
            bool unchanged=false;
            if(file=="frame") {
                if(first[0]=="GET" && !web) Interlocked.Exchange(ref link.LastViewer,milliseconds()+1);
                var frame=current;
                unchanged=header.IndexOf("\r\nX-Emite-Frame: "+frame.Id+"\r\n",StringComparison.OrdinalIgnoreCase)>=0;
                if(unchanged && !web && first[0]=="GET" &&
                   header.IndexOf("\r\nX-Emite-Wait: 1\r\n",StringComparison.OrdinalIgnoreCase)>=0) {
                    await WaitForChange(frame,link);
                    if(stopped || link!=audience) return;
                    var latest=current;
                    unchanged=frame==latest;
                    frame=latest;
                }
                revision="X-Emite-Frame: "+frame.Id+"\r\n";
                body=frame.Data;
                type="image/jpeg";
            } else if(file=="") {
                body=File.ReadAllBytes(Path.Combine(Media.Root,web || media!=null?"viewer.html":"frames.html"));
            } else if(file=="watch.js" || file=="player.css" || file=="join.css") {
                asset=File.OpenRead(Path.Combine(Media.Root,file));
                type=file=="watch.js"?"application/javascript":"text/css";
            } else if(web && file=="hls.min.js") {
                asset=File.OpenRead(Path.Combine(Media.Root,file));
                type="application/javascript";
            } else if(file!=null && (web || media!=null)) {
                if(web && file=="video.m3u8" && first[0]=="GET") {
                    Interlocked.Exchange(ref link.LastViewer,milliseconds()+1);
                    // Wait asynchronously for the first complete playlist, not on the UI
                    // thread. Other viewers join the same encoder during startup.
                    for(int i=0;i<100 && !stopped && link==audience;i++) {
                        var worker=media;
                        if(worker!=null && worker.State!="STARTING") break;
                        await Task.Delay(100);
                    }
                    if(stopped) return;
                }
                var active=media;
                if(active!=null) asset=active.Open(file);
                if(web && asset!=null && first[0]=="GET")
                    Interlocked.Exchange(ref link.LastViewer,milliseconds()+1);
                type=file=="hls.min.js"?"application/javascript":file=="video.m3u8"?
                     "application/vnd.apple.mpegurl":"video/mp2t";
                cors=asset!=null && file!="hls.min.js";
            }
            using(asset) {
                bool found=body!=null || asset!=null;
                string code=!found?"404 Not Found":unchanged?"204 No Content":"200 OK";
                long length=!found || first[0]=="OPTIONS"?0:asset!=null?asset.Length:body.Length;
                string response="HTTP/1.1 "+code+"\r\nContent-Type: "+type+"\r\n"+revision+
                    "Cache-Control: no-store\r\nReferrer-Policy: no-referrer\r\nX-Frame-Options: DENY\r\n"+
                    (cors?"Access-Control-Allow-Origin: *\r\nAccess-Control-Allow-Headers: Range, Content-Type\r\nAccess-Control-Allow-Methods: GET, HEAD, OPTIONS\r\n":
                          "Cross-Origin-Resource-Policy: same-origin\r\n")+
                    (unchanged?"":"Content-Length: "+length+"\r\n")+"Connection: close\r\n\r\n";
                if(stopped || (!receiver && link!=audience)) return;
                var head=Encoding.ASCII.GetBytes(response);
                stream.Write(head,0,head.Length);
                if(first[0]!="GET" || unchanged || length==0) return;
                if(asset!=null) asset.CopyTo(stream,16384);
                else stream.Write(body,0,body.Length);
            }
        }
    }
}
