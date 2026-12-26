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
    // Monitor capture can read just the zoomed rectangle. PrintWindow must
    // still render its own full bitmap, so the two paths use different inputs
    // but produce the same output dimensions.
    struct Viewport {
        public readonly Rectangle Region;
        public readonly Size Output;
        public const int Center=4;
        public Viewport(Size size,bool zoom,int zone=Center) {
            if(zone<0 || zone>8) throw new ArgumentOutOfRangeException("zone");
            int dx=zoom?size.Width/4:0, dy=zoom?size.Height/4:0;
            Region=new Rectangle(dx*(zone%3),dy*(zone/3),size.Width-2*dx,size.Height-2*dy);
            double scale=Math.Min(1.0,Math.Min(1280.0/size.Width,800.0/size.Height));
            Output=new Size(Math.Max(1,(int)(size.Width*scale)),Math.Max(1,(int)(size.Height*scale)));
        }
        public Rectangle Input(Bitmap image) {
            return image.Size==Region.Size?new Rectangle(Point.Empty,Region.Size):Region;
        }
    }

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
        Viewport previousView;

        public byte[] Encode(Bitmap image,bool zoom) {
            return Encode(image,new Viewport(image.Size,zoom));
        }

        public byte[] Encode(Bitmap image,Viewport view) {
            if(view.Region.Size==image.Size && image.Size==view.Output) return Session.Encode(image,view);
            var digest=new byte[32];
            var bounds=new Rectangle(Point.Empty,image.Size);
            var bits=image.LockBits(bounds,ImageLockMode.ReadOnly,PixelFormat.Format32bppArgb);
            bool valid;
            try {
                valid=bits.Stride==bounds.Width*4 &&
                    BCryptHash(Sha256,IntPtr.Zero,0,bits.Scan0,checked(bits.Stride*bounds.Height),digest,digest.Length)==0;
            } finally {image.UnlockBits(bits);}
            if(!valid) return Session.Encode(image,view);
            if(size==image.Size && previousView.Region==view.Region && previousView.Output==view.Output &&
               previous!=null && previous.SequenceEqual(digest))
                return jpeg;
            jpeg=Session.Encode(image,view);
            previous=digest;
            size=image.Size;
            previousView=view;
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

        internal static Capture ForTestWindow(IntPtr window,string title="") {
            uint pid;
            GetWindowThreadProcessId(window, out pid);
            return new Capture {handle=window, process=pid, label=title};
        }

        public byte[] Read(bool zoom,SlideCache cache=null,int zone=Viewport.Center) {
            if(display!=null) {
                foreach(var screen in Screen.AllScreens) {
                    if(screen.DeviceName!=display) continue;
                    var r=screen.Bounds;
                    var view=new Viewport(r.Size,zoom,zone);
                    var area=view.Region;
                    area.Offset(r.Location);
                    using(var image=new Bitmap(area.Width,area.Height)) {
                        using(var g=Graphics.FromImage(image)) g.CopyFromScreen(area.Location,Point.Empty,area.Size);
                        return cache==null?Session.Encode(image,view):cache.Encode(image,view);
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
                var view=new Viewport(image.Size,zoom,zone);
                return cache==null?Session.Encode(image,view):cache.Encode(image,view);
            }
        }
    }
}
