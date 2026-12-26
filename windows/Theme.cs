using System;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Windows.Forms;
using System.Runtime.InteropServices;

namespace Emite {
    static class Theme {
        public static readonly Color Ink=Color.FromArgb(24,24,24), Card=Color.FromArgb(35,35,35),
            Side=Color.FromArgb(29,29,29), Line=Color.FromArgb(55,55,55), Text=Color.FromArgb(233,233,233),
            Muted=Color.FromArgb(183,183,183), Dim=Color.FromArgb(46,46,46), Chosen=Color.FromArgb(56,56,56),
            Red=Color.FromArgb(255,144,135), Danger=Color.FromArgb(59,42,42);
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
            Invalidate();
        }
        protected override void OnMouseEnter(EventArgs e) {hover=true;Invalidate();base.OnMouseEnter(e);}
        protected override void OnMouseLeave(EventArgs e) {hover=false;Invalidate();base.OnMouseLeave(e);}
        protected override void OnPaint(PaintEventArgs e) {
            var g=e.Graphics;
            g.Clear(BackColor);
            bool row=Style=="row", choice=Style=="choice", toggle=Style=="switch";
            bool primary=Style=="primary", stop=Style=="stop", circle=Style=="circle";
            var fg=primary || Style=="accent"?Theme.Ink:stop?Theme.Red:Theme.Text;
            var fill=primary?Theme.Text:stop?Theme.Danger:Selected && !toggle?Theme.Chosen:
                row||Style=="plain"?BackColor:choice||toggle?Theme.Card:Theme.Dim;
            if(Style=="accent") fill=Color.FromArgb(130,238,211);
            if(!Enabled) {fg=Theme.Muted;fill=Theme.Card;}
            else if(hover) fill=primary?Color.White:ControlPaint.Light(fill,0.12f);
            Color? stroke=choice && Selected?Color.FromArgb(132,132,132):choice||toggle?(Color?)Theme.Line:null;
            if(Focused && ShowFocusCues) stroke=Theme.Text;
            Theme.Box(g,ClientRectangle,circle?Height/2-1:9,fill,stroke);
            if(GridZone.HasValue) {
                for(int i=0;i<9;i++) {
                    var color=!Enabled?Color.DimGray:GridZone==i?Color.FromArgb(130,238,211):
                              GridZone<0?Theme.Text:Color.Gray;
                    Theme.Box(g,new Rectangle(13+(i%3)*7,13+(i/3)*7,6,6),1,color);
                }
            } else if(row||choice||toggle) {
                int offset=row?56:46;
                if(Selected && !toggle) Theme.Box(g,new Rectangle(1,4,3,Height-8),1,Theme.Text);
                if(row) Theme.Box(g,new Rectangle(13,Height/2-16,32,32),7,Selected?Color.FromArgb(80,80,80):Theme.Dim);
                Theme.Draw(g,Glyph,new Rectangle(row?13:7,0,32,Height),fg,row?16:19,false,true,true);
                int max=Width-offset-(toggle?64:32);
                Theme.Draw(g,Text,new Rectangle(offset,Height/2-22,max,23),fg,14,choice);
                Theme.Draw(g,Sub,new Rectangle(offset,Height/2+1,max,21),Theme.Muted,12);
                if(toggle) {
                    Theme.Box(g,new Rectangle(Width-59,Height/2-13,46,26),13,Selected?Theme.Text:Color.FromArgb(67,67,67));
                    Theme.Box(g,new Rectangle(Width-(Selected?36:56),Height/2-10,20,20),10,Selected?Theme.Ink:Color.LightGray);
                } else if(row||Selected) Theme.Draw(g,row?"\uE76C":"\uE73E",new Rectangle(Width-30,0,21,Height),fg,13,false,true,true);
            } else {
                int icon=Glyph.Length==0?0:Text.Length==0?Width:24;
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
