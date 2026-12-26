using System;
using System.Drawing;
using System.Globalization;
using System.Linq;
using System.IO;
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
        Tile access,zoneButton,keys,lightChoice,darkChoice;
        internal string appearanceFile;
        Label hint,inviteTitle,audioState,tipTitle;
        readonly ToolTip help=new ToolTip();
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
        long copiedUntil;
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
            string file=Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),"Emite","appearance.txt");
            Theme.Apply(ReadAppearance(file));
            Application.Run(new MainWindow {appearanceFile=file});
            return 0;
        }

        internal static bool ReadAppearance(string path) {
            try {return File.Exists(path) && File.ReadAllText(path).Trim()=="light";}
            catch(IOException) {return false;}
            catch(UnauthorizedAccessException) {return false;}
        }

        void SetAppearance(bool light) {
            if(Theme.Light==light) return;
            Color previousSide=Theme.Side;
            Theme.Apply(light);
            BackColor=home.BackColor=live.BackColor=Theme.Ink;
            foreach(Control root in new Control[]{this,home,live}) {
                foreach(Control item in root.Controls) {
                    if(item is PictureBox || item is Panel) continue;
                    item.BackColor=item.BackColor==previousSide?Theme.Side:Theme.Ink;
                    if(item is Label) item.ForeColor=item.Font.Bold?Theme.Text:Theme.Muted;
                }
            }
            devices.ForeColor=Theme.Muted;
            Render();
            Invalidate(true);
            if(appearanceFile==null) return;
            try {
                Directory.CreateDirectory(Path.GetDirectoryName(appearanceFile));
                File.WriteAllText(appearanceFile,light?"light":"dark");
            } catch(Exception e) {
                if(!(e is IOException || e is UnauthorizedAccessException)) throw;
                MessageBox.Show(this,T("The theme changed, but couldn't be saved.","El tema ha cambiado, pero no se ha podido guardar."),"Emite");
            }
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
            var brand=Theme.Label(this,62,6,76,38,"Emite",19,true);
            Theme.Drag(this,brand);
            lightChoice=new Tile(this,145,9,38,32,Symbol.Sun,"light",delegate {SetAppearance(true);});
            darkChoice=new Tile(this,186,9,38,32,Symbol.Moon,"dark",delegate {SetAppearance(false);});
            lightChoice.PairWith(darkChoice);
            settings=new Tile(this,650,7,111,36,Symbol.Settings,"plain",Settings);
            keys=new Tile(this,521,7,121,36,Symbol.Keyboard,"plain",ShowKeys);
            keys.Anchor=AnchorStyles.Top|AnchorStyles.Right;
            timerButton=new Tile(this,316,7,195,36,Symbol.Timer,"",ChooseTimer);
            timerButton.Anchor=AnchorStyles.Top|AnchorStyles.Right;
            mute=new Tile(live,568,170,232,46,Symbol.Muted,"",delegate {
                muted=!muted;
                session.Mute(muted);
                Render();
            });
            var minimize=new Tile(this,769,13,24,24,Symbol.Minimize,"circle",delegate {WindowState=FormWindowState.Minimized;});
            restore=new Tile(this,806,13,24,24,Symbol.Maximize,"circle",Maximize);
            var close=new Tile(this,843,13,24,24,Symbol.Close,"circle",Close);
            minimize.AccessibleName="Minimize / Minimizar";
            restore.AccessibleName="Maximize / Maximizar";
            close.AccessibleName="Close / Cerrar";
            foreach(Control c in new Control[]{settings,minimize,restore,close}) c.Anchor=AnchorStyles.Top|AnchorStyles.Right;
            home.Bounds=live.Bounds=new Rectangle(36,68,808,414);
            home.BackColor=live.BackColor=Theme.Ink;
            Controls.Add(home);Controls.Add(live);
            home.Paint+=DrawHome;
            first=Theme.Label(home,54,14,230,34,"",20,true);
            first.BackColor=Theme.Side;
            second=Theme.Label(home,364,12,400,34,"",21,true);
            devices=Theme.Label(home,17,133,271,21,"",13,true);
            devices.BackColor=Theme.Side;devices.ForeColor=Theme.Muted;
            Symbol[] glyphs={Symbol.Link,Symbol.Cast,Symbol.AirPlay,Symbol.Wireless};
            for(int i=0;i<4;i++) {
                int index=i;
                var tile=new Tile(home,12,i==0?58:157+(i-1)*60,274,60,glyphs[i],"row",delegate {ChooseDestination(index);});
                tile.BackColor=Theme.Side;destinations[i]=tile;
            }
            manual=new Tile(home,12,353,153,41,Symbol.Plus,"link",delegate {Receiver(mode==2?2:1,false);});
            manual.BackColor=Theme.Side;
            window=new Tile(home,326,58,474,66,Symbol.Window,"choice",delegate {full=false;Render();});
            screen=new Tile(home,326,132,474,66,Symbol.Display,"choice",delegate {full=true;Render();});
            window.PairWith(screen);
            hint=Theme.Label(home,326,365,474,42,"",14);
            audio=new Tile(home,326,220,474,64,Symbol.Speaker,"switch",delegate {sound=!sound;Render();});
            ecoChoice=new Tile(home,326,292,474,64,Symbol.Eco,"switch",ToggleEco);
            summary=Theme.Label(this,36,511,544,25,"",15,true);
            description=Theme.Label(this,36,536,544,24,"",14);
            start=new Tile(this,625,514,219,46,Symbol.Arrow,"primary",Toggle);
            BuildLive();
            local=Networks().First();
            clock.Tick+=delegate {
                UpdateOutput();
                if(session==null) return;
                long now=uptime.ElapsedMilliseconds;
                if(copiedUntil>0 && now>=copiedUntil) {
                    copiedUntil=0;
                    UpdateCopyAction();
                }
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
            FormClosed+=delegate {clock.Dispose();help.Dispose();};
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
            int x=(ClientSize.Width-808)/2,y=(ClientSize.Height-580)/2;
            home.Location=live.Location=new Point(x,68+y);
            summary.Location=new Point(x,ClientSize.Height-69);
            description.Location=new Point(x,ClientSize.Height-44);
            start.Location=new Point(x+589,ClientSize.Height-62);
            restore.Glyph=WindowState==FormWindowState.Maximized?Symbol.Restore:Symbol.Maximize;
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
            Theme.Mark(g,20,11);
        }

        void DrawHome(object sender,PaintEventArgs e) {
            var g=e.Graphics;
            Theme.Box(g,new Rectangle(0,0,298,410),11,Theme.Side,Theme.Line);
            using(var pen=new Pen(Theme.Line)) g.DrawLine(pen,17,345,281,345);
            for(int i=0;i<2;i++) {
                var rect=new Rectangle(i==0?16:326,17,27,27);
                Theme.Box(g,rect,7,Theme.Chosen);
                Theme.Draw(g,(i+1).ToString(),rect,Theme.Accent,15,true,true);
            }
            using(var pen=new Pen(Theme.Line)) g.DrawLine(pen,327,209,798,209);
        }

        void BuildLive() {
            live.Paint+=delegate(object sender,PaintEventArgs e) {
                var g=e.Graphics;
                Theme.Box(g,new Rectangle(0,0,298,410),11,Theme.Side,Theme.Line);
                using(var pen=new Pen(Theme.Line)) g.DrawLine(pen,326,109,800,109);
                using(var dot=new SolidBrush(status.ForeColor)) g.FillEllipse(dot,328,20,12,12);
            };
            inviteTitle=Theme.Label(live,12,10,274,30,"",16,true);
            inviteTitle.BackColor=Theme.Side;
            inviteTitle.TextAlign=ContentAlignment.MiddleCenter;
            qr.Bounds=new Rectangle(41,49,216,216);
            qr.SizeMode=PictureBoxSizeMode.Zoom;qr.BackColor=Color.White;live.Controls.Add(qr);
            qr.Cursor=Cursors.Hand;
            qr.Click+=delegate {ManageAccess();};
            closed=Theme.Label(live,41,49,216,216,"",18,true);
            closed.BackColor=Theme.Side;
            closed.TextAlign=ContentAlignment.MiddleCenter;
            copy=new Tile(live,23,279,252,42,Symbol.Copy,"",Copy);
            copy.BackColor=Theme.Side;
            access=new Tile(live,23,326,252,36,Symbol.Key,"link",ManageAccess);
            access.BackColor=Theme.Side;
            resources=Theme.Label(live,10,369,278,25,"",13);
            resources.TextAlign=ContentAlignment.MiddleCenter;
            resources.BackColor=Theme.Side;
            elapsed=Theme.Label(live,641,7,159,36,"",14,true);
            elapsed.TextAlign=ContentAlignment.MiddleRight;
            status=Theme.Label(live,351,3,288,44,"",22,true);
            liveSource=Theme.Label(live,326,48,474,27,"",15,true);
            details=Theme.Label(live,326,76,474,26,"",14);
            privacy=new Tile(live,326,117,232,46,Symbol.Hide,"protect",delegate {SetPrivacy(!hidden);});
            freeze=new Tile(live,568,117,232,46,Symbol.Pause,"",delegate {paused=!paused;session.Freeze(paused);revision++;Render();});
            zoom=new Tile(live,326,170,178,46,Symbol.ZoomIn,"",delegate {SetZoom(!large,Viewport.Center);});
            zoneButton=new Tile(live,512,170,46,46,Symbol.None,"",ChooseZone);
            audioState=Theme.Label(live,568,170,232,46,"",14);
            audioState.TextAlign=ContentAlignment.MiddleCenter;
            change=new Tile(live,326,223,232,46,Symbol.Switch,"",ChangeSource);
            ecoLive=new Tile(live,568,223,232,46,Symbol.Eco,"",ToggleEco);
            mini=new Tile(this,651,7,110,36,Symbol.Mini,"",Mini);
            mini.Anchor=AnchorStyles.Top|AnchorStyles.Right;
            tipTitle=Theme.Label(live,326,289,474,25,"",15,true);
            instructions=Theme.Label(live,326,318,474,92,"",14);
            instructions.TextAlign=ContentAlignment.TopLeft;
        }

        void ShowKeys() {
            using(var sheet=new Sheet(T("Keyboard shortcuts","Atajos de teclado"),438)) {
                string[] names={T("Privacy","Privacidad"),T("Freeze / resume","Congelar o reanudar"),
                    T("Mute audio","Silenciar"),T("Zoom / move","Zoom o desplazar"),
                    T("Center zoom","Centrar zoom"),T("Switch source","Cambiar fuente"),
                    T("Student access","Acceso del alumnado"),T("Exercise timer","Temporizador"),
                    T("Eco mode","Modo Eco"),T("Mini mode","Modo mini"),T("Stop sharing","Detener emisión")};
                string[] codes={"P","F","A",T("Z / arrows","Z / flechas"),T("Home","Inicio"),"W","L","T","E","M","S"};
                for(int i=0;i<names.Length;i++) {
                    Theme.Label(sheet,22,51+31*i,220,29,names[i],14,true);
                    var chord=Theme.Label(sheet,250,51+31*i,214,29,T("Ctrl + Shift + ","Ctrl + Mayús + ")+codes[i],14);
                    chord.TextAlign=ContentAlignment.MiddleRight;chord.ForeColor=Theme.Accent;
                }
                Theme.Label(sheet,22,395,450,28,T("During sharing, with Emite or Mini in focus.",
                    "Durante la emisión, con Emite o Mini en primer plano."),13);
                sheet.ShowDialog(compact??(Form)this);
            }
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
                    var cell=new Tile(sheet,20+i%3*152,109+i/3*58,146,50,Symbol.None,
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
            lightChoice.Set(T("Light Obsidian","Obsidian claro"),"",Theme.Light);
            darkChoice.Set(T("Dark Obsidian","Obsidian oscuro"),"",!Theme.Light);
            help.SetToolTip(lightChoice,lightChoice.Text+" · ← / →");
            help.SetToolTip(darkChoice,darkChoice.Text+" · ← / →");
            keys.Set(T("Shortcuts","Atajos"));
            help.SetToolTip(keys,T("Keyboard shortcuts · F1","Atajos de teclado · F1"));
            mini.Visible=mini.Enabled=active;
            access.Visible=access.Enabled=active && session.IsOpen;
            access.Set(T("Manage access","Gestionar acceso"));
            inviteTitle.Text=T("Student access","Acceso del alumnado");
            qr.AccessibleName=T("Enlarge QR code","Ampliar código QR");
            help.SetToolTip(qr,qr.AccessibleName+" · Ctrl + Shift + L");
            timerButton.Visible=timerButton.Enabled=active;
            timerButton.Set(countdown==null?T("Timer","Temporizador"):T("End timer","Quitar temporizador"),"",countdown!=null);
            bool locked=active && (hidden || paused);
            mute.Visible=active && sound;
            mute.Enabled=active && sound && !locked;
            mute.BackColor=Theme.Ink;
            audioState.Visible=active && !sound;
            audioState.Text=T("System audio off","Audio desactivado");
            mute.Glyph=muted?Symbol.Muted:Symbol.Speaker;
            mute.Set(locked?T("Audio paused","Audio en pausa"):
                muted?T("Unmute stream","Activar sonido"):T("Mute stream","Silenciar emisión"),"",muted || locked);
            if(locked) mute.Glyph=Symbol.Muted;
            ecoChoice.Set(T("Eco mode","Modo Eco"),T("Slides and text · Up to 5 fps","Diapositivas y texto · Hasta 5 fps"),eco);
            settings.Set(T("Settings","Ajustes"));
            first.Text=T("Destination","Destino");
            second.Text=T("What to share","Qué compartir");
            devices.Text=T("Receivers","Receptores");
            destinations[0].Set(T("Share by link","Compartir por enlace"),T("QR code for the local network","Código QR para la red local"),mode==0);
            destinations[1].Set("Google Cast",mode==1?targetName:T("Chromecast or TV","Chromecast o televisor"),mode==1);
            destinations[2].Set("AirPlay",mode==2?targetName:T("Apple TV or compatible TV","Apple TV o televisor"),mode==2);
            destinations[3].Set("Miracast",mode==3?targetName:T("Wireless display","Pantalla inalámbrica"),mode==3);
            manual.Set(T("Add by IP","Añadir por IP"));
            window.Set(T("One window","Una ventana"),T("Keep other windows private","Las demás ventanas quedan fuera"),!full);
            screen.Set(T("Full screen","Pantalla completa"),T("Includes notifications","Incluye las notificaciones"),full);
            // Keep routine guidance inside each row. Reserve the note for exceptions.
            hint.Text=full?T("Notifications will be visible. Turn on Do Not Disturb if needed.",
                "Para ocultar las notificaciones, activa No molestar."):
                sound?T("Other apps can be heard even when hidden.","También se oirán las aplicaciones que no estés mostrando."):"";
            if(mode==3) hint.Text=T("Windows manages Miracast audio separately.","Windows controla el audio de Miracast por separado.");
            if(local!=null && IPAddress.IsLoopback(local) && mode==0)
                hint.Text=T("Only this PC can open the link. Choose a network in Settings.",
                    "Solo este PC podrá abrir el enlace. Elige otra red en Ajustes.");
            hint.Visible=hint.Text.Length>0;
            hint.ForeColor=Theme.Muted;
            if(!active) home.Invalidate();
            audio.Set(T("System audio","Audio del sistema"),mode==3?
                T("Only affects the web link","Solo para el enlace web"):
                T("Includes sound from all apps","Incluye el sonido de todas las aplicaciones"),sound);
            summary.Text=Destination+(mode==0?"":"  ·  "+targetName);
            bool quiet=locked || muted || (active && (standby || missing));
            string audioSummary=!sound?T("No audio","Sin audio"):quiet?
                T("Muted","Silenciado"):T("With audio","Con audio");
            if(mode==3) audioSummary=T("Web link · ","Enlace web · ")+audioSummary;
            description.Text=SourceName+" · "+audioSummary;
            if(eco) description.Text+=" · Eco";
            if(local!=null && IPAddress.IsLoopback(local)) description.Text+=T(" · This PC only"," · Solo este PC");
            start.Style=active?"stop":"primary";start.Glyph=active?Symbol.Stop:Symbol.Arrow;
            start.Set(active?T("Stop sharing","Detener emisión"):full?T("Choose screen","Elegir pantalla"):T("Choose window","Elegir ventana"));
            if(!active) return;
            zoneButton.Set("","",large);
            zoneButton.GridZone=large?zoomZone:-1;
            zoneButton.AccessibleName=T("Zoom area","Zona de zoom")+(large?" · "+ZoneName(zoomZone):"");
            zoneButton.Enabled=!hidden && !paused;
            help.SetToolTip(zoneButton,zoneButton.AccessibleName+T(" · Ctrl + Shift + arrows"," · Ctrl + Mayús + flechas"));
            // Paused sessions only need to service media and status updates.
            // Keep the 100 ms cadence for moving content and countdown changes.
            int interval=countdown!=null?100:hidden || paused?500:standby?250:100;
            if(clock.Interval!=interval) clock.Interval=interval;
            zoom.Glyph=large?Symbol.ZoomOut:Symbol.ZoomIn;
            freeze.Glyph=paused?Symbol.Resume:Symbol.Pause;
            privacy.Glyph=hidden?Symbol.Show:Symbol.Hide;
            zoom.Set(large?"Zoom 1×":"Zoom 2×","",large);
            freeze.Set(paused?T("Resume","Reanudar"):T("Freeze","Congelar"),"",paused);
            privacy.Style=hidden?"primary":"";
            privacy.Set(hidden?T("Show","Mostrar"):T("Privacy","Privacidad"),"",hidden);
            change.Set(full?T("Change screen","Cambiar de pantalla"):T("Change window","Cambiar de ventana"));
            change.Enabled=countdown==null;
            ecoLive.Set(eco?T("Eco on","Eco activo"):T("Eco off","Eco inactivo"),"",eco);
            privacy.Enabled=!stalled || pending==null;
            help.SetToolTip(privacy,privacy.Text+T(" · Ctrl + Shift + P"," · Ctrl + Mayús + P"));
            help.SetToolTip(freeze,freeze.Text+T(" · Ctrl + Shift + F"," · Ctrl + Mayús + F"));
            help.SetToolTip(zoom,zoom.Text+T(" · Ctrl + Shift + Z"," · Ctrl + Mayús + Z"));
            help.SetToolTip(mute,mute.Text+T(" · Ctrl + Shift + A"," · Ctrl + Mayús + A"));
            help.SetToolTip(mini,T("Compact controls · Ctrl + Shift + M","Controles compactos · Ctrl + Mayús + M"));
            mini.Set("Mini");
            qr.Visible=session.IsOpen;

            closed.Visible=!session.IsOpen;
            closed.Text=T("Access closed\n\nOld links no longer work","Acceso cerrado\n\nLos enlaces anteriores ya no funcionan");
            UpdateCopyAction();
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
            status.ForeColor=locked?Theme.Text:standby || missing?Theme.Muted:Theme.Accent;
            live.Invalidate();
            string area=large && !hidden?"2×  ·  "+ZoneName(zoomZone)+"   /   ":"";
            liveSource.Text=area+(source==null?SourceName:source.ToString());
            tipTitle.Text=stalled?T("Restore the source","Recupera la fuente"):
                locked?T("Before resuming","Antes de continuar"):
                !session.IsOpen?T("Web access closed","Acceso web cerrado"):
                standby?T("Invite viewers","Invita al alumnado"):
                T("Sharing safely","Comparte con seguridad");
            tipTitle.ForeColor=Theme.Text;
            instructions.Text=stalled?T("Capture timed out. Restore the source or choose another one. Press Show when ready.",
                "La captura tardó demasiado. Recupera la fuente o elige otra. Pulsa Mostrar cuando estés listo."):
                hidden?T("Buffered audio and video may still play briefly. Check the source above, then press Show to resume.",
                "Puede quedar vídeo y audio en el búfer. Revisa la fuente de arriba y pulsa Mostrar para reanudar."):
                paused?T("Viewers see the frozen image. Audio is paused. Resume when you’re ready.",
                "El alumnado ve una imagen fija. El audio está en pausa. Pulsa Reanudar para continuar."):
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
            instructions.ForeColor=Theme.Muted;
            if(mode==3) instructions.Text+=T(" Windows controls Miracast audio separately.",
                " Windows controla el audio de Miracast por separado.");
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
            revision++;clock.Stop();uptime.Stop();copiedUntil=0;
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
            copiedUntil=0;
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
            if(!session.IsOpen) return;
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
                new Tile(sheet,20,height-60,212,41,Symbol.None,"stop",delegate {sheet.DialogResult=DialogResult.No;})
                    .Set(T("Close access","Cerrar acceso"));
                new Tile(sheet,258,height-60,212,41,Symbol.None,"",delegate {sheet.DialogResult=DialogResult.Yes;})
                    .Set(T("Renew link","Renovar enlace"));
                accessSheet=sheet;
                DialogResult result;
                try {result=sheet.ShowDialog(this);}
                finally {accessSheet=null;code.Image=null;}
                if(current==session && (result==DialogResult.Yes || result==DialogResult.No))
                    ChangeAccess(result==DialogResult.Yes);
            }
        }

        void UpdateCopyAction() {
            bool open=session.IsOpen;
            copy.Glyph=!open?Symbol.Plus:copiedUntil>0?Symbol.Check:Symbol.Copy;
            copy.Set(!open?T("Create new link","Crear enlace nuevo"):
                copiedUntil>0?T("Link copied","Enlace copiado"):T("Copy link","Copiar enlace"));
        }

        void Copy() {
            if(!session.IsOpen) {ChangeAccess(true);return;}
            try {Clipboard.SetText(session.Url);copiedUntil=uptime.ElapsedMilliseconds+2500;UpdateCopyAction();}
            catch(ExternalException e) {MessageBox.Show(this,e.Message,"Emite");}
        }
    }
}
