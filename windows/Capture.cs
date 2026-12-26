using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.Drawing.Imaging;
using System.Linq;
using System.Runtime.InteropServices;
using System.Text;
using System.Windows.Forms;

namespace Emite {
    // Only used after identical JPEGs have been observed. Keep a single digest
    // and encoded slide, never an extra full-resolution bitmap.
    sealed class SlideCache {
        static readonly IntPtr Sha256=new IntPtr(0x41); // BCRYPT_SHA256_ALG_HANDLE (Windows 10+)
        [DllImport("bcrypt.dll")]
        static extern int BCryptHash(IntPtr algorithm,IntPtr secret,int secretSize,
            IntPtr pixels,int size,[Out] byte[] digest,int digestSize);
        byte[] previous,jpeg;
        // After the first comparison the session may already hold identical
        // bytes. Keep that array instead of retaining a second encoded image.
        public void ShareFrame(byte[] encoded,byte[] published) {
            if(encoded!=null && jpeg==encoded) jpeg=published;
        }
        Size size;
        bool magnified;

        public byte[] Encode(Bitmap image,bool zoom) {
            if(!zoom && image.Width<=1280 && image.Height<=800) return Session.Encode(image,false);
            var digest=new byte[32];
            var bounds=new Rectangle(Point.Empty,image.Size);
            var bits=image.LockBits(bounds,ImageLockMode.ReadOnly,PixelFormat.Format32bppArgb);
            bool valid;
            try {
                valid=bits.Stride==bounds.Width*4 &&
                    BCryptHash(Sha256,IntPtr.Zero,0,bits.Scan0,checked(bits.Stride*bounds.Height),digest,digest.Length)==0;
            } finally {image.UnlockBits(bits);}
            if(!valid) return Session.Encode(image,zoom);
            if(size==image.Size && magnified==zoom && previous!=null && previous.SequenceEqual(digest))
                return jpeg;
            jpeg=Session.Encode(image,zoom);
            previous=digest;
            size=image.Size;
            magnified=zoom;
            return jpeg;
        }
    }

    sealed class Capture {
        struct Rect { public int Left, Top, Right, Bottom; }
        delegate bool Visitor(IntPtr window, IntPtr param);
        [DllImport("user32.dll")] static extern bool EnumWindows(Visitor callback, IntPtr param);
        [DllImport("user32.dll")] static extern bool IsWindowVisible(IntPtr hwnd);
        [DllImport("user32.dll")] static extern bool IsIconic(IntPtr hwnd);
        [DllImport("user32.dll")] static extern bool GetWindowRect(IntPtr hwnd, out Rect bounds);
        [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr hwnd, out uint pid);
        [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern int GetWindowText(IntPtr hwnd,StringBuilder title,int size);
        [DllImport("user32.dll")] static extern bool PrintWindow(IntPtr hwnd, IntPtr dc, uint options);

        IntPtr handle;
        uint process;
        string label, display;
        public bool IsMonitor {get {return display!=null;}}
        public bool IsDisplay(string name) {return display==name;}
        public override string ToString() { return label; }

        public static IEnumerable<Capture> Sources(string monitor) {
            var sources=new List<Capture>();
            int i=0;
            foreach(var screen in Screen.AllScreens) {
                sources.Add(new Capture { display=screen.DeviceName,
                    label=monitor+" "+(++i)+"   ·   "+screen.Bounds.Width+" × "+screen.Bounds.Height });
            }
            int own=Process.GetCurrentProcess().Id;
            EnumWindows(delegate(IntPtr h,IntPtr p) {
                uint pid;
                GetWindowThreadProcessId(h,out pid);
                var title=new StringBuilder(240);
                if(pid!=own && IsWindowVisible(h) && !IsIconic(h) && GetWindowText(h,title,title.Capacity)>0)
                    sources.Add(new Capture {handle=h, process=pid, label=title.ToString()});
                return true;
            },IntPtr.Zero);
            return sources;
        }

        internal static Capture ForTestWindow(IntPtr window) {
            uint pid;
            GetWindowThreadProcessId(window, out pid);
            return new Capture {handle=window, process=pid};
        }

        public byte[] Read(bool zoom,SlideCache cache=null) {
            if(display!=null) {
                foreach(var screen in Screen.AllScreens) {
                    if(screen.DeviceName!=display) continue;
                    var r=screen.Bounds;
                    using(var image=new Bitmap(r.Width,r.Height)) {
                        using(var g=Graphics.FromImage(image)) g.CopyFromScreen(r.Location,Point.Empty,r.Size);
                        return cache==null?Session.Encode(image,zoom):cache.Encode(image,zoom);
                    }
                }
                return null;
            }
            uint pid;
            Rect b;
            GetWindowThreadProcessId(handle,out pid);
            if(pid!=process || !IsWindowVisible(handle) || IsIconic(handle) || !GetWindowRect(handle,out b)) return null;
            int w=b.Right-b.Left, h=b.Bottom-b.Top;
            if(w<1 || h<1 || (long)w*h>40000000) return null;
            // Never substitute desktop pixels if a single-window capture fails.
            using(var image=new Bitmap(w,h)) {
                using(var g=Graphics.FromImage(image)) {
                    var dc=g.GetHdc();
                    try { if(!PrintWindow(handle,dc,0)) return null; }
                    finally { g.ReleaseHdc(dc); }
                }
                return cache==null?Session.Encode(image,zoom):cache.Encode(image,zoom);
            }
        }
    }
}
