using System;
using System.Diagnostics;
using System.IO;
using System.Net;
using System.Text;
using System.Threading;
using System.Windows.Forms;
using System.Drawing;
using System.Runtime.InteropServices;

namespace Emite {
    sealed class Media : IDisposable {
        internal static readonly string Root=Path.Combine(AppDomain.CurrentDomain.BaseDirectory,"runtime");
        readonly Process child;
        readonly string dir;
        readonly Thread writer;
        readonly AutoResetEvent updated=new AutoResetEvent(false);
        volatile bool ended;
        volatile Tuple<byte[],bool> latest;

        internal volatile string State="STARTING";
        public static ProcessStartInfo Command(string args) {
            return new ProcessStartInfo {
                FileName=Path.Combine(Root,"python.exe"),
                Arguments="-B -u -X utf8 \""+Path.Combine(Root,"media.py")+"\" "+args,
                UseShellExecute=false, CreateNoWindow=true, RedirectStandardInput=true,
                RedirectStandardOutput=true, StandardOutputEncoding=Encoding.UTF8,
                RedirectStandardError=true
            };
        }

        public Media(string kind, string target, int port, bool audio, string url, byte[] initial) {
            dir=Path.Combine(Path.GetTempPath(),"Emite-"+Guid.NewGuid().ToString("N"));
            Directory.CreateDirectory(dir);
            var info=Command("");
            info.WorkingDirectory=dir;
            latest=Tuple.Create(initial,true);
            child=new Process {StartInfo=info};
            child.OutputDataReceived+=delegate(object sender,DataReceivedEventArgs e) {
                if(e.Data!=null && !ended) State=e.Data;
            };
            child.ErrorDataReceived+=delegate(object sender,DataReceivedEventArgs e) {
                if(e.Data!=null && !ended) Debug.WriteLine(e.Data);
            };
            try {
                child.Start();
                child.BeginOutputReadLine();
                child.BeginErrorReadLine();
            } catch {child.Dispose();Directory.Delete(dir);throw;}
            writer=new Thread(delegate() {
                try {
                    using(var pipe=new BinaryWriter(child.StandardInput.BaseStream)) {
                        pipe.Write(Encoding.ASCII.GetBytes(kind+" "+target+" "+port+" "+(audio?"1":"0")+" "+url+"video.m3u8\n"));
                        byte[] sent=null;
                        bool lastMute=false;
                        while(!ended && !child.HasExited) {
                            var item=latest; var image=item.Item1;
                            bool silent=item.Item2;
                            if(sent!=image || silent!=lastMute) {
                                pipe.Write(image.Length);
                                pipe.Write(silent);
                                pipe.Write(image);
                                pipe.Flush();
                                sent=image; lastMute=silent;
                            }
                            updated.WaitOne(1000);
                        }
                    }
                } catch(IOException) {}
                  catch(InvalidOperationException) {}
            }) {IsBackground=true};
            writer.Start();
        }
        internal IntPtr ProcessHandle {get {return child.Handle;}}
        public string Status {
            get {
                if(!ended && child.HasExited && State!="NO_AUDIO") return "MEDIA_ERROR";
                return State;
            }
        }
        public void Update(byte[] image,bool muted) {
            var old=latest;
            if(old.Item1==image && old.Item2==muted) return;
            latest=Tuple.Create(image,muted);
            updated.Set();
        }
        // The HLS worker publishes segments and playlists by atomic rename. Keep the
        // opened version alive for this request, without copying it into the managed heap.
        public FileStream Open(string file) {
            bool library=file=="hls.min.js";
            if(!library && file!="video.m3u8" && !System.Text.RegularExpressions.Regex.IsMatch(file,@"\Apart[0-9]{1,10}\.ts\z"))
                return null;
            try {
                return new FileStream(Path.Combine(library?Root:dir,file), FileMode.Open, FileAccess.Read,
                                      FileShare.ReadWrite | FileShare.Delete);
            } catch(IOException) {return null;}
        }

        public void Dispose() {
            if(ended) return;
            ended=true;
            updated.Set();
            // Keep the UI responsive while the receiver acknowledges Stop.
            new Thread(delegate() {
                if(!child.WaitForExit(7000)) {
                    try {child.Kill();} catch(InvalidOperationException) {}
                    child.WaitForExit(2000);
                }
                if(writer.Join(1000)) updated.Dispose();
                child.Dispose();
                for(int n=0;n<10;n++) {
                    try { Directory.Delete(dir,true);return; }
                    catch(IOException) {Thread.Sleep(100);}
                    catch(UnauthorizedAccessException) {Thread.Sleep(100);}
                }
            }).Start();
        }
    }

    sealed class Projection : Form {
        [DllImport("user32.dll")] static extern void keybd_event(byte key, byte scan, uint flags, UIntPtr extra);
        internal static void Connect() {
            // Invoke the system's Win+K device chooser only on a user click.
            keybd_event(0x5B,0,0,UIntPtr.Zero);
            keybd_event(0x4B,0,0,UIntPtr.Zero);
            keybd_event(0x4B,0,2,UIntPtr.Zero);
            keybd_event(0x5B,0,2,UIntPtr.Zero);
        }
        public Projection(Rectangle bounds) {
            FormBorderStyle=FormBorderStyle.None;
            StartPosition=FormStartPosition.Manual;
            Bounds=bounds;
            ShowInTaskbar=false;
            BackColor=Color.Black;
            BackgroundImageLayout=ImageLayout.Zoom;
            DoubleBuffered=true;
            TopMost=true;
        }
        protected override bool ShowWithoutActivation {get {return true;}}
        public void Frame(byte[] data) {
            var old=BackgroundImage;
            if(data==null) BackgroundImage=null;
            else using(var stream=new MemoryStream(data))
                 using(var image=Image.FromStream(stream)) BackgroundImage=new Bitmap(image);
            if(old!=null) old.Dispose();
        }
        protected override void Dispose(bool disposing) {
            if(disposing && BackgroundImage!=null) Frame(null);
            base.Dispose(disposing);
        }
    }
}
