using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.Runtime.InteropServices;
using System.Text;
using System.Windows.Forms;

namespace Emite {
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

        public byte[] Read(bool zoom) {
            if(display!=null) {
                foreach(var screen in Screen.AllScreens) {
                    if(screen.DeviceName!=display) continue;
                    var r=screen.Bounds;
                    using(var image=new Bitmap(r.Width,r.Height))
                    using(var g=Graphics.FromImage(image)) {
                        g.CopyFromScreen(r.Location,Point.Empty,r.Size);
                        return Session.Encode(image,zoom);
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
            using(var image=new Bitmap(w,h))
            using(var g=Graphics.FromImage(image)) {
                var dc=g.GetHdc();
                try { if(!PrintWindow(handle,dc,0)) return null; }
                finally { g.ReleaseHdc(dc); }
                return Session.Encode(image,zoom);
            }
        }
    }
}
