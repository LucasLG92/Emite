using System;
using System.Drawing;
using System.Drawing.Imaging;
using System.Drawing.Drawing2D;
using System.IO;
using System.Net;
using System.Net.Sockets;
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
        volatile byte[] current;
        volatile bool stopped;
        Media media;
        bool frozen;
        public string MediaStatus {get {return media==null?"":media.Status;}}
        public void EnableMedia(string kind,string target,int port,bool audio) {
            media=new Media(kind,target,port,audio,Url,current);
        }
        public void Freeze(bool value) {
            frozen=value;
            if(media!=null && value) media.Update(current,true);
        }
        public string Url { get; private set; }

        public Session(IPAddress address) {
            var key = new byte[24];
            using (var rng = RandomNumberGenerator.Create()) rng.GetBytes(key);
            route = "/" + BitConverter.ToString(key).Replace("-", "") + "/";
            hidden = Card();
            current = hidden;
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

        public void Show(byte[] bytes) {
            if(stopped) return;
            current=bytes ?? hidden;
            if(media!=null) media.Update(current,bytes==null || frozen);
        }
        public void Dispose() {
            stopped = true;
            current = hidden;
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

        const string Viewer = @"<!doctype html><meta charset=utf-8>
<meta name=viewport content='width=device-width,initial-scale=1'><title>Emite</title>
<style>body{margin:0;background:#10232a;color:#a6f1dc;font:18px system-ui;display:grid;place-items:center;height:100vh}
img{width:100%;height:100vh;object-fit:contain;position:absolute;background:#10232a}img[hidden]{display:none}</style>
<span>Emite · Waiting / En espera</span><img hidden alt='Emite'>
<script>let view=document.querySelector('img'),last=0;
function refresh(){const next=new Image();next.onload=()=>{last=Date.now();next.alt='Emite';view.replaceWith(next);view=next;setTimeout(refresh,160)};
next.onerror=()=>{view.hidden=true;setTimeout(refresh,1200)};next.src='frame?t='+Date.now()}
setInterval(()=>{if(Date.now()-last>3000)view.hidden=true},500);
document.onclick=()=>document.documentElement.requestFullscreen?.();refresh()</script>";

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
            if(file=="frame") {body=current; type="image/jpeg";}
            else if(file=="") body=media==null?Encoding.UTF8.GetBytes(Viewer):
                File.ReadAllBytes(Path.Combine(Media.Root,"viewer.html"));
            else if(file!=null && media!=null) {
                body=media.Read(file);
                type=file=="hls.min.js"?"application/javascript":file=="video.m3u8"?
                     "application/vnd.apple.mpegurl":"video/mp2t";
                cors=body!=null && file!="hls.min.js";
            }
            string code=body==null?"404 Not Found":"200 OK";
            if(body==null || first[0]=="OPTIONS") body=new byte[0];
            string response="HTTP/1.1 "+code+"\r\nContent-Type: "+type+"\r\n"+
                "Cache-Control: no-store\r\nReferrer-Policy: no-referrer\r\nX-Frame-Options: DENY\r\n"+
                (cors?"Access-Control-Allow-Origin: *\r\nAccess-Control-Allow-Headers: Range, Content-Type\r\nAccess-Control-Allow-Methods: GET, HEAD, OPTIONS\r\n":
                      "Cross-Origin-Resource-Policy: same-origin\r\n")+
                "Connection: close\r\nContent-Length: "+body.Length+"\r\n\r\n";
            if(stopped) return;
            var head=Encoding.ASCII.GetBytes(response);
            stream.Write(head,0,head.Length);
            if(first[0]=="GET") stream.Write(body,0,body.Length);
        }
    }
}
