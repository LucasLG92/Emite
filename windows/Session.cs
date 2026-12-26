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

namespace Emite {
    // All clients share the same encoded frame. HLS uses a temporary rolling playlist when enabled.
    sealed class Session : IDisposable {
        readonly TcpListener server;
        readonly string route;
        readonly string host;
        readonly SemaphoreSlim slots = new SemaphoreSlim(48);
        readonly byte[] hidden;
        // Publish the revision and pixels together so a viewer cannot miss a privacy change.
        sealed class Frame {
            public readonly byte[] Data;
            public readonly int Id;
            public Frame(byte[] data,int id) {Data=data;Id=id;}
        }
        volatile Frame current;
        long lastViewer;
        readonly System.Diagnostics.Stopwatch age=System.Diagnostics.Stopwatch.StartNew();
        public bool HasViewer {
            get {
                long seen=Interlocked.Read(ref lastViewer);
                return seen!=0 && age.ElapsedMilliseconds-seen<5000;
            }
        }
        volatile bool stopped;
        Media media;
        bool frozen,muted;
        [DllImport("msvcrt.dll",CallingConvention=CallingConvention.Cdecl)]
        static extern int memcmp(byte[] left,byte[] right,UIntPtr length);
        public string MediaStatus {get {return media==null?"":media.Status;}}
        public void EnableMedia(string kind,string target,int port,bool audio) {
            media=new Media(kind,target,port,audio,Url,current.Data);
        }
        public void Freeze(bool value) {
            frozen=value;
            if(media!=null && value) media.Update(current.Data,true);
        }
        public void Mute(bool value) {
            muted=value;
            if(media!=null) media.Update(current.Data,IsSilent);
        }
        internal bool IsSilent {get {return muted || frozen || current.Data==hidden;}}
        public string Url { get; private set; }

        public Session(IPAddress address) {
            var key = new byte[24];
            using (var rng = RandomNumberGenerator.Create()) rng.GetBytes(key);
            route = "/" + BitConverter.ToString(key).Replace("-", "") + "/";
            hidden = Card();
            current = new Frame(hidden,0);
            server = new TcpListener(address, 0);
            server.Start(48);
            host = server.LocalEndpoint.ToString();
            Url = "http://" + host + route;
            new Thread(Accept) { IsBackground = true }.Start();
        }

        public static byte[] Encode(Bitmap source, bool zoom) {
            var factor = Math.Min(1.0, Math.Min(1280.0/source.Width, 800.0/source.Height));
            using (var scaled = new Bitmap(Math.Max(1, (int)(source.Width*factor)),
                                           Math.Max(1, (int)(source.Height*factor))))
            using (var g = Graphics.FromImage(scaled))
            using (var output = new MemoryStream()) {
                var rect = new Rectangle(0,0,source.Width,source.Height);
                if (zoom) rect.Inflate(-rect.Width/4, -rect.Height/4);
                g.InterpolationMode = InterpolationMode.HighQualityBilinear;
                g.DrawImage(source, new Rectangle(0,0,scaled.Width,scaled.Height), rect, GraphicsUnit.Pixel);
                scaled.Save(output, ImageFormat.Jpeg);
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

        public bool Show(byte[] bytes) {
            if(stopped) return false;
            var old=current;
            var next=bytes ?? hidden;
            bool changed=old.Data!=next && (next==hidden || old.Data==hidden ||
                old.Data.Length!=next.Length || memcmp(old.Data,next,(UIntPtr)next.Length)!=0);
            if(changed) current=new Frame(next,old.Id+1);
            if(media!=null) media.Update(current.Data,IsSilent);
            return changed;
        }
        public void Dispose() {
            stopped = true;
            current = new Frame(hidden,0);
            server.Stop();
            if(media!=null) media.Dispose();
        }

        void Accept() {
            while (!stopped) {
                try {
                    var client = server.AcceptTcpClient();
                    if (!slots.Wait(0)) { client.Close(); continue; }
                    ThreadPool.QueueUserWorkItem(delegate {
                        try { using (client) Serve(client); }
                        catch (IOException) {}
                        catch (SocketException) {}
                        catch (ObjectDisposedException) {}
                        finally { slots.Release(); }
                    });
                } catch (SocketException) { if (!stopped) Thread.Sleep(100); }
                  catch (ObjectDisposedException) { return; }
            }
        }

        void Serve(TcpClient client) {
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
            string file=path.StartsWith(route,StringComparison.Ordinal) ? path.Substring(route.Length) : null;
            byte[] body=null;
            string type="text/html; charset=utf-8";
            bool cors=false;
            FileStream asset=null;
            string revision="";
            bool unchanged=false;
            if(file=="frame") {
                if(first[0]=="GET") Interlocked.Exchange(ref lastViewer,age.ElapsedMilliseconds+1);
                var frame=current;
                unchanged=header.IndexOf("\r\nX-Emite-Frame: "+frame.Id+"\r\n",StringComparison.OrdinalIgnoreCase)>=0;
                revision="X-Emite-Frame: "+frame.Id+"\r\n";
                body=frame.Data;
                type="image/jpeg";
            } else if(file=="") {
                body=File.ReadAllBytes(Path.Combine(Media.Root,media==null?"frames.html":"viewer.html"));
            } else if(file!=null && media!=null) {
                asset=media.Open(file);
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
                if(stopped) return;
                var head=Encoding.ASCII.GetBytes(response);
                stream.Write(head,0,head.Length);
                if(first[0]!="GET" || unchanged || length==0) return;
                if(asset!=null) asset.CopyTo(stream,16384);
                else stream.Write(body,0,body.Length);
            }
        }
    }
}
