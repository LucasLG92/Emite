using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.Linq;
using System.Net;
using System.Net.NetworkInformation;
using System.Net.Sockets;
using System.Threading.Tasks;
using System.Windows.Forms;

namespace Emite {
    sealed partial class MainWindow {
        Form compact;
        Label miniStatus;
        static IEnumerable<IPAddress> Networks() {
            foreach(var nic in NetworkInterface.GetAllNetworkInterfaces()) {
                if(nic.OperationalStatus!=OperationalStatus.Up) continue;
                foreach(var unicast in nic.GetIPProperties().UnicastAddresses) {
                    var ip=unicast.Address;
                    if(ip.AddressFamily!=AddressFamily.InterNetwork) continue;
                    var b=ip.GetAddressBytes();
                    if(b[0]==10 || (b[0]==192 && b[1]==168) || (b[0]==172 && b[1]>=16 && b[1]<=31)) yield return ip;
                }
            }
            yield return IPAddress.Loopback;
        }

        void Settings() {
            using(var sheet=new Sheet(T("Sharing settings","Ajustes de emisión"),390)) {
                Theme.Label(sheet,20,47,450,28,T("Language","Idioma"),15,true);
                var en=new Tile(sheet,20,82,220,42,Symbol.None,"",delegate {});
                var spanish=new Tile(sheet,250,82,220,42,Symbol.None,"",delegate {});
                bool useSpanish=es;
                Action show=delegate {en.Set("English","",!useSpanish);spanish.Set("Español","",useSpanish);};
                en.Run=delegate {useSpanish=false;show();};spanish.Run=delegate {useSpanish=true;show();};show();
                Theme.Label(sheet,20,139,450,28,T("Local IPv4 address","Dirección IPv4 local"),15,true);
                var list=sheet.List(171,120);
                foreach(var ip in Networks().Distinct()) list.Items.Add(ip);
                list.SelectedIndex=Math.Max(0,list.Items.IndexOf(local));
                Theme.Label(sheet,20,293,450,28,T("127.0.0.1 only works on this PC.","127.0.0.1 solo funciona en este PC."),13);
                sheet.Accept(T("Apply","Aplicar"),delegate {
                    es=useSpanish;
                    local=(IPAddress)list.SelectedItem;
                    sheet.DialogResult=DialogResult.OK;
                });
                if(sheet.ShowDialog(this)==DialogResult.OK) Render();
            }
        }

        bool PickSource() {
            return PickSourceFrom(delegate {return Emite.Capture.Sources(T("Screen","Pantalla"));});
        }

        bool PickSourceFrom(Func<IEnumerable<Capture>> readSources) {
            var current=session;
            bool switching=current!=null;
            using(var sheet=new Sheet(full?T("Select a screen","Elige una pantalla"):T("Select a window","Elige una ventana"),full?430:476)) {
                var info=Theme.Label(sheet,20,46,450,60,"",14);
                TextBox search=null;
                if(!full) {
                    var label=T("Search","Buscar");
                    Theme.Label(sheet,20,110,66,32,label,14,true);
                    search=new TextBox {Bounds=new Rectangle(90,112,380,30),Font=Theme.Font(16),
                        BackColor=Theme.Card,ForeColor=Theme.Text,BorderStyle=BorderStyle.FixedSingle,
                        AccessibleName=T("Search by window title","Buscar por título de ventana")};
                    sheet.Controls.Add(search);
                    sheet.Shown+=delegate {search.Focus();};
                }
                var list=sheet.List(full?110:156,240);
                var accept=sheet.Accept(switching?T("Select","Elegir"):T("Share","Compartir"),delegate {
                    if(list.SelectedIndex<0) return;
                    sheet.DialogResult=DialogResult.OK;
                });
                list.SelectedIndexChanged+=delegate {accept.Enabled=list.SelectedIndex>=0;};
                // Filter the existing snapshot. Never enumerate the desktop on every keystroke.
                Capture[] available=null;
                Action filter=delegate {
                    string query=search==null?"":search.Text.Trim();
                    list.BeginUpdate();
                    try {
                        list.Items.Clear();
                        foreach(var item in available)
                            if(query.Length==0 || item.ToString().IndexOf(query,StringComparison.CurrentCultureIgnoreCase)>=0)
                                list.Items.Add(item);
                        list.SelectedIndex=-1;
                        accept.Enabled=false;
                    } finally {list.EndUpdate();}
                    info.Text=available.Length==0?T("No available sources. Open or restore a window and refresh.",
                        "No hay fuentes disponibles. Abre o restaura una ventana y pulsa Actualizar."):
                        list.Items.Count==0?T("No matches. Try another title or clear the search.",
                        "Sin resultados. Prueba otro título o borra la búsqueda."):
                        switching?T("Privacy is on. Choose a source, then press Show in Emite. Cancelling keeps the previous source private.",
                        "Privacidad activada. Elige la fuente y pulsa Mostrar en Emite. Si cancelas, la fuente anterior seguirá oculta."):
                        full?T("Everything on this screen will be visible, including notifications and the QR code.",
                        "Se verá todo lo que haya en la pantalla, incluidas las notificaciones y el QR."):
                        T("Only the selected window will be shown. Keep it open during sharing.",
                        "Solo se verá la ventana seleccionada. Mantenla abierta durante la emisión.");
                };
                Action refresh=delegate {
                    available=readSources().Where(item=>item.IsMonitor==full &&
                        !(mode==3 && item.IsDisplay(target))).ToArray();
                    filter();
                };
                if(search!=null) {
                    search.TextChanged+=delegate {filter();};
                    search.KeyDown+=delegate(object sender,KeyEventArgs e) {
                        if(e.KeyCode==Keys.Down && list.Items.Count>0) {
                            list.Focus();
                            list.SelectedIndex=0;
                            e.SuppressKeyPress=true;
                        }
                    };
                }
                list.AccessibleName=sheet.Text;
                list.DoubleClick+=delegate {accept.PerformClick();};
                new Tile(sheet,20,sheet.Height-60,145,41,Symbol.Refresh,"",refresh).Set(T("Refresh","Actualizar"));
                refresh();
                if(sheet.ShowDialog(this)!=DialogResult.OK || current!=session) return false;
                source=(Capture)list.SelectedItem;
                return true;
            }
        }

        void ChooseDestination(int index) {
            if(index==0) {mode=0;target=targetName="";Render();}
            else if(index==3) Wireless();
            else Receiver(index,true);
        }

        void Wireless() {
            using(var sheet=new Sheet("Miracast",414)) {
                Theme.Label(sheet,20,47,450,74,T(
                    "Connect with Win + K, choose Extend, then refresh. Windows manages the display's audio separately.",
                    "Conecta con Win + K, elige Extender y pulsa Actualizar. Windows controla por separado el sonido de la pantalla."),14);
                var list=sheet.List(182,120);
                var accept=sheet.Accept(T("Select display","Elegir pantalla"),delegate {
                    if(list.SelectedIndex<0) return;
                    mode=3;target=targetName=(string)list.SelectedItem;sheet.DialogResult=DialogResult.OK;
                });
                var empty=Theme.Label(sheet,20,305,450,42,T("No extended display found.","No hay pantallas extendidas."),13);
                Action refresh=delegate {
                    list.Items.Clear();
                    foreach(var monitor in Screen.AllScreens.Where(s=>!s.Primary)) list.Items.Add(monitor.DeviceName);
                    if(list.Items.Count>0) list.SelectedIndex=0;
                    accept.Enabled=list.Items.Count>0;empty.Visible=!accept.Enabled;
                };
                new Tile(sheet,20,127,215,42,Symbol.Cast,"",Projection.Connect).Set("Win + K");
                new Tile(sheet,245,127,225,42,Symbol.Refresh,"",refresh).Set(T("Refresh","Actualizar"));
                refresh();
                if(sheet.ShowDialog(this)==DialogResult.OK) Render();
            }
        }

        static string FindDevices() {
            using(var process=Process.Start(Media.Command("--discover"))) {
                process.BeginErrorReadLine();
                var lines=process.StandardOutput.ReadToEndAsync();
                if(!process.WaitForExit(9000)) {process.Kill();return "";}
                return lines.Result;
            }
        }

        void Receiver(int initial,bool discover) {
            using(var sheet=new Sheet(T("Choose a receiver","Elegir receptor"),463)) {
                int selected=initial;
                var cast=new Tile(sheet,20,51,220,42,Symbol.None,"",delegate {});
                var air=new Tile(sheet,250,51,220,42,Symbol.None,"",delegate {});
                var list=sheet.List(148,120);
                var note=Theme.Label(sheet,20,95,450,50,"",13);
                var ip=new TextBox {Bounds=new Rectangle(20,315,450,32),Font=Theme.Font(17),
                    BackColor=Theme.Dim,ForeColor=Theme.Text,BorderStyle=BorderStyle.FixedSingle};
                sheet.Controls.Add(ip);
                Theme.Label(sheet,20,279,450,30,T("Receiver IPv4 and optional port","IPv4 del receptor y puerto opcional"),14,true);
                var error=Theme.Label(sheet,20,350,450,45,"",13);
                error.ForeColor=Theme.Red;
                var rows=new List<string[]>();
                var addresses=new List<string>();
                list.SelectedIndexChanged+=delegate {if(list.SelectedIndex>=0) ip.Text=addresses[list.SelectedIndex];};
                bool searching=false;
                Action update=delegate {
                    cast.Set("Google Cast","",selected==1);air.Set("AirPlay","",selected==2);
                    list.Items.Clear();addresses.Clear();error.Text="";
                    foreach(var row in rows.Where(row=>row[0]==(selected==1?"cast":"airplay"))) {
                        addresses.Add(row[1]+":"+row[2]);
                        list.Items.Add(row[3]+"   ·   "+row[1]);
                    }
                    note.Text=searching?T("Looking for nearby devices…","Buscando dispositivos cercanos…"):
                        list.Items.Count>0?T("Select a device or enter its address.","Selecciona un dispositivo o indica su dirección."):
                        T("Discover devices or enter the IP shown on the display.","Busca dispositivos o indica la IP que aparece en la pantalla.");
                };
                cast.Run=delegate {if(selected!=1) ip.Clear();selected=1;update();};
                air.Run=delegate {if(selected!=2) ip.Clear();selected=2;update();};
                if(mode==initial) ip.Text=target;
                var search=new Tile(sheet,20,403,145,41,Symbol.Search,"",delegate {});
                search.Set(T("Discover","Buscar"));
                search.Run=async delegate {
                    if(searching) return;
                    searching=true;search.Enabled=false;update();
                    try {
                        var result=await Task.Run((Func<string>)FindDevices);
                        if(sheet.IsDisposed || !sheet.Visible) return;
                        rows.Clear();
                        foreach(string line in result.Split('\n')) {
                            var row=line.Trim().Split('\t');
                            if(row.Length==4) rows.Add(row);
                        }
                        searching=false;search.Enabled=true;update();
                        if(list.Items.Count==0) note.Text=T("No receiver found. You can enter its IP below.",
                            "No se encontró un receptor. Puedes indicar su IP abajo.");
                    } catch(Exception e) {
                        if(sheet.IsDisposed) return;
                        searching=false;search.Enabled=true;update();error.Text=e.Message;
                    }
                };
                var accept=sheet.Accept(T("Select receiver","Elegir receptor"),delegate {
                    int port=selected==1?8009:7000; IPAddress address;
                    if(!Endpoint(ip.Text,ref port,out address)) {
                        error.Text=T("Enter a private IPv4 address, e.g. 192.168.1.40.","Introduce una IPv4 privada, por ejemplo 192.168.1.40.");
                        ip.Focus();return;
                    }
                    mode=selected;target=address+":"+port;
                    targetName=list.SelectedIndex>=0 && addresses[list.SelectedIndex]==target?
                        list.SelectedItem.ToString():target;
                    sheet.DialogResult=DialogResult.OK;
                });
                list.AccessibleName=sheet.Text;
                list.DoubleClick+=delegate {accept.PerformClick();};
                update();
                sheet.Shown+=delegate {if(discover) search.PerformClick();else ip.Focus();};
                if(sheet.ShowDialog(this)==DialogResult.OK) Render();
            }
        }

        void Shortcuts(object sender,KeyEventArgs e) {
            if(e.KeyCode==Keys.F1) {e.SuppressKeyPress=true;ShowKeys();return;}
            if(!e.Control || !e.Shift || session==null) return;
            if(e.KeyCode==Keys.Home || e.KeyCode==Keys.Up || e.KeyCode==Keys.Down ||
               e.KeyCode==Keys.Left || e.KeyCode==Keys.Right) {
                if(e.KeyCode==Keys.Home) SetZoom(true,Viewport.Center);
                else MoveZoom(e.KeyCode==Keys.Left?-1:e.KeyCode==Keys.Right?1:0,
                              e.KeyCode==Keys.Up?-1:e.KeyCode==Keys.Down?1:0);
                e.SuppressKeyPress=true;
                return;
            }
            Tile button;
            switch(e.KeyCode) {
                case Keys.Z:button=zoom;break;
                case Keys.F:button=freeze;break;
                case Keys.P:button=privacy;break;
                case Keys.S:button=start;break;
                case Keys.M:button=mini;break;
                case Keys.W:button=change;break;
                case Keys.E:button=ecoLive;break;
                case Keys.A:button=mute;break;
                case Keys.T:button=timerButton;break;
                case Keys.L:button=session.IsOpen?access:copy;break;
                default:return;
            }
            if(button==mini && compact!=null) compact.Close();
            else if(button.Enabled) button.Run();
            e.SuppressKeyPress=true;
        }

        void Mini() {
            if(session==null || compact!=null) return;
            compact=new Form {Text="Emite",TopMost=true,FormBorderStyle=FormBorderStyle.None,
                StartPosition=FormStartPosition.CenterScreen,ClientSize=new Size(700,58),BackColor=Theme.Ink,
                KeyPreview=true,AutoScaleMode=AutoScaleMode.None};
            Theme.Drag(compact,compact);
            miniStatus=Theme.Label(compact,10,7,111,44,"",13,true);
            miniStatus.TextAlign=ContentAlignment.MiddleCenter;
            Theme.Drag(compact,miniStatus);
            int x=122;
            foreach(var button in new[]{zoom,freeze,privacy,change,start}) {
                int width=button==zoom?92:button==change?88:button==start?89:113;
                var small=new Tile(compact,x,11,width,36,Symbol.None,button==start?"stop":"",button.Run);
                small.Tag=button;
                x+=width+8;
            }
            var back=new Tile(compact,x,11,36,36,Symbol.Restore,"",delegate {compact.Close();});
            back.AccessibleName=T("Restore window","Restaurar ventana");
            compact.CancelButton=back;compact.KeyDown+=Shortcuts;
            var oldState=WindowState;
            compact.FormClosed+=delegate {compact=null;if(!Disposing) WindowState=oldState;};
            compact.Show();
            WindowState=FormWindowState.Minimized;
            SyncMini();
        }

        void SyncMini() {
            if(compact==null) return;
            miniStatus.Text=countdown!=null?Countdown.Format(remaining):hidden?T("Private","Privacidad"):paused?T("Frozen","Congelada"):
                standby || missing?T("Waiting","En espera"):muted?T("Muted","Silenciado"):large?"2×  "+ZoneIcons[zoomZone]:status.Text;
            foreach(var small in compact.Controls.OfType<Tile>()) {
                var original=small.Tag as Tile;
                if(original==null) continue;
                if(original==privacy) small.Style=privacy.Style;
                small.Set(original==start?T("Stop","Detener"):original==change?T("Change","Cambiar"):original.Text,"",original.Selected);
                small.Enabled=original.Enabled;
            }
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
            string address="-";
            int port=mode==1?8009:7000;
            if(mode==1 || mode==2) {
                IPAddress ip;
                if(IPAddress.IsLoopback(local) || !Endpoint(target,ref port,out ip))
                    throw new InvalidOperationException(T("Choose a LAN address and enter the receiver's private IPv4.","Elige una IP local e indica la IPv4 privada del receptor."));
                address=ip.ToString();
            } else if(mode==3) {
                var screen=Screen.AllScreens.FirstOrDefault(x=>!x.Primary && x.DeviceName==target);
                if(screen==null || source.IsDisplay(screen.DeviceName))
                    throw new InvalidOperationException(T("Select a different display in Extend mode and refresh.","Selecciona otra pantalla en modo Extender y pulsa Actualizar."));
                projection=new Projection(screen.Bounds);
                projection.Show();
            }
            session=new Session(local);
            if(mode==1 || mode==2) session.EnableMedia(mode==1?"cast":"airplay",address,port,sound);
            else if(sound) session.EnableWeb(true);
        }

        string previous="";
        void UpdateOutput() {
            if(session==null) return;
            if(projection!=null && (projection.IsDisposed || !Screen.AllScreens.Any(x=>x.DeviceName==target && !x.Primary))) {
                Stop();return;
            }
            try {session.RefreshWeb();}
            catch(Exception e) {Stop();MessageBox.Show(this,e.Message,"Emite");return;}
            string state=session.MediaStatus;
            if(previous==state) return;
            previous=state;
            switch(state) {
                case "":Render();break;
                case "STARTING": details.Text=T("Preparing video…","Preparando vídeo…");break;
                case "READY": details.Text=mode==1 || mode==2?
                    T("Video ready. Waiting for the receiver…","Vídeo listo. Esperando al receptor…"):T("Web video ready","Vídeo web listo");break;
                case "EMITE_VIDEO_ACCEPTED":details.Text=T("AirPlay accepted. Waiting for playback…","AirPlay aceptado. Esperando reproducción…");break;
                case "EMITE_VIDEO_PLAYING":case "CAST_PLAYING": details.Text=T("Receiver reports playback","El receptor confirma reproducción");break;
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
