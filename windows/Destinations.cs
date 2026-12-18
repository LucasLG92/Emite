using System;
using System.Diagnostics;
using System.Drawing;
using System.Linq;
using System.Net;
using System.Threading.Tasks;
using System.Windows.Forms;

namespace Emite {
    sealed partial class MainWindow {
        readonly ComboBox output=new ComboBox(), receiver=new ComboBox();
        readonly CheckBox sound=new CheckBox();
        Button search,connect,mini;
        Label outputLabel,details;
        Projection projection;
        bool scanning;
        sealed class Device {
            public string Kind,Address,Name;
            public override string ToString() {return Name+"   "+Address;}
        }

        void AddDestinations() {
            outputLabel=AddLabel(28,255,425,24,14,mint);
            AddList(output,285,225);
            output.Items.AddRange(new object[]{"QR / Web","Google Cast","AirPlay · Video","Miracast"});
            sound.SetBounds(265,281,200,34);
            sound.ForeColor=Color.White;
            Controls.Add(sound);
            receiver.SetBounds(28,332,278,34);
            receiver.DropDownWidth=400;
            receiver.FlatStyle=FlatStyle.Flat;
            Controls.Add(receiver);
            search=AddButton(316,325,126,Scan);
            connect=AddButton(316,325,126,Projection.Connect);
            details=AddLabel(28,373,648,45,14,mint);
            mini=AddButton(558,493,116,Mini);
            output.SelectedIndexChanged+=delegate {LoadReceivers(); Render();};
            output.SelectedIndex=0;
            KeyPreview=true;
            KeyDown+=delegate(object sender,KeyEventArgs e) {
                if(!e.Control || !e.Shift || session==null) return;
                switch(e.KeyCode) {
                    case Keys.Z: zoom.PerformClick();break;
                    case Keys.F: freeze.PerformClick();break;
                    case Keys.P: privacy.PerformClick();break;
                    case Keys.S: start.PerformClick();break;
                    case Keys.M: mini.PerformClick();break;
                    default:return;
                }
                e.SuppressKeyPress=true;
            };
        }

        readonly System.Collections.Generic.Dictionary<Button,Action> commands=
            new System.Collections.Generic.Dictionary<Button,Action>();
        Form compact;
        void Mini() {
            if(session==null || compact!=null) return;
            compact=new Form {Text="Emite",TopMost=true,FormBorderStyle=FormBorderStyle.FixedToolWindow,
                StartPosition=FormStartPosition.CenterScreen,ClientSize=new Size(525,50),BackColor=ink};
            int x=4;
            foreach(var button in new[]{zoom,freeze,privacy,start}) {
                var original=button;
                var small=new Button {Tag=original,Text=button.Text,Left=x,Top=4,Width=125,Height=42,
                    BackColor=button.BackColor,ForeColor=button.ForeColor,FlatStyle=FlatStyle.Flat};
                small.Click+=delegate {if(original.Enabled) commands[original]();};
                compact.Controls.Add(small);
                x+=130;
            }
            compact.FormClosed+=delegate {compact=null; if(!Disposing) WindowState=FormWindowState.Normal;};
            compact.Show();
            WindowState=FormWindowState.Minimized;
            SyncMini();
        }
        void SyncMini() {
            if(compact==null) return;
            foreach(Button small in compact.Controls) {
                var original=(Button)small.Tag;
                small.Text=original==start?T("Stop","Detener"):original.Text;
                small.Enabled=original.Enabled;
            }
        }

        void LoadReceivers() {
            receiver.Items.Clear();
            receiver.Text="";
            receiver.DropDownStyle=output.SelectedIndex==3?ComboBoxStyle.DropDownList:ComboBoxStyle.DropDown;
            if(output.SelectedIndex==3) {
                foreach(var monitor in Screen.AllScreens.Where(s=>!s.Primary))
                    receiver.Items.Add(monitor.DeviceName);
                if(receiver.Items.Count>0) receiver.SelectedIndex=0;
            }
        }

        async void Scan() {
            if(scanning || session!=null) return;
            int mode=output.SelectedIndex;
            scanning=true; Render();
            try {
                string result=await Task.Run(delegate {
                    using(var process=Process.Start(Media.Command("--discover"))) {
                        process.BeginErrorReadLine();
                        var lines=process.StandardOutput.ReadToEndAsync();
                        if(!process.WaitForExit(9000)) {process.Kill();return "";}
                        return lines.Result;
                    }
                });
                if(IsDisposed || mode!=output.SelectedIndex) return;
                receiver.Items.Clear();
                foreach(string row in result.Split('\n')) {
                    var fields=row.Trim().Split('\t');
                    if(fields.Length==4 && fields[0]==(mode==1?"cast":"airplay"))
                        receiver.Items.Add(new Device {Kind=fields[0],Address=fields[1]+":"+fields[2],Name=fields[3]});
                }
                if(receiver.Items.Count>0) receiver.SelectedIndex=0;
                else MessageBox.Show(this,T("No receiver found. Enter its IPv4 address.","No se encontró un receptor. Introduce su dirección IPv4."),"Emite");
            } catch(Exception e) {MessageBox.Show(this,e.Message,"Emite");}
            finally {scanning=false; if(!IsDisposed) Render();}
        }

        void DestinationText(bool live) {
            int mode=output.SelectedIndex;
            bool remote=mode==1 || mode==2;
            outputLabel.Text=T("03    Destination","03    Destino");
            sound.Text=T("System audio","Audio del sistema");
            output.Enabled=receiver.Enabled=sound.Enabled=connect.Enabled=!live && !scanning;
            receiver.Visible=remote || mode==3;
            search.Visible=remote;
            search.Enabled=!live && !scanning;
            start.Enabled=!scanning;
            search.Text=scanning?"…":T("Discover","Buscar");
            connect.Visible=mode==3;
            connect.Text="Win + K";
            mini.Enabled=live; mini.Text="Mini";
            details.Text=mode==3?T("Connect with Win + K, choose Extend, then Refresh. Windows controls Miracast sound. The audio checkbox applies to the web link.",
                "Conecta con Win + K, elige Extender y pulsa Actualizar. Windows controla el sonido de Miracast. La casilla de audio se aplica al enlace web."):
                remote?T("Discover a receiver or enter its IPv4 address and optional port. Keep both devices on the same trusted network.",
                "Busca el receptor o escribe su IPv4 y puerto opcional. Conecta ambos equipos a la misma red de confianza."):
                T("Share the QR or link on your local network. Viewers can unmute the web player.","Comparte el QR o enlace en tu red local. El alumnado puede activar el sonido en el reproductor.");
        }

        internal static bool Endpoint(string text,ref int port,out IPAddress address) {
            var fields=text.Trim().Split(':');
            if(!IPAddress.TryParse(fields[0],out address) || fields[0]!=address.ToString() ||
               address.GetAddressBytes().Length!=4 || fields.Length>2) return false;
            var b=address.GetAddressBytes();
            if(!(b[0]==10 || (b[0]==192 && b[1]==168) || (b[0]==172 && b[1]>=16 && b[1]<=31))) return false;
            return fields.Length==1 || (int.TryParse(fields[1],out port) && port>0 && port<=65535);
        }

        void OpenOutput() {
            int mode=output.SelectedIndex;
            var local=(IPAddress)network.SelectedItem;
            string target="-";
            int port=mode==1?8009:7000;
            if(mode==1 || mode==2) {
                var item=receiver.SelectedItem as Device;
                IPAddress ip;
                if(IPAddress.IsLoopback(local) || !Endpoint(item!=null && receiver.Text==item.ToString()?item.Address:receiver.Text,ref port,out ip))
                    throw new InvalidOperationException(T("Choose a LAN address and enter the receiver's private IPv4.","Elige una IP local e indica la IPv4 privada del receptor."));
                target=ip.ToString();
            } else if(mode==3) {
                var screen=Screen.AllScreens.FirstOrDefault(x=>!x.Primary && x.DeviceName==receiver.Text);
                if(screen==null || ((Capture)source.SelectedItem).IsDisplay(screen.DeviceName))
                    throw new InvalidOperationException(T("Select a different display in Extend mode and refresh.","Selecciona otra pantalla en modo Extender y pulsa Actualizar."));
                projection=new Projection(screen.Bounds);
                projection.Show();
            }
            session=new Session(local);
            if(mode==1 || mode==2 || sound.Checked)
                session.EnableMedia(mode==1?"cast":mode==2?"airplay":"web",target,port,sound.Checked);
        }

        string previous="";
        void UpdateOutput() {
            if(session==null) return;
            if(projection!=null && (projection.IsDisposed || !Screen.AllScreens.Any(x=>x.DeviceName==receiver.Text && !x.Primary))) {
                Stop();return;
            }
            string state=session.MediaStatus;
            if(previous==state) return;
            previous=state;
            switch(state) {
                case "STARTING": details.Text=T("Preparing video…","Preparando vídeo…");break;
                case "READY": details.Text=output.SelectedIndex==1 || output.SelectedIndex==2?
                    T("Video ready. Waiting for the receiver…","Vídeo listo. Esperando al receptor…"):T("Web video ready","Vídeo web listo");break;
                case "PIZARRA_VIDEO_ACCEPTED":details.Text=T("AirPlay accepted. Waiting for playback…","AirPlay aceptado. Esperando reproducción…");break;
                case "PIZARRA_VIDEO_PLAYING":case "CAST_PLAYING": details.Text=T("Receiver reports playback","El receptor confirma reproducción");break;
                case "BUSY":case "PAIRING":case "RECEIVER_ERROR":case "NO_AUDIO":case "MEDIA_ERROR":
                    Stop();
                    MessageBox.Show(this,state=="BUSY"?T("Receiver in use.","Receptor ocupado."):
                        state=="PAIRING"?T("This receiver requires pairing. Classic AirPlay video is unavailable.","Este receptor exige vinculación. AirPlay de vídeo clásico no está disponible."):
                        state=="NO_AUDIO"?T("WASAPI loopback unavailable. Check your output device.","WASAPI no está disponible. Comprueba la salida de audio."):
                        T("Playback failed. Check the receiver and private network.","Falló la reproducción. Comprueba el receptor y la red privada."),"Emite");
                    break;
            }
        }
    }
}
