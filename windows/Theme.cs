using System;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Windows.Forms;
using System.Runtime.InteropServices;

namespace Emite {
    static class Theme {
        // Match the Antigravity Obsidian window, view and selection surfaces.
        public static bool Light {get; private set;}
        public static Color Ink,Card,Side,Line,Text,Muted,Dim,Chosen,Accent,Red,Danger,Track;
        static Theme() {Apply(false);}
        static Color Gray(int value) {return Color.FromArgb(value,value,value);}
        public static void Apply(bool light) {
            Light=light;
            Ink=Gray(light?250:23);
            Side=Gray(light?255:28);
            Card=Gray(light?255:34);
            Line=Gray(light?215:53);
            Text=Gray(light?25:230);
            Muted=Gray(light?86:184);
            Dim=Gray(light?237:46);
            Chosen=Gray(light?232:55);
            Accent=Gray(light?32:230);
            Track=Gray(light?165:82);
            Red=light?Color.FromArgb(153,35,35):Color.FromArgb(255,154,149);
            Danger=light?Color.FromArgb(253,232,232):Color.FromArgb(59,42,42);
        }
        public static void Mark(Graphics g,int x,int y) {
            g.SmoothingMode=SmoothingMode.AntiAlias;
            using(var pen=new Pen(Accent,2.4f)) {
                pen.StartCap=pen.EndCap=LineCap.Round;
                pen.LineJoin=LineJoin.Round;
                g.DrawLines(pen,new[]{new Point(x+1,y+17),new Point(x+1,y+2),new Point(x+29,y+2),
                    new Point(x+29,y+21),new Point(x+21,y+21)});
                g.DrawArc(pen,x-13,y+11,28,28,270,90);
                g.DrawArc(pen,x-7,y+17,16,16,270,90);
            }
            using(var brush=new SolidBrush(Accent)) g.FillEllipse(brush,x,y+22,4,4);
        }
        public static Font Font(int size,bool bold=false) {
            return new Font("Segoe UI",size,bold?FontStyle.Bold:FontStyle.Regular,GraphicsUnit.Pixel);
        }
        public static void Box(Graphics g,Rectangle bounds,int r,Color fill,Color? border=null) {
            int d=r*2;
            bounds.Width--;bounds.Height--;
            using(var path=new GraphicsPath()) {
                path.AddArc(bounds.X,bounds.Y,d,d,180,90);
                path.AddArc(bounds.Right-d,bounds.Y,d,d,270,90);
                path.AddArc(bounds.Right-d,bounds.Bottom-d,d,d,0,90);
                path.AddArc(bounds.X,bounds.Bottom-d,d,d,90,90);
                path.CloseFigure();
                g.SmoothingMode=SmoothingMode.AntiAlias;
                using(var brush=new SolidBrush(fill)) g.FillPath(brush,path);
                if(border.HasValue) using(var pen=new Pen(border.Value)) g.DrawPath(pen,path);
            }
        }
        public static void Draw(Graphics g,string value,Rectangle bounds,Color color,int size,
                                bool bold=false,bool center=false,bool icon=false) {
            using(var font=icon?new Font("Segoe MDL2 Assets",size,FontStyle.Regular,GraphicsUnit.Pixel):Font(size,bold)) {
                var flags=TextFormatFlags.NoPrefix|TextFormatFlags.SingleLine|TextFormatFlags.VerticalCenter|
                          TextFormatFlags.EndEllipsis|TextFormatFlags.NoPadding;
                if(center) flags|=TextFormatFlags.HorizontalCenter;
                TextRenderer.DrawText(g,value,font,bounds,color,flags);
            }
        }
        public static Label Label(Control owner,int x,int y,int w,int h,string text,int size=14,bool bold=false) {
            var label=new Label {Text=text, Bounds=new Rectangle(x,y,w,h),AutoEllipsis=true,
                ForeColor=bold?Text:Muted, Font=Font(size,bold),TextAlign=ContentAlignment.MiddleLeft,UseMnemonic=false};
            owner.Controls.Add(label);
            return label;
        }
        public static void Drag(Form form,Control surface) {
            surface.MouseDown+=delegate(object sender,MouseEventArgs e) {
                if(e.Button!=MouseButtons.Left) return;
                ReleaseCapture();
                SendMessage(form.Handle,0xA1,(IntPtr)2,IntPtr.Zero);
            };
        }
        [DllImport("user32.dll")] static extern bool ReleaseCapture();
        [DllImport("user32.dll")] static extern IntPtr SendMessage(IntPtr h,int m,IntPtr w,IntPtr l);
    }

    sealed class Tile : Button {
        internal string Glyph="",Sub="",Style="";
        internal bool Selected;
        internal int? GridZone;
        bool hover;
        internal Action Run;
        public Tile(Control parent,int x,int y,int w,int h,string glyph,string style,Action action) {
            Bounds=new Rectangle(x,y,w,h);
            Text="";
            BackColor=parent.BackColor;
            Glyph=glyph;Style=style;Run=action;
            Cursor=Cursors.Hand;FlatStyle=FlatStyle.Flat;FlatAppearance.BorderSize=0;
            UseMnemonic=false;
            SetStyle(ControlStyles.UserPaint|ControlStyles.OptimizedDoubleBuffer|ControlStyles.AllPaintingInWmPaint,true);
            Click+=delegate {if(Enabled) Run();};
            parent.Controls.Add(this);
        }
        public void Set(string title,string sub="",bool selected=false) {
            Text=title; Sub=sub; Selected=selected;
            AccessibleName=title;
            AccessibleDescription=sub;
            if(Style=="switch") AccessibleRole=AccessibleRole.CheckButton;
            else if(Style=="choice" || Style=="light" || Style=="dark") AccessibleRole=AccessibleRole.RadioButton;
            Invalidate();
        }
        protected override void OnMouseEnter(EventArgs e) {hover=true;Invalidate();base.OnMouseEnter(e);}
        protected override void OnMouseLeave(EventArgs e) {hover=false;Invalidate();base.OnMouseLeave(e);}
        protected override AccessibleObject CreateAccessibilityInstance() {
            return new TileAccessibility(this);
        }
        sealed class TileAccessibility : ControlAccessibleObject {
            readonly Tile tile;
            internal TileAccessibility(Tile tile):base(tile) {this.tile=tile;}
            public override AccessibleStates State {
                get {return base.State | (tile.Selected && (tile.Style=="switch" || tile.Style=="choice" || tile.Style=="light" || tile.Style=="dark")?
                    AccessibleStates.Checked:AccessibleStates.None);}
            }
            public override void DoDefaultAction() {tile.PerformClick();}
        }

        void DrawAppearance(Graphics g,Color color) {
            int x=Width/2,y=Height/2;
            using(var pen=new Pen(color,1.55f)) {
                if(Style=="light") {
                    g.DrawEllipse(pen,x-4,y-4,8,8);
                    for(int i=0;i<8;i++) {
                        double angle=i*Math.PI/4;
                        float dx=(float)Math.Sin(angle),dy=(float)Math.Cos(angle);
                        g.DrawLine(pen,x+6*dx,y+6*dy,x+9*dx,y+9*dy);
                    }
                } else {
                    using(var path=new GraphicsPath()) {
                        path.AddArc(x-8,y-8,16,16,9,253);
                        path.AddBezier(x-1,y-8,x-5,y-2,x+2,y+5,x+8,y+1);
                        path.CloseFigure();
                        g.DrawPath(pen,path);
                    }
                }
            }
        }
        protected override void OnPaint(PaintEventArgs e) {
            var g=e.Graphics;
            g.Clear(BackColor);
            bool row=Style=="row", choice=Style=="choice", toggle=Style=="switch";
            bool appearance=Style=="light" || Style=="dark";
            bool primary=Style=="primary" || Style=="accent" || (appearance && Selected), stop=Style=="stop", circle=Style=="circle";
            var fg=primary?Theme.Ink:stop?Theme.Red:
                Selected || Style=="link"?Theme.Accent:Theme.Text;
            var fill=primary?Theme.Accent:stop?Theme.Danger:
                Selected && !toggle?Theme.Chosen:row||Style=="plain"||Style=="link"?BackColor:
                choice||toggle?Theme.Card:Theme.Dim;
            if(!Enabled) {fg=Theme.Muted;fill=Theme.Card;}
            else if(hover) fill=Theme.Light?ControlPaint.Dark(fill,0.04f):ControlPaint.Light(fill,0.07f);
            Color? stroke=choice||toggle?Theme.Line:(Color?)null;
            if(Selected && Enabled && choice) stroke=Theme.Muted;
            if(Focused && ShowFocusCues) stroke=Theme.Text;
            Theme.Box(g,ClientRectangle,circle?Height/2-1:8,fill,stroke);
            if(Focused && ShowFocusCues)
                using(var pen=new Pen(primary?Theme.Ink:Theme.Text,1.5f)) g.DrawRectangle(pen,5,5,Width-11,Height-11);
            if(appearance) DrawAppearance(g,fg);
            else if(GridZone.HasValue) {
                for(int i=0;i<9;i++) {
                    var color=!Enabled?Color.DimGray:GridZone==i?Theme.Accent:GridZone<0?Theme.Text:Color.Gray;
                    Theme.Box(g,new Rectangle(Width/2-10+(i%3)*7,Height/2-10+(i/3)*7,6,6),1,color);
                }
            } else if(row||toggle||choice) {
                int offset=row?56:50;
                if(row) {
                    if(Selected) using(var pen=new Pen(Theme.Text,3)) g.DrawLine(pen,2,12,2,Height-12);
                    Theme.Box(g,new Rectangle(11,Height/2-17,34,34),7,Selected?Theme.Card:Theme.Dim);
                }
                Theme.Draw(g,Glyph,new Rectangle(row?11:8,0,34,Height),
                    Selected?Theme.Accent:Theme.Muted,18,false,true,true);
                int max=Width-offset-(toggle?66:34);
                Theme.Draw(g,Text,new Rectangle(offset,Height/2-22,max,23),Theme.Text,15,true);
                Theme.Draw(g,Sub,new Rectangle(offset,Height/2+1,max,21),Theme.Muted,13);
                if(toggle) {
                    Theme.Box(g,new Rectangle(Width-60,Height/2-12,44,25),12,Selected?Theme.Accent:Theme.Track);
                    Theme.Box(g,new Rectangle(Width-(Selected?38:57),Height/2-9,19,19),9,Selected?Theme.Ink:Color.White);
                } else if(row || Selected) Theme.Draw(g,Selected?"\uE73E":"\uE76C",new Rectangle(Width-30,0,21,Height),fg,13,false,true,true);
            } else {
                int icon=Glyph.Length==0?0:Text.Length==0?Width:25;
                int left=0;
                if(icon>0 && Text.Length>0) using(var f=Theme.Font(14,true))
                    left=Math.Max(0,(Width-icon-TextRenderer.MeasureText(Text,f).Width)/2);
                if(icon>0) Theme.Draw(g,Glyph,new Rectangle(left,0,icon,Height),fg,circle?10:16,false,true,true);
                if(Text.Length>0) Theme.Draw(g,Text,new Rectangle(icon,0,Width-icon,Height),fg,14,true,true);
            }
        }
    }

    sealed class Sheet : Form {
        public Sheet(string title,int height) {
            Text=title;Font=Theme.Font(14);FormBorderStyle=FormBorderStyle.None;
            AutoScaleMode=AutoScaleMode.None;ClientSize=new Size(490,height);
            BackColor=Theme.Ink;ForeColor=Theme.Text;StartPosition=FormStartPosition.CenterParent;
            ShowInTaskbar=false;
            var heading=Theme.Label(this,48,5,394,38,title,15,true);
            heading.TextAlign=ContentAlignment.MiddleCenter;
            Theme.Drag(this,heading);
            var cancel=new Tile(this,450,12,24,24,"\uE711","circle",Close);
            cancel.AccessibleName="Close / Cerrar";
            CancelButton=cancel;
        }
        protected override void OnPaint(PaintEventArgs e) {
            base.OnPaint(e);
            using(var pen=new Pen(Theme.Line)) e.Graphics.DrawRectangle(pen,0,0,Width-1,Height-1);
        }
        public ListBox List(int y,int height) {
            var list=new ListBox {Bounds=new Rectangle(20,y,450,height),BackColor=Theme.Card,
                ForeColor=Theme.Text,IntegralHeight=false,BorderStyle=BorderStyle.None,
                DrawMode=DrawMode.OwnerDrawFixed,ItemHeight=40};
            list.DrawItem+=delegate(object sender,DrawItemEventArgs e) {
                if(e.Index<0) return;
                bool selected=(e.State & DrawItemState.Selected)!=0;
                using(var b=new SolidBrush(selected?Theme.Chosen:Theme.Card)) e.Graphics.FillRectangle(b,e.Bounds);
                var r=e.Bounds;r.Inflate(-12,0);r.Width-=25;
                Theme.Draw(e.Graphics,list.Items[e.Index].ToString(),r,Theme.Text,14);
                if(selected) Theme.Draw(e.Graphics,"\uE73E",new Rectangle(r.Right, r.Top,25,r.Height),Theme.Text,14,false,true,true);
            };
            Controls.Add(list);
            return list;
        }
        public Tile Accept(string text,Action action) {
            var button=new Tile(this,260,Height-60,210,41,"","primary",action);
            button.Set(text);AcceptButton=button;
            return button;
        }
    }
}
