using System;
using System.Drawing;
using System.Drawing.Text;
using System.Windows.Forms;

namespace Emite {
    // The timer only draws a card. Expiry never restarts capture.
    sealed class Countdown {
        readonly long end;
        readonly int duration;
        public Countdown(int minutes,long now) {
            if(minutes<1 || minutes>90) throw new ArgumentOutOfRangeException("minutes");
            duration=minutes*60;
            end=now+duration*1000L;
        }

        public int Left(long now) {
            return (int)Math.Max(0,Math.Min(duration,(end-now+999)/1000));
        }

        public static string Format(int seconds) {
            return (seconds/60).ToString("00")+":"+(seconds%60).ToString("00");
        }

        public byte[] Picture(int left,bool es) {
            var accent=left<=30?Color.FromArgb(255,196,126):Color.FromArgb(123,239,212);
            using(var image=new Bitmap(960,540))
            using(var g=Graphics.FromImage(image))
            using(var center=new StringFormat {Alignment=StringAlignment.Center,LineAlignment=StringAlignment.Center})
            using(var brand=Theme.Font(28,true))
            using(var title=Theme.Font(40,true))
            using(var digits=Theme.Font(160,true))
            using(var brush=new SolidBrush(accent)) {
                g.Clear(Color.FromArgb(16,31,34));
                g.TextRenderingHint=TextRenderingHint.AntiAliasGridFit;
                g.DrawString("Emite",brand,brush,480,65,center);
                string heading=left==0?(es?"Tiempo terminado":"Time’s up"):(es?"Tiempo de trabajo":"Work time");
                g.DrawString(heading,title,Brushes.White,480,155,center);
                g.DrawString(Format(left),digits,brush,480,293,center);
                Theme.Box(g,new Rectangle(140,442,680,16),7,Color.FromArgb(45,76,80));
                if(left>0) Theme.Box(g,new Rectangle(140,442,Math.Max(16,680*left/duration),16),7,accent);
                return Session.Encode(image,false);
            }
        }
    }

    sealed partial class MainWindow {
        Tile timerButton;
        Countdown countdown;
        int remaining,drawn;
        string TimerTitle() {
            return remaining==0?T("Time’s up","Tiempo terminado"):
                T("Timer","Temporizador")+"  ·  "+Countdown.Format(remaining);
        }

        void ChooseTimer() {
            if(session==null) return;
            if(countdown!=null) {SetPrivacy(true);return;}
            if(compact!=null) compact.Close();
            var original=session;
            using(var sheet=new Sheet(T("Exercise timer","Temporizador de ejercicio"),292)) {
                Theme.Label(sheet,20,47,450,58,T(
                    "The class will see a countdown instead of your screen. Only you can resume sharing when time is up.",
                    "La clase verá la cuenta atrás en lugar de tu pantalla. Solo tú puedes volver a mostrar el contenido."),14);
                var minutes=new NumericUpDown {Minimum=1,Maximum=90,Value=5,
                    Bounds=new Rectangle(20,119,100,34),Font=Theme.Font(18),TextAlign=HorizontalAlignment.Center,
                    BackColor=Theme.Card,ForeColor=Theme.Text};
                minutes.AccessibleName=T("Minutes","Minutos");
                sheet.Controls.Add(minutes);
                Theme.Label(sheet,132,115,300,38,T("minutes","minutos"),15,true);
                int x=20;
                foreach(int value in new[]{1,3,5,10,15}) {
                    int preset=value;
                    new Tile(sheet,x,165,82,40,"","",delegate {minutes.Value=preset;}).Set(preset+" min");
                    x+=92;
                }
                sheet.Accept(T("Start timer","Iniciar temporizador"),delegate {sheet.DialogResult=DialogResult.OK;});
                if(sheet.ShowDialog(this)!=DialogResult.OK || session!=original) return;
                BeginTimer((int)minutes.Value,uptime.ElapsedMilliseconds);
            }
        }

        void BeginTimer(int minutes,long now) {
            SetPrivacy(true);
            countdown=new Countdown(minutes,now);
            remaining=drawn=-1;
            UpdateTimer(now);
            Render();
        }

        void UpdateTimer(long now) {
            if(countdown==null) return;
            int left=countdown.Left(now);
            if(left!=remaining) {
                remaining=left;
                status.Text=TimerTitle();
                if(compact!=null) miniStatus.Text=Countdown.Format(left);
            }
            if(mode==0 && !session.HasViewer) {
                if(drawn>=0) session.Show(null);
                drawn=-1;
                return;
            }
            if(left==drawn) return;
            var card=countdown.Picture(left,es);
            session.Show(card,true);
            if(projection!=null && !projection.IsDisposed) projection.Frame(card);
            drawn=left;
        }
    }
}
