using System;
using System.Drawing;
using System.Drawing.Drawing2D;

namespace Emite {
    enum Symbol {
        None, Sun, Moon, Cast, AirPlay, Wireless, Link, Window, Display, Mini,
        Keyboard, Settings, Check, Next, Plus, Eco, Speaker, Muted, Arrow,
        Close, Minimize, Maximize, Restore, Copy, Key, Timer, Switch, Stop,
        Pause, Resume, Show, Hide, ZoomIn, ZoomOut, Refresh, Search
    }

    // All symbols use the same 24-unit canvas. Keep only the geometry, so
    // changing themes never leaves cached pixels from the previous palette.
    static class Symbols {
        static readonly GraphicsPath[] paths=Build();

        static void Line(GraphicsPath p,params float[] xy) {
            p.StartFigure();
            for(int i=2;i<xy.Length;i+=2) p.AddLine(xy[i-2],xy[i-1],xy[i],xy[i+1]);
        }
        static void Frame(GraphicsPath p,float x,float y,float w,float h,float r=2) {
            float d=2*r;
            p.StartFigure();
            p.AddArc(x,y,d,d,180,90);
            p.AddArc(x+w-d,y,d,d,270,90);
            p.AddArc(x+w-d,y+h-d,d,d,0,90);
            p.AddArc(x,y+h-d,d,d,90,90);
            p.CloseFigure();
        }
        static GraphicsPath[] Build() {
            var set=new GraphicsPath[Enum.GetValues(typeof(Symbol)).Length];
            foreach(Symbol name in Enum.GetValues(typeof(Symbol))) {
                var p=set[(int)name]=new GraphicsPath();
                switch(name) {
                case Symbol.Sun:
                    p.AddEllipse(7.75f,7.75f,8.5f,8.5f);
                    for(int i=0;i<8;i++) {
                        double a=i*Math.PI/4;
                        float dx=(float)Math.Sin(a),dy=(float)Math.Cos(a);
                        Line(p,12+8*dx,12+8*dy,12+10.5f*dx,12+10.5f*dy);
                    }
                    break;
                case Symbol.Moon:
                    // Shared endpoints prevent a closing line across either tip.
                    var right=new PointF(21,13.4f);
                    var top=new PointF(10.6f,3.1f);
                    p.AddBezier(right,new PointF(20.3f,17.8f),new PointF(16.5f,21),new PointF(12,21));
                    p.AddBezier(12,21,7,21,3,17,3,12);
                    p.AddBezier(new PointF(3,12),new PointF(3,7.55f),new PointF(6.3f,3.75f),top);
                    p.AddBezier(top,new PointF(8.8f,6.1f),new PointF(9.3f,9.7f),new PointF(11.7f,12.3f));
                    p.AddBezier(new PointF(11.7f,12.3f),new PointF(14.2f,14.8f),new PointF(18.05f,15.2f),right);
                    p.CloseFigure();
                    break;
                case Symbol.Cast:
                    Line(p,2,8,2,5,3.5f,3.5f,20.5f,3.5f,22,5,22,17,20.5f,18.5f,15.5f,18.5f);
                    p.StartFigure();p.AddArc(-7.5f,11,19,19,270,90);
                    p.StartFigure();p.AddArc(-3.5f,15,11,11,270,90);
                    Line(p,2,20,2,20.5f);break;
                case Symbol.AirPlay:
                    Line(p,5,17,3.5f,17,2,15.5f,2,5,3.5f,3.5f,20.5f,3.5f,22,5,22,15.5f,20.5f,17,19,17);
                    Line(p,6.5f,21,12,14,17.5f,21);p.CloseFigure();break;
                case Symbol.Wireless:
                    p.AddArc(2,5,20,20,222,96);
                    p.StartFigure();p.AddArc(6,9,12,12,224,92);
                    p.AddEllipse(10.5f,13.5f,3,3);
                    Line(p,4,12,4,20,20,20,20,12);break;
                case Symbol.Link:
                    Line(p,10,6,8,6);p.AddArc(2,6,12,12,270,-180);p.AddLine(8,18,10,18);
                    Line(p,14,18,16,18);p.AddArc(10,6,12,12,90,-180);p.AddLine(16,6,14,6);
                    Line(p,8,12,16,12);break;
                case Symbol.Window:
                    Frame(p,2,3.5f,20,17);Line(p,2,9,22,9);
                    Line(p,6,6.3f,6.1f,6.3f);Line(p,9,6.3f,9.1f,6.3f);break;
                case Symbol.Display:
                    Frame(p,2,3,20,14);Line(p,12,17,12,21);Line(p,8,21,16,21);break;
                case Symbol.Mini:
                    Frame(p,2,4,20,16);Frame(p,11,11,8,6,1);break;
                case Symbol.Keyboard:
                    Frame(p,1.5f,5,21,14);
                    for(int y=9;y<=12;y+=3)
                        for(int x=5;x<21;x+=5) Line(p,x,y,x+.2f,y);
                    Line(p,8,15.5f,16,15.5f);break;
                case Symbol.Settings:
                    Line(p,3,7,6,7);Line(p,12,7,21,7);p.AddEllipse(6,4,6,6);
                    Line(p,3,17,12,17);Line(p,18,17,21,17);p.AddEllipse(12,14,6,6);break;
                case Symbol.Check:Line(p,4,12,9.5f,17.5f,20,6.5f);break;
                case Symbol.Next:Line(p,9,5,16,12,9,19);break;
                case Symbol.Plus:Line(p,4,12,20,12);Line(p,12,4,12,20);break;
                case Symbol.Eco:
                    p.AddBezier(5,18,0,4,14,7,21,3);
                    p.AddBezier(21,3,21,15,16,23,5,18);
                    Line(p,3,21,14,11);break;
                case Symbol.Muted:
                case Symbol.Speaker:
                    Line(p,2,9,6,9,11,5,11,19,6,15,2,15);p.CloseFigure();
                    if(name==Symbol.Muted) {Line(p,16,9,22,15);Line(p,16,15,22,9);}
                    else {
                        p.StartFigure();p.AddArc(7,6,10,12,-47,94);
                        p.StartFigure();p.AddArc(3,2,18,20,-45,90);
                    }
                    break;
                case Symbol.Arrow:Line(p,3,12,21,12);Line(p,14,5,21,12,14,19);break;
                case Symbol.Close:Line(p,5,5,19,19);Line(p,5,19,19,5);break;
                case Symbol.Minimize:Line(p,4,12,20,12);break;
                case Symbol.Maximize:Frame(p,5,5,14,14,1);break;
                case Symbol.Restore:Frame(p,4,8,12,12,1);Line(p,8,5,8,4,20,4,20,16,19,16);break;
                case Symbol.Copy:Frame(p,8,8,13,13);Line(p,5,16,3,16,3,3,16,3,16,5);break;
                case Symbol.Key:p.AddEllipse(2.5f,2.5f,11,11);Line(p,12,12,21,21,21,17);Line(p,17,17,19,15);break;
                case Symbol.Timer:p.AddEllipse(4,6,16,16);Line(p,10,2,14,2);Line(p,12,10,12,14,15,15);Line(p,18,8,20,6);break;
                case Symbol.Switch:Line(p,3,7,21,7,17,3);Line(p,21,17,3,17,7,21);break;
                case Symbol.Stop:Frame(p,5,5,14,14);break;
                case Symbol.Pause:Line(p,8,5,8,19);Line(p,16,5,16,19);break;
                case Symbol.Resume:Line(p,6,4,20,12,6,20);p.CloseFigure();break;
                case Symbol.Show:
                    p.AddBezier(2,12,7,3,17,3,22,12);
                    p.AddBezier(22,12,17,21,7,21,2,12);
                    p.AddEllipse(9,9,6,6);break;
                case Symbol.Hide:
                    Line(p,3,3,21,21);
                    p.StartFigure();p.AddBezier(10,5.5f,15,4.5f,19,7,22,12);
                    p.AddLine(22,12,20,15);
                    p.StartFigure();p.AddBezier(6,7.5f,4,9,3,10,2,12);
                    p.AddBezier(2,12,5,17,10,20,16,17.5f);break;
                case Symbol.Search:
                case Symbol.ZoomIn:
                case Symbol.ZoomOut:
                    p.AddEllipse(3,3,14,14);Line(p,15,15,21,21);
                    if(name!=Symbol.Search) Line(p,7,10,13,10);
                    if(name==Symbol.ZoomIn) Line(p,10,7,10,13);
                    break;
                case Symbol.Refresh:
                    p.AddArc(4,4,16,16,5,305);Line(p,12,6,18,6,18,1.8f);break;
                }
            }
            return set;
        }

        public static void Draw(Graphics g,Symbol name,Rectangle bounds,Color color,int size) {
            if(name==Symbol.None) return;
            var state=g.Save();
            try {
                g.SmoothingMode=SmoothingMode.AntiAlias;
                g.TranslateTransform((bounds.Left+bounds.Right-size-1)*.5f,(bounds.Top+bounds.Bottom-size-1)*.5f);
                g.ScaleTransform(size/24f,size/24f);
                using(var pen=new Pen(color,size<20?Math.Max(2.2f,40f/size):2f)) {
                    pen.LineJoin=LineJoin.Round;
                    pen.StartCap=pen.EndCap=LineCap.Round;
                    g.DrawPath(pen,paths[(int)name]);
                }
            } finally {g.Restore(state);}
        }
    }
}
