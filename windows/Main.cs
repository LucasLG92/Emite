using System;
using System.Drawing;
using System.Globalization;
using System.Linq;
using System.Net;
using System.Net.NetworkInformation;
using System.Net.Sockets;
using System.Runtime.InteropServices;
using System.Threading.Tasks;
using System.Windows.Forms;
using QRCoder;

namespace Emite {
    sealed partial class MainWindow : Form {
        [DllImport("user32.dll")] static extern bool SetProcessDPIAware();
        readonly Color mint=Color.FromArgb(120,235,203);
        readonly Color panel=Color.FromArgb(36,59,65);
        readonly Color ink=Color.FromArgb(16,31,37);
        bool es=CultureInfo.CurrentUICulture.TwoLetterISOLanguageName=="es";
        readonly ComboBox source=new ComboBox(), network=new ComboBox();
        readonly PictureBox qr=new PictureBox();
        readonly Timer clock=new Timer { Interval=100 };
        Label subtitle,sourceLabel,networkLabel,status,hint,notice;
        Button start,refresh,copy,zoom,freeze,privacy,language;
        bool paused,hidden,large,busy,missing;
        int revision;
        Session session;
        string T(string en,string spanish) {return es?spanish:en;}

        [STAThread]
        static int Main(string[] args) {
            SetProcessDPIAware();
            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);
            if(args.Contains("--test")) return Tests.Run();
            Application.Run(new MainWindow());
            return 0;
        }

        Label AddLabel(int x,int y,int w,int h,float points,Color color) {
            var label=new Label { Bounds=new Rectangle(x,y,w,h),ForeColor=color,
                Font=new Font("Segoe UI",points,FontStyle.Regular,GraphicsUnit.Pixel),
                TextAlign=ContentAlignment.MiddleLeft };
            Controls.Add(label); return label;
        }
        Button AddButton(int x,int y,int w,Action action) {
            var b=new Button {Bounds=new Rectangle(x,y,w,42),BackColor=panel,ForeColor=Color.White,
                FlatStyle=FlatStyle.Flat, Cursor=Cursors.Hand};
            b.FlatAppearance.BorderSize=0;
            commands[b]=action;
            b.Click+=delegate {action();};
            Controls.Add(b); return b;
        }
        void AddList(ComboBox list,int y,int width) {
            list.Bounds=new Rectangle(28,y,width,32);
            list.DropDownStyle=ComboBoxStyle.DropDownList;
            list.FlatStyle=FlatStyle.Flat;
            list.DropDownWidth=530;
            Controls.Add(list);
        }

        public MainWindow() {
            Text="Emite";
            AutoScaleMode=AutoScaleMode.None;
            Font=new Font("Segoe UI",15,FontStyle.Regular,GraphicsUnit.Pixel);
            ClientSize=new Size(702,625);
            StartPosition=FormStartPosition.CenterScreen;
            FormBorderStyle=FormBorderStyle.FixedSingle;
            MaximizeBox=false;
            BackColor=ink;
            AddLabel(26,12,175,54,38,mint).Text="Emite";
            subtitle=AddLabel(29,65,620,26,16,Color.White);
            language=AddButton(590,22,84,delegate {es=!es; if(session==null && !scanning) Reload(); Render();});
            sourceLabel=AddLabel(28,108,390,25,14,mint);
            AddList(source,138,414);
            networkLabel=AddLabel(28,178,390,25,14,mint);
            AddList(network,208,280);
            refresh=AddButton(320,199,122,Reload);
            qr.Bounds=new Rectangle(470,110,204,204);
            qr.BackColor=Color.White;
            qr.SizeMode=PictureBoxSizeMode.Zoom;
            Controls.Add(qr);
            hint=AddLabel(470,110,204,204,17,Color.LightGray);
            hint.Padding=new Padding(14);
            hint.TextAlign=ContentAlignment.MiddleCenter;
            hint.BackColor=panel;
            hint.BringToFront();
            start=AddButton(28,430,265,Toggle);
            copy=AddButton(303,430,139,Copy);
            zoom=AddButton(28,493,126,delegate {large=!large; revision++; Render();});
            freeze=AddButton(164,493,139,delegate {paused=!paused; session.Freeze(paused); revision++; Render();});
            privacy=AddButton(313,493,129,delegate {
                hidden=!hidden; paused=false; revision++;
                session.Freeze(false);
                if(hidden) {session.Show(null);if(projection!=null) projection.Frame(null);}
                Render();
            });
            status=AddLabel(462,426,212,50,15,mint);
            notice=AddLabel(28,545,646,73,14,Color.LightGray);
            AddDestinations();
            clock.Tick+=delegate { UpdateOutput(); TickFrame(); };
            FormClosing+=delegate {Stop();};
            Reload(); Render();
        }

        void Reload() {
            LoadReceivers();
            source.Items.Clear(); network.Items.Clear();
            foreach(var item in Emite.Capture.Sources(T("Screen","Pantalla"))) source.Items.Add(item);
            if(source.Items.Count>0) source.SelectedIndex=0;
            foreach(var nic in NetworkInterface.GetAllNetworkInterfaces()) {
                if(nic.OperationalStatus!=OperationalStatus.Up) continue;
                foreach(var unicast in nic.GetIPProperties().UnicastAddresses) {
                    var ip=unicast.Address;
                    if(ip.AddressFamily!=AddressFamily.InterNetwork) continue;
                    var b=ip.GetAddressBytes();
                    if(b[0]==10 || (b[0]==192 && b[1]==168) || (b[0]==172 && b[1]>=16 && b[1]<=31))
                        network.Items.Add(ip);
                }
            }
            network.Items.Add(IPAddress.Loopback);
            network.SelectedIndex=0;
        }

        void Render() {
            bool live=session!=null;
            language.Text=es?"English":"Español";
            subtitle.Text=T("Share a window or screen with your class","Comparte una ventana o pantalla con tu clase");
            sourceLabel.Text=T("01    What to share","01    Qué compartir");
            networkLabel.Text=T("02    Local IPv4 address","02    Dirección IPv4 local");
            hint.Visible=!live;
            qr.Visible=live;
            hint.Text=T("Your QR code will appear here when you start sharing.","Aquí aparecerá tu código QR al empezar a compartir.");
            refresh.Text=T("Refresh","Actualizar");
            source.Enabled=network.Enabled=refresh.Enabled=!live;
            start.Text=live?T("Stop sharing","Detener emisión"):T("Start sharing","Empezar a compartir");
            start.BackColor=live?Color.LightSalmon:mint;
            start.ForeColor=ink;
            copy.Text=T("Copy link","Copiar enlace");
            zoom.Text=large?"Zoom 1×":"Zoom 2×";
            freeze.Text=paused?T("Resume","Reanudar"):T("Freeze","Congelar");
            privacy.Text=hidden?T("Show","Mostrar"):T("Privacy","Privacidad");
            copy.Enabled=privacy.Enabled=live;
            zoom.Enabled=live && !hidden && !paused;
            freeze.Enabled=live && !hidden;
            status.Text=!live?T("Ready","Preparado"):hidden?T("Private","Privacidad"):paused?T("Frozen","Congelada"):
                missing?T("Waiting for source","Esperando la fuente"):T("Sharing","Emitiendo");
            notice.Text=T("Trusted networks only. Anyone with the link can view. HTTP · 127.0.0.1 is local only.\nBuffered video and sound may continue briefly after pausing.",
            "Usa una red de confianza. Quien tenga el enlace podrá ver la emisión. HTTP · 127.0.0.1 local.\nAl pausar pueden reproducirse unos segundos de vídeo y audio ya enviados.");
            DestinationText(live);
            SyncMini();
        }

        internal static Bitmap MakeQr(string url) {
            using(var generator=new QRCodeGenerator())
            using(var data=generator.CreateQrCode(url,QRCodeGenerator.ECCLevel.M))
            using(var code=new QRCode(data)) return code.GetGraphic(6);
        }

        void Toggle() {
            if(session!=null) {Stop();return;}
            if(source.SelectedIndex<0) return;
            try {
                OpenOutput();
                qr.Image=MakeQr(session.Url);
                revision++; missing=true;
                Render(); clock.Start(); TickFrame();
            } catch(Exception e) {Stop();MessageBox.Show(this,e.Message,"Emite");}
        }

        void Stop() {
            revision++; clock.Stop();
            if(compact!=null) compact.Close();
            if(projection!=null) {projection.Dispose();projection=null;}
            previous="";
            if(session!=null) session.Dispose();
            session=null;
            var old=qr.Image; qr.Image=null; if(old!=null) old.Dispose();
            paused=hidden=large=missing=false;
            Render();
        }

        async void TickFrame() {
            if(busy || session==null || paused || hidden) return;
            busy=true;
            int id=revision;
            var item=(Capture)source.SelectedItem;
            bool magnify=large;
            byte[] data=null;
            try { data=await Task.Run(()=>item.Read(magnify)); }
            catch(Exception) { data=null; }
            finally {busy=false;}
            if(id!=revision || session==null) return;
            session.Show(data);
            if(projection!=null && !projection.IsDisposed) projection.Frame(data);
            if(missing!=(data==null)) { missing=data==null; Render(); }
        }

        void Copy() {
            try {Clipboard.SetText(session.Url);status.Text=T("Link copied","Enlace copiado");}
            catch(ExternalException e) {MessageBox.Show(this,e.Message,"Emite");}
        }
    }
}
