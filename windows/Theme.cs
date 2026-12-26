using System;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Windows.Forms;
using System.Runtime.InteropServices;

namespace Emite {
    static class Theme {
        public static readonly Color Ink=Color.FromArgb(17,26,32), Card=Color.FromArgb(27,42,50),
            Side=Color.FromArgb(24,38,45), Line=Color.FromArgb(53,71,79), Text=Color.FromArgb(240,247,247),
            Muted=Color.FromArgb(180,198,206), Dim=Color.FromArgb(35,52,61), Chosen=Color.FromArgb(25,61,59),
            Accent=Color.FromArgb(130,238,211), Amber=Color.FromArgb(255,205,137), Caution=Color.FromArgb(56,44,32),
            Red=Color.FromArgb(255,161,155), Danger=Color.FromArgb(69,39,43);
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
            else if(Style=="choice") AccessibleRole=AccessibleRole.RadioButton;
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
                get {return base.State | (tile.Selected && (tile.Style=="switch" || tile.Style=="choice")?
                    AccessibleStates.Checked:AccessibleStates.None);}
            }
            public override void DoDefaultAction() {tile.PerformClick();}
        }

        // Two line illustrations show the difference between selecting a
        // window and sharing the whole desktop, even without reading the label.
        void DrawSource(Graphics g) {
            bool desktop=Glyph=="\uE7F4";
            Color color=Selected?Theme.Accent:Theme.Muted;
            var frame=new Rectangle(16,16,65,41);
            if(!desktop) {
                Theme.Box(g,new Rectangle(26,13,56,35),5,BackColor,Theme.Muted);
                frame=new Rectangle(16,21,56,36);
            }
            Theme.Box(g,frame,5,Theme.Ink,color);
            using(var pen=new Pen(color,1.8f)) {
                if(desktop) {
                    g.DrawLine(pen,48,57,48,62);
                    g.DrawLine(pen,38,63,58,63);
                    Theme.Box(g,new Rectangle(22,22,32,28),3,Theme.Dim,color);
                    Theme.Box(g,new Rectangle(58,22,17,13),2,Theme.Dim);
                    Theme.Box(g,new Rectangle(58,38,17,12),2,Theme.Dim);
                } else {
                    g.DrawLine(pen,17,30,70,30);
                    g.DrawLine(pen,23,26,29,26);
                    g.DrawLine(pen,24,39,49,39);
                    g.DrawLine(pen,24,45,57,45);
                }
            }
            Theme.Box(g,new Rectangle(Width-37,15,21,21),10,Selected?Theme.Accent:Theme.Ink,color);
            if(Selected) Theme.Draw(g,"\uE73E",new Rectangle(Width-37,15,21,21),Theme.Ink,12,true,true,true);
            Theme.Draw(g,Text,new Rectangle(16,70,Width-28,24),Theme.Text,16,true);
            Theme.Draw(g,Sub,new Rectangle(16,95,Width-28,23),Theme.Muted,13);
        }
        protected override void OnPaint(PaintEventArgs e) {
            var g=e.Graphics;
            g.Clear(BackColor);
            bool row=Style=="row", choice=Style=="choice", toggle=Style=="switch";
            bool primary=Style=="primary" || Style=="accent", stop=Style=="stop", circle=Style=="circle";
            var fg=primary?Theme.Ink:stop?Theme.Red:Style=="protect"?Theme.Amber:
                Selected || Style=="link"?Theme.Accent:Theme.Text;
            var fill=primary?Theme.Accent:stop?Theme.Danger:Style=="protect"?Theme.Caution:
                Selected && !toggle?Theme.Chosen:row||Style=="plain"||Style=="link"?BackColor:
                choice||toggle?Theme.Card:Theme.Dim;
            if(!Enabled) {fg=Theme.Muted;fill=Theme.Card;}
            else if(hover) fill=primary?Color.FromArgb(165,250,231):ControlPaint.Light(fill,0.12f);
            Color? stroke=choice||toggle?Theme.Line:(Color?)null;
            if(Selected && Enabled && (row || choice)) stroke=Theme.Accent;
            if(Focused && ShowFocusCues) stroke=Theme.Text;
            Theme.Box(g,ClientRectangle,circle?Height/2-1:11,fill,stroke);
            if(Focused && ShowFocusCues)
                using(var pen=new Pen(primary?Theme.Ink:Theme.Text,1.5f)) g.DrawRectangle(pen,5,5,Width-11,Height-11);
            if(GridZone.HasValue) {
                for(int i=0;i<9;i++) {
                    var color=!Enabled?Color.DimGray:GridZone==i?Theme.Accent:GridZone<0?Theme.Text:Color.Gray;
                    Theme.Box(g,new Rectangle(Width/2-10+(i%3)*7,Height/2-10+(i/3)*7,6,6),1,color);
                }
            } else if(choice) {
                DrawSource(g);
            } else if(row||toggle) {
                int offset=row?56:50;
                if(row) Theme.Box(g,new Rectangle(11,Height/2-17,34,34),9,Selected?Theme.Accent:Theme.Dim);
                Theme.Draw(g,Glyph,new Rectangle(row?11:8,0,34,Height),
                    row && Selected?Theme.Ink:Selected?Theme.Accent:Theme.Muted,18,false,true,true);
                int max=Width-offset-(toggle?66:34);
                Theme.Draw(g,Text,new Rectangle(offset,Height/2-22,max,23),Theme.Text,15,true);
                Theme.Draw(g,Sub,new Rectangle(offset,Height/2+1,max,21),Theme.Muted,13);
                if(toggle) {
                    Theme.Box(g,new Rectangle(Width-60,Height/2-12,44,25),12,Selected?Theme.Accent:Color.FromArgb(73,93,102));
                    Theme.Box(g,new Rectangle(Width-(Selected?38:57),Height/2-9,19,19),9,Selected?Theme.Ink:Theme.Text);
                } else Theme.Draw(g,Selected?"\uE73E":"\uE76C",new Rectangle(Width-30,0,21,Height),fg,13,false,true,true);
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
