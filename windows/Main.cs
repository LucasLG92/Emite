using System;
using System.Drawing;
using System.Globalization;
using System.Linq;
using System.Net;
using System.Runtime.InteropServices;
using System.Threading.Tasks;
using System.Windows.Forms;
using QRCoder;

namespace Emite {
    // Active capture ticks at 100 ms. Back off on still slides, not on moving video.
    sealed class CapturePace {
        int repeats,skip;
        public SlideCache Slides {get; private set;}
        public void Reset() {repeats=skip=0;Slides=null;}
        public bool Due() {
            if(skip==0) return true;
            skip--;
            return false;
        }
        public void Recorded(bool changed,bool eco) {
            repeats=changed?0:Math.Min(repeats+1,5);
            if(changed) Slides=null;
            else if(repeats==2) Slides=new SlideCache();
            skip=repeats==5?(eco?4:2):(eco?1:0);
        }
    }

    // Sample just the presentation and its HLS worker, without enumerating
    // other processes or creating a second UI timer.
    sealed class UsageMeter {
        [StructLayout(LayoutKind.Sequential)]
        struct Counters {
            public uint Size,Faults;
            public UIntPtr Peak,Resident,PeakPaged,Paged,PeakNonPaged,NonPaged,Pagefile,PeakPagefile;
        }
        [DllImport("psapi.dll")]
        static extern bool GetProcessMemoryInfo(IntPtr process,out Counters counters,int size);
        [DllImport("kernel32.dll")]
        static extern bool GetProcessTimes(IntPtr process,out long created,out long exited,out long kernel,out long user);

        static bool Add(IntPtr process,ref long cpu,ref ulong bytes,out long created) {
            long exited,kernel,user;
            Counters memory;
            if(!GetProcessTimes(process,out created,out exited,out kernel,out user) ||
               !GetProcessMemoryInfo(process,out memory,Marshal.SizeOf(typeof(Counters)))) return false;
            cpu+=kernel+user;
            bytes+=memory.Resident.ToUInt64();
            return true;
        }

        long previousTime=-1,previousCpu,previousWorker;
        internal string Read(long now,IntPtr worker) {
            long cpu=0,born=0,app;
            ulong bytes=0;
            if(!Add(new IntPtr(-1),ref cpu,ref bytes,out app) ||
               (worker!=IntPtr.Zero && !Add(worker,ref cpu,ref bytes,out born))) {
                previousTime=-1;
                return "";
            }
            string percent="…";
            if(previousTime>=0 && now>previousTime && born==previousWorker && cpu>=previousCpu) {
                double load=(cpu-previousCpu)/(100.0*(now-previousTime)*Environment.ProcessorCount);
                percent=Math.Min(100,load).ToString("0.#")+"%";
            }
            previousCpu=cpu;
            previousTime=now;
            previousWorker=born;
            return "CPU "+percent+"   ·   RAM "+(bytes/1048576.0).ToString("0")+" MiB";
        }
    }

    sealed partial class MainWindow : Form {
        [DllImport("user32.dll")] static extern bool SetProcessDPIAware();
        bool es=CultureInfo.CurrentUICulture.TwoLetterISOLanguageName=="es";
        readonly Timer clock=new Timer { Interval=100 };
        readonly Panel home=new Panel(),live=new Panel();
        readonly PictureBox qr=new PictureBox();
        Tile access,zoneButton;
        int zoomZone=Viewport.Center;
        Label closed;
        Sheet accessSheet;
        readonly Tile[] destinations=new Tile[4];
        Tile settings,start,window,screen,audio,manual,copy,zoom,freeze,privacy,mini,restore,change;
        Label first,second,devices,summary,description,status,details,liveSource,instructions,elapsed;
        bool paused,hidden,large,missing,full,sound,stalled,standby,eco,muted;
        readonly CapturePace pace=new CapturePace();
        Tile ecoChoice,ecoLive,mute;
        Task<byte[]> pending;
        readonly System.Diagnostics.Stopwatch captureTime=new System.Diagnostics.Stopwatch();
        const int CaptureLimitMs=2500;
        int revision,mode;
        readonly System.Diagnostics.Stopwatch uptime=new System.Diagnostics.Stopwatch();
        long sampledAt;
        Label resources;
        UsageMeter usage=new UsageMeter();
        int captures;
        Session session;
        Capture source;
        Projection projection;
        IPAddress local;
        string target="",targetName="";
        string T(string en,string spanish) {return es?spanish:en;}
        string Destination {get {return mode==0?T("Share by link","Compartir por enlace"):
            mode==1?"Google Cast":mode==2?"AirPlay":"Miracast";}}
        string SourceName {get {return full?T("Full screen","Pantalla completa"):T("One window","Una ventana");}}

        [STAThread]
        static int Main(string[] args) {
            SetProcessDPIAware();
            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);
            if(args.Contains("--test")) return Tests.Run();
            Application.Run(new MainWindow());
            return 0;
        }

        public MainWindow() {
            Text="Emite";
            AutoScaleMode=AutoScaleMode.None;
            Font=Theme.Font(14);
            ClientSize=new Size(880,580);
            StartPosition=FormStartPosition.CenterScreen;
            FormBorderStyle=FormBorderStyle.None;
            BackColor=Theme.Ink;
            DoubleBuffered=true;
            Theme.Drag(this,this);
            var brand=Theme.Label(this,54,6,110,38,"Emite",17,true);
            Theme.Drag(this,brand);
            settings=new Tile(this,650,7,111,36,"\uE713","plain",Settings);
            access=new Tile(this,202,7,178,36,"\uE8C8","",ManageAccess);
            access.Anchor=AnchorStyles.Top|AnchorStyles.Right;
            timerButton=new Tile(this,388,7,180,36,"\uE916","",ChooseTimer);
            timerButton.Anchor=AnchorStyles.Top|AnchorStyles.Right;
            mute=new Tile(this,576,7,185,36,"\uE74F","",delegate {
                muted=!muted;
                session.Mute(muted);
                Render();
            });
            var minimize=new Tile(this,769,13,24,24,"\uE921","circle",delegate {WindowState=FormWindowState.Minimized;});
            restore=new Tile(this,806,13,24,24,"\uE922","circle",Maximize);
            var close=new Tile(this,843,13,24,24,"\uE711","circle",Close);
            minimize.AccessibleName="Minimize / Minimizar";
            restore.AccessibleName="Maximize / Maximizar";
            close.AccessibleName="Close / Cerrar";
            foreach(Control c in new Control[]{settings,mute,minimize,restore,close}) c.Anchor=AnchorStyles.Top|AnchorStyles.Right;
            home.Bounds=live.Bounds=new Rectangle(82,73,716,410);
            home.BackColor=live.BackColor=Theme.Ink;
            Controls.Add(home);Controls.Add(live);
            home.Paint+=DrawHome;
            first=Theme.Label(home,51,13,236,36,"",20,true);
            first.BackColor=Theme.Side;
            second=Theme.Label(home,364,13,345,36,"",20,true);
            devices=Theme.Label(home,16,135,270,24,"",13,true);
            devices.BackColor=Theme.Side;devices.ForeColor=Theme.Muted;
            string[] glyphs={"\uE71B","\uEC15","\uE7F4","\uE703"};
            for(int i=0;i<4;i++) {
                int index=i;
                var tile=new Tile(home,15,i==0?57:161+(i-1)*58,274,55,glyphs[i],"row",delegate {ChooseDestination(index);});
                tile.BackColor=Theme.Side;destinations[i]=tile;
            }
            manual=new Tile(home,15,343,148,40,"\uE710","plain",delegate {Receiver(mode==2?2:1,false);});
            manual.BackColor=Theme.Side;
            window=new Tile(home,328,62,387,59,"\uE8A7","choice",delegate {full=false;Render();});
            screen=new Tile(home,328,128,387,59,"\uE7F4","choice",delegate {full=true;Render();});
            audio=new Tile(home,328,204,387,57,"\uE767","switch",delegate {sound=!sound;Render();});
            ecoChoice=new Tile(home,328,268,387,57,"\uE945","switch",ToggleEco);
            summary=Theme.Label(this,96,511,445,25,"",14,true);
            description=Theme.Label(this,96,536,445,24,"",13);
            start=new Tile(this,575,514,208,46,"\uE768","primary",Toggle);
            BuildLive();
            local=Networks().First();
            clock.Tick+=delegate {
                UpdateOutput();
                if(session==null) return;
                long now=uptime.ElapsedMilliseconds;
                UpdateTimer(now);
                if(now-sampledAt>=1000) {
                    var rate=captures*1000.0/(now-sampledAt);
                    elapsed.Text=uptime.Elapsed.ToString(@"hh\:mm\:ss")+
                        (hidden || paused || standby || missing?"":"  ·  "+rate.ToString("0.#")+" fps");
                    if(resources.Visible && WindowState!=FormWindowState.Minimized)
                        resources.Text=usage.Read(now,session.WorkerHandle);
                    sampledAt=now;
                    captures=0;
                }
                TickFrame();
            };
            FormClosing+=delegate {Stop();};
            FormClosed+=delegate {clock.Dispose();};
            KeyPreview=true;KeyDown+=Shortcuts;
            Resize+=delegate {Arrange();};
            MouseDoubleClick+=delegate(object sender,MouseEventArgs e) {if(e.Y<50) Maximize();};
            Arrange();Render();
        }

        void Maximize() {
            MaximizedBounds=Screen.FromControl(this).WorkingArea;
            WindowState=WindowState==FormWindowState.Maximized?FormWindowState.Normal:FormWindowState.Maximized;
        }

        void Arrange() {
            if(WindowState==FormWindowState.Minimized) return;
            int x=(ClientSize.Width-716)/2,y=(ClientSize.Height-580)/2;
            home.Location=live.Location=new Point(x,73+y);
            summary.Location=new Point(x+14,ClientSize.Height-69);
            description.Location=new Point(x+14,ClientSize.Height-44);
            start.Location=new Point(x+493,ClientSize.Height-66);
            restore.Glyph=WindowState==FormWindowState.Maximized?"\uE923":"\uE922";
            restore.Invalidate();
            Invalidate();
        }

        protected override void OnPaint(PaintEventArgs e) {
            base.OnPaint(e);
            var g=e.Graphics;
            using(var pen=new Pen(Theme.Line)) {
                g.DrawRectangle(pen,0,0,Width-1,Height-1);
                g.DrawLine(pen,0,50,Width,50);
                g.DrawLine(pen,0,Height-78,Width,Height-78);
            }
            var box=new Rectangle(11,8,34,34);
            Theme.Box(g,box,8,Theme.Dim);
            Theme.Draw(g,"\uE7F4",box,Theme.Text,18,false,true,true);
        }

        void DrawHome(object sender,PaintEventArgs e) {
            Theme.Box(e.Graphics,new Rectangle(0,0,305,397),11,Theme.Side,Theme.Line);
            using(var pen=new Pen(Theme.Line)) e.Graphics.DrawLine(pen,15,126,290,126);
            for(int i=0;i<2;i++) {
                var rect=new Rectangle(15+313*i,18,26,26);
                Theme.Box(e.Graphics,rect,7,Theme.Dim);
                Theme.Draw(e.Graphics,(i+1).ToString(),rect,Theme.Text,14,true,true);
            }
        }

        void BuildLive() {
            live.Paint+=delegate(object sender,PaintEventArgs e) {
                Theme.Box(e.Graphics,new Rectangle(0,0,305,397),11,Theme.Side,Theme.Line);
            };
            qr.Bounds=new Rectangle(27,24,250,250);
            qr.SizeMode=PictureBoxSizeMode.Zoom;qr.BackColor=Color.White;live.Controls.Add(qr);
            qr.Cursor=Cursors.Hand;
            qr.Click+=delegate {ManageAccess();};
            closed=Theme.Label(live,27,24,250,250,"",19,true);
            closed.BackColor=Theme.Side;
            closed.TextAlign=ContentAlignment.MiddleCenter;
            copy=new Tile(live,27,292,250,42,"\uE8C8","",Copy);
            copy.BackColor=Theme.Side;
            resources=Theme.Label(live,19,364,266,23,"",13);
            resources.TextAlign=ContentAlignment.MiddleCenter;
            resources.BackColor=Theme.Side;
            elapsed=Theme.Label(live,27,338,250,27,"",15,true);
            elapsed.TextAlign=ContentAlignment.MiddleCenter;elapsed.BackColor=Theme.Side;
            status=Theme.Label(live,331,11,380,43,"",23,true);
            liveSource=Theme.Label(live,331,58,381,29,"",14);
            details=Theme.Label(live,331,88,381,56,"",14);
            zoom=new Tile(live,331,161,130,46,"\uE8A3","",delegate {SetZoom(!large,Viewport.Center);});
            zoneButton=new Tile(live,467,161,46,46,"","",ChooseZone);
            freeze=new Tile(live,524,161,182,46,"\uE769","",delegate {paused=!paused;session.Freeze(paused);revision++;Render();});
            privacy=new Tile(live,331,217,182,46,"\uED1A","",delegate {SetPrivacy(!hidden);});
            mini=new Tile(live,524,217,182,46,"\uE8A7","",Mini);
            change=new Tile(live,331,273,216,42,"\uE8AB","",ChangeSource);
            ecoLive=new Tile(live,558,273,148,42,"\uE945","",ToggleEco);
            instructions=Theme.Label(live,331,323,378,74,"",14);
        }

        static readonly string[] ZoneIcons={"↖","↑","↗","←","⊙","→","↙","↓","↘"};
        static readonly string[] ZonesEs={"Superior izq.","Arriba","Superior der.","Izquierda","Centro","Derecha","Inferior izq.","Abajo","Inferior der."};
        static readonly string[] ZonesEn={"Top left","Top","Top right","Left","Center","Right","Bottom left","Bottom","Bottom right"};

        string ZoneName(int zone) {return (es?ZonesEs:ZonesEn)[zone];}

        void SetZoom(bool enabled,int zone) {
            if(session==null || paused || hidden || (large==enabled && zone==zoomZone)) return;
            large=enabled;
            zoomZone=zone;
            pace.Reset();
            revision++;
            Render();
        }

        void MoveZoom(int dx,int dy) {
            int x=Math.Max(0,Math.Min(2,zoomZone%3+dx));
            int y=Math.Max(0,Math.Min(2,zoomZone/3+dy));
            SetZoom(true,3*y+x);
        }

        void ChooseZone() {
            if(session==null || paused || hidden) return;
            var original=session;
            using(var sheet=new Sheet(T("Zoom area","Zona de zoom"),334)) {
                Theme.Label(sheet,20,46,450,50,T(
                    "Choose an area to magnify 2×.\nMove it with Ctrl + Shift + arrows.",
                    "Elige una zona para ampliarla al doble.\nMuévela con Ctrl + Mayús + flechas."),14);
                for(int i=0;i<9;i++) {
                    int zone=i;
                    var cell=new Tile(sheet,20+i%3*152,109+i/3*58,146,50,"",
                        large && zoomZone==zone?"accent":"",delegate {
                            sheet.Tag=zone;sheet.DialogResult=DialogResult.OK;
                        });
                    cell.Set(ZoneIcons[i]+"   "+ZoneName(i));
                    cell.AccessibleName=ZoneName(i);
                    if(i==zoomZone) sheet.ActiveControl=cell;
                }
                var hint=Theme.Label(sheet,20,286,450,30,T(
                    "Ctrl + Shift + Home centers the zoom","Ctrl + Mayús + Inicio centra el zoom"),13);
                hint.TextAlign=ContentAlignment.MiddleCenter;
                if(sheet.ShowDialog(this)==DialogResult.OK && session==original)
                    SetZoom(true,(int)sheet.Tag);
            }
        }

        void ToggleEco() {
            eco=!eco;
            pace.Reset();
            Render();
        }

        void Render() {
            bool active=session!=null;
            live.Visible=active;home.Visible=!active;
            settings.Visible=settings.Enabled=!active;
            access.Visible=access.Enabled=active;
            access.Set(T("QR access","Acceso QR"));
            timerButton.Visible=timerButton.Enabled=active;
            timerButton.Set(countdown==null?T("Timer","Temporizador"):T("End timer","Quitar temporizador"),"",countdown!=null);
            mute.Visible=mute.Enabled=active && sound;
            mute.Glyph=muted?"\uE74F":"\uE767";
            mute.Set(muted?T("Unmute stream","Activar sonido"):T("Mute stream","Silenciar emisión"),"",muted);
            ecoChoice.Set(T("Eco mode","Modo Eco"),T("Up to 5 fps for slides and text","Hasta 5 fps para diapositivas y texto"),eco);
            settings.Set(T("Settings","Ajustes"));
            first.Text=T("Destination","Destino");
            second.Text=T("What to share","Qué compartir");
            devices.Text=T("Nearby devices","Dispositivos cercanos");
            destinations[0].Set(T("Share by link","Compartir por enlace"),T("QR code for the local network","Código QR para la red local"),mode==0);
            destinations[1].Set("Google Cast",mode==1?targetName:T("Find a receiver","Buscar un receptor"),mode==1);
            destinations[2].Set("AirPlay",mode==2?targetName:T("Classic video","Vídeo clásico"),mode==2);
            destinations[3].Set("Miracast",mode==3?targetName:T("Wireless display","Pantalla inalámbrica"),mode==3);
            manual.Set(T("Add by IP","Añadir por IP"));
            window.Set(T("One window","Una ventana"),T("Only the selected window will be shown","Solo se verá la ventana que elijas"),!full);
            screen.Set(T("Full screen","Pantalla completa"),T("Notifications will also be visible","También se verán las notificaciones"),full);
            audio.Set(T("System audio","Audio del sistema"),mode==3?
                T("Web link only. Windows controls Miracast","Solo enlace web. Windows controla Miracast"):
                T("Includes sound from all apps","Incluye el sonido de todas las aplicaciones"),sound);
            summary.Text=Destination+(mode==0?"":"  ·  "+targetName);
            description.Text=SourceName+" · "+(muted?T("Muted","Silenciado"):sound?T("With audio","Con audio"):T("No audio","Sin audio"));
            if(eco) description.Text+=" · Eco";
            if(local!=null && IPAddress.IsLoopback(local)) description.Text+=T(" · This PC only"," · Solo este PC");
            start.Style=active?"stop":"primary";start.Glyph=active?"\uE71A":"\uE768";
            start.Set(active?T("Stop sharing","Detener emisión"):T("Start sharing","Empezar a compartir"));
            if(!active) return;
            zoneButton.Set("","",large);
            zoneButton.GridZone=large?zoomZone:-1;
            zoneButton.AccessibleName=T("Zoom area","Zona de zoom")+(large?" · "+ZoneName(zoomZone):"");
            zoneButton.Enabled=!hidden && !paused;
            // Paused sessions only need to service media and status updates.
            // Keep the 100 ms cadence for moving content and countdown changes.
            int interval=countdown!=null?100:hidden || paused?500:standby?250:100;
            if(clock.Interval!=interval) clock.Interval=interval;
            zoom.Set(large?"Zoom 1×":"Zoom 2×","",large);
            freeze.Set(paused?T("Resume","Reanudar"):T("Freeze","Congelar"),"",paused);
            privacy.Set(hidden?T("Show","Mostrar"):T("Privacy","Privacidad"),"",hidden);
            change.Set(full?T("Change screen","Cambiar de pantalla"):T("Change window","Cambiar de ventana"));
            change.Enabled=countdown==null;
            ecoLive.Set(eco?T("Eco on","Eco activo"):T("Eco off","Eco inactivo"),"",eco);
            privacy.Enabled=!stalled || pending==null;
            mini.Set("Mini");
            qr.Visible=session.IsOpen;
            closed.Visible=!session.IsOpen;
            closed.Text=T("Browser access closed","Acceso web cerrado");
            copy.Set(session.IsOpen?T("Copy link","Copiar enlace"):T("Create new link","Crear enlace nuevo"));
            if(mode==0 || mode==3) {
                if(!session.IsOpen) details.Text=T("Create a new link to invite viewers.","Crea un enlace nuevo para invitar al alumnado.");
                else if(session.MediaStatus=="") details.Text=IPAddress.IsLoopback(local)?
                    T("Local preview on this PC only","Vista local solo en este PC"):
                    T("Scan the QR code or copy the link.","Escanea el QR o copia el enlace.");
            }
            zoom.Enabled=!hidden && !paused;freeze.Enabled=!hidden && (!standby || paused);
            status.Text=hidden?T("Privacy on","Privacidad activada"):paused?T("Frozen","Imagen congelada"):
                mode==0 && !session.IsOpen?T("Link closed","Enlace cerrado"):
                standby?T("Waiting for viewers","Esperando espectadores"):
                missing?T("Waiting for source","Esperando la fuente"):T("Sharing","Emitiendo");
            string area=large && !hidden?"2×  ·  "+ZoneName(zoomZone)+"   /   ":"";
            liveSource.Text=area+(source==null?SourceName:source.ToString());
            instructions.Text=stalled?T("Capture timed out. Restore the source or choose another one. Press Show when ready.",
                "La captura tardó demasiado. Recupera la fuente o elige otra. Pulsa Mostrar cuando estés listo."):
                hidden?T("Check your selection above. Press Show to resume. Browser access keeps its current setting.",
                "Revisa la selección de arriba. Pulsa Mostrar para reanudar. Se conserva el estado del acceso web."):
                !session.IsOpen?T("Previous links no longer work. Viewers may still see a few seconds of buffered video.",
                "Los enlaces anteriores ya no funcionan. Puede quedar vídeo en el búfer durante unos segundos."):
                standby?T("Capture starts when someone opens the link. Share the QR only on trusted networks.",
                "La captura se inicia cuando alguien abre el enlace. Comparte el QR solo en redes de confianza."):
                T("Share the QR only on trusted networks. Check the display before opening private content. Buffered video and audio may continue briefly.",
                "Usa el QR solo en redes de confianza. Comprueba la pantalla antes de abrir información privada. Puede quedar vídeo y audio en el búfer.");
            if(countdown!=null) {
                status.Text=TimerTitle();
                instructions.Text=T("The timer replaces your screen and mutes the stream. Press Show to return to the presentation.",
                    "El temporizador oculta tu pantalla y silencia la emisión. Pulsa Mostrar para volver a la presentación.");
            }
            SyncMini();
        }

        internal static Bitmap MakeQr(string url) {
            using(var generator=new QRCodeGenerator())
            using(var data=generator.CreateQrCode(url,QRCodeGenerator.ECCLevel.M))
            using(var code=new QRCode(data)) return code.GetGraphic(6);
        }

        void Toggle() {
            if(session!=null) {Stop();return;}
            if((mode==1 || mode==2) && IPAddress.IsLoopback(local)) {
                MessageBox.Show(this,T("Choose a local network address in Settings to reach the receiver.",
                    "Elige la dirección de la red local en Ajustes para conectar con el receptor."),"Emite");
                Settings();return;
            }
            if(!PickSource()) return;
            try {
                OpenOutput();
                qr.Image=MakeQr(session.Url);
                sampledAt=captures=0;
                usage=new UsageMeter();
                resources.Text=usage.Read(0,session.WorkerHandle);
                uptime.Restart();
                elapsed.Text="00:00:00";
                details.Text="";
                revision++;missing=true;Render();clock.Start();TickFrame();
            } catch(Exception e) {Stop();MessageBox.Show(this,e.Message,"Emite");}
        }

        void SetPrivacy(bool value,bool timedOut=false) {
            pace.Reset();
            countdown=null;
            hidden=value;
            paused=false;
            stalled=timedOut;
            revision++;
            session.Freeze(false);
            if(hidden) {
                session.Show(null);
                if(projection!=null && !projection.IsDisposed) projection.Frame(null);
            }
            Render();
        }

        void ChangeSource() {
            if(session==null) return;
            if(compact!=null) compact.Close();
            if(!hidden) SetPrivacy(true);
            // The modal picker pumps messages. The receiver can disconnect while it is open.
            if(!PickSource()) return;
            revision++;
            pending=null;
            stalled=large=false;
            zoomZone=Viewport.Center;
            missing=true;
            Render();
        }

        void Stop() {
            revision++;clock.Stop();uptime.Stop();
            if(accessSheet!=null) accessSheet.Close();
            if(compact!=null) compact.Close();
            if(projection!=null) {projection.Dispose();projection=null;}
            previous="";
            if(session!=null) session.Dispose();
            session=null;source=null;
            var old=qr.Image;qr.Image=null;if(old!=null) old.Dispose();
            pending=null;
            pace.Reset();
            countdown=null;
            paused=hidden=large=missing=stalled=muted=standby=false;
            zoomZone=Viewport.Center;
            Render();
        }

        void CheckCaptureTime(long elapsedMs) {
            if(elapsedMs<CaptureLimitMs || hidden || paused || session==null) return;
            SetPrivacy(true,true);
        }

        async void TickFrame() {
            if(session==null || paused || hidden) return;
            // Physical outputs keep running even when there are no web viewers.
            bool idle=mode==0 && !session.HasViewer;
            if(standby!=idle) {
                standby=idle;
                revision++;
                pace.Reset();
                if(idle) session.Show(null);
                Render();
            }
            if(standby) return;
            if(pending!=null) {CheckCaptureTime(captureTime.ElapsedMilliseconds);return;}
            if(!pace.Due()) return;
            int id=revision;
            var item=source;
            var slides=pace.Slides;
            bool magnify=large;
            int zone=zoomZone;
            byte[] data=null;
            captureTime.Restart();
            var read=pending=Task.Run(()=>item.Read(magnify,slides,zone));
            try {data=await read;}
            catch(Exception) {data=null;}
            // An old PrintWindow call can finish after a switch or even a new session.
            if(pending!=read) return;
            pending=null;
            if(stalled) Render();
            if(id!=revision || session==null) return;
            CheckCaptureTime(captureTime.ElapsedMilliseconds);
            if(hidden) return;
            if(data!=null) captures++;
            bool changed=session.Show(data);
            if(!changed && slides!=null) slides.ShareFrame(data,session.PublishedFrame);
            pace.Recorded(changed,eco);
            if(changed && projection!=null && !projection.IsDisposed) projection.Frame(data);
            if(missing!=(data==null)) {missing=data==null;Render();}
        }

        void ChangeAccess(bool open) {
            session.ReplaceInvitation(open);
            var old=qr.Image;
            qr.Image=open?MakeQr(session.Url):null;
            if(old!=null) old.Dispose();
            if(mode==0 && !paused && !hidden) {
                revision++;
                pace.Reset();
                standby=true;
                session.Show(null);
            }
            Render();
        }

        void ManageAccess() {
            if(session==null || accessSheet!=null) return;
            if(compact!=null) compact.Close();
            if(!session.IsOpen) {ChangeAccess(true);return;}
            var current=session;
            int height=Math.Min(606,Screen.FromControl(this).WorkingArea.Height);
            int side=Math.Min(400,height-205);
            using(var sheet=new Sheet(T("Student access","Acceso del alumnado"),height)) {
                var code=new PictureBox {Bounds=new Rectangle((490-side)/2,50,side,side),
                    BackColor=Color.White,Image=qr.Image,SizeMode=PictureBoxSizeMode.Zoom,
                    AccessibleName=T("Session QR code","Código QR de la sesión")};
                sheet.Controls.Add(code);
                var note=Theme.Label(sheet,20,side+57,450,78,T(
                    "Both options disconnect current viewers. A connected display keeps playing. Buffered video may still play briefly.",
                    "Ambas opciones desconectan a los espectadores web. La pantalla conectada sigue emitiendo. Puede quedar vídeo en el búfer."),14);
                note.TextAlign=ContentAlignment.MiddleCenter;
                new Tile(sheet,20,height-60,212,41,"","stop",delegate {sheet.DialogResult=DialogResult.No;})
                    .Set(T("Close access","Cerrar acceso"));
                new Tile(sheet,258,height-60,212,41,"","",delegate {sheet.DialogResult=DialogResult.Yes;})
                    .Set(T("Renew link","Renovar enlace"));
                accessSheet=sheet;
                DialogResult result;
                try {result=sheet.ShowDialog(this);}
                finally {accessSheet=null;code.Image=null;}
                if(current==session && (result==DialogResult.Yes || result==DialogResult.No))
                    ChangeAccess(result==DialogResult.Yes);
            }
        }

        void Copy() {
            if(!session.IsOpen) {ChangeAccess(true);return;}
            try {Clipboard.SetText(session.Url);copy.Set(T("Link copied","Enlace copiado"));}
            catch(ExternalException e) {MessageBox.Show(this,e.Message,"Emite");}
        }
    }
}
