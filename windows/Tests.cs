using System;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Net;
using System.Text;
using System.Windows.Forms;

namespace Emite {
    sealed partial class MainWindow {
        internal void CheckInterface(Action<bool,string> check) {
            StartPosition=FormStartPosition.Manual;
            Location=new Point(-16000,-16000);
            ShowInTaskbar=false;
            Show();
            es=true;
            Render();
            check(home.Visible && !live.Visible && destinations[0].Selected &&
                  window.Selected && !audio.Selected,"Window-only default with audio off");
            screen.PerformClick();
            audio.PerformClick();
            check(screen.Selected && !window.Selected && description.Text.StartsWith("Pantalla completa · Con audio"),
                  "Spanish source and audio summary");
            BeginInvoke(new Action(delegate {
                var sheet=Application.OpenForms.OfType<Sheet>().Single();
                sheet.Controls.OfType<Tile>().Single(x=>x.Text=="English").PerformClick();
                ((Button)sheet.AcceptButton).PerformClick();
            }));
            settings.PerformClick();
            check(!es && audio.Selected && screen.Selected && description.Text.StartsWith("Full screen · With audio"),
                  "Switch language without losing choices");
            BeginInvoke(new Action(delegate {Application.OpenForms.OfType<Sheet>().Single().Close();}));
            start.PerformClick();
            check(session==null && home.Visible && screen.Selected,"Cancel picker without capturing");
            BeginInvoke(new Action(delegate {
                var sheet=Application.OpenForms.OfType<Sheet>().Single();
                sheet.Controls.OfType<Tile>().Single(x=>x.Text=="AirPlay").PerformClick();
                sheet.Controls.OfType<TextBox>().Single().Text="192.168.1.40";
                ((Button)sheet.AcceptButton).PerformClick();
            }));
            manual.PerformClick();
            check(mode==2 && target=="192.168.1.40:7000" && summary.Text.Contains("AirPlay"),
                  "Manual destination and default port");
            destinations[0].PerformClick();
            check(mode==0 && target=="" && targetName=="","Clear previous receiver");
            session=new Session(IPAddress.Loopback);
            try {
                Render();
                check(!home.Visible && live.Visible && start.Text=="Stop sharing","Session controls");
                freeze.PerformClick();
                check(paused && !zoom.Enabled && freeze.Text=="Resume","Freeze disables zoom");
                privacy.PerformClick();
                check(hidden && !paused && !freeze.Enabled,"Privacy replaces frozen image");
                privacy.PerformClick();
                check(!hidden && zoom.Enabled && freeze.Enabled,"Resume presentation");
                string invitation=session.Url;
                source=Emite.Capture.ForTestWindow(Handle);
                var previousSource=source;
                var card=Tests.Get(invitation+"frame");
                session.Show(new byte[]{1,2,3});
                zoom.PerformClick();
                freeze.PerformClick();
                bool privatePicker=false;
                BeginInvoke(new Action(delegate {
                    var picker=Application.OpenForms.OfType<Sheet>().Single();
                    privatePicker=hidden && !paused && !((Button)picker.AcceptButton).Enabled &&
                        Tests.Get(invitation+"frame").SequenceEqual(card);
                    picker.Close();
                }));
                change.PerformClick();
                check(privatePicker && hidden && source==previousSource && large,
                      "Switching clears the frozen frame before selection and cancel stays private");
                bool explicitSelection=false;
                BeginInvoke(new Action(delegate {
                    var picker=Application.OpenForms.OfType<Sheet>().Single();
                    var list=picker.Controls.OfType<ListBox>().Single();
                    list.SelectedIndex=0;
                    explicitSelection=((Button)picker.AcceptButton).Enabled;
                    ((Button)picker.AcceptButton).PerformClick();
                }));
                Shortcuts(this,new KeyEventArgs(Keys.Control|Keys.Shift|Keys.W));
                check(explicitSelection && source!=previousSource && source.IsMonitor && !large &&
                      hidden && session.Url==invitation && Tests.Get(invitation+"frame").SequenceEqual(card),
                      "New screen keeps invitation and waits for explicit Show");
                privacy.PerformClick();
                check(!hidden && !paused && session.Url==invitation,"Resume with unchanged invitation");
                session.Show(new byte[]{4,5,6});
                CheckCaptureTime(CaptureLimitMs-1);
                check(!hidden,"Responsive captures stay live");
                CheckCaptureTime(CaptureLimitMs);
                check(hidden && stalled && Tests.Get(invitation+"frame").SequenceEqual(card),
                      "Capture deadline replaces stale frame with privacy card");
                start.PerformClick();
                check(session==null && home.Visible && !live.Visible && !large,"Stop returns to setup");
            } finally {Stop();Hide();}
        }
    }

    static class Tests {
        static void Check(bool success,string name) {
            if(!success) throw new Exception(name);
            Console.WriteLine("OK  "+name);
        }
        internal static byte[] Get(string url) {
            using(var client=new WebClient()) {
                client.Proxy=null;
                return client.DownloadData(url);
            }
        }

        public static int Run() {
            try {
                using(var window=new MainWindow()) {
                    window.CheckInterface(Check);
                }
                using(var sample=new Form {FormBorderStyle=FormBorderStyle.None, ShowInTaskbar=false,
                          StartPosition=FormStartPosition.Manual, Location=new Point(-16000,-16000),
                          Size=new Size(320,180), BackColor=Color.Lime}) {
                    sample.Show();
                    sample.Refresh();
                    var source=Capture.ForTestWindow(sample.Handle);
                    using(var frameImage=new Bitmap(new MemoryStream(source.Read(false)))) {
                        var center=frameImage.GetPixel(frameImage.Width/2,frameImage.Height/2);
                        Check(center.G>200 && center.R<40,"Window capture "+center.ToString());
                    }
                    sample.Hide();
                    Check(source.Read(false)==null,"Hidden window stops capture");
                }
                int port=8009;
                IPAddress address;
                Check(MainWindow.Endpoint("192.168.1.40:7000",ref port,out address) && port==7000,"Receiver IP and port");
                Check(!MainWindow.Endpoint("127.0.0.1:8009",ref port,out address) &&
                      !MainWindow.Endpoint("192.168.0.5:99999",ref port,out address),"Reject invalid receivers");
                using(var test=new Bitmap(1600,900))
                using(var g=Graphics.FromImage(test))
                using(var session=new Session(IPAddress.Loopback)) {
                    g.Clear(Color.Navy);
                    g.FillRectangle(Brushes.Red,400,225,800,450);
                    var regular=Session.Encode(test,false);
                    var zoom=Session.Encode(test,true);
                    using(var image=new Bitmap(new MemoryStream(regular)))
                        Check(image.Width==1280 && image.Height==720 && image.GetPixel(10,10).B>80,"Fit");
                    using(var image=new Bitmap(new MemoryStream(zoom)))
                        Check(image.GetPixel(10,10).R>200,"Center zoom");
                    string url=session.Url;
                    using(var code=MainWindow.MakeQr(url)) Check(code.Width>100 && code.Width==code.Height,"QR");
                    Check(Encoding.UTF8.GetString(Get(url)).Contains("frame?t="),"Viewer HTML");
                    bool denied=false;
                    try {Get(url+"wrong");} catch(WebException e) {
                        using(var r=(HttpWebResponse)e.Response) denied=r!=null && r.StatusCode==HttpStatusCode.NotFound;
                    }
                    Check(denied,"Invalid invitation rejected");
                    session.Show(regular);
                    string frame=url+"frame?t=1";
                    Check(Convert.ToBase64String(Get(frame))==Convert.ToBase64String(regular),"JPEG delivery");
                    session.Show(null);
                    using(var image=new Bitmap(new MemoryStream(Get(frame))))
                        Check(image.Width==800 && image.GetPixel(0,0).R<50,"Privacy card");
                    using(var display=new Projection(new Rectangle(-16000,-16000,640,360))) {
                        display.Frame(regular);
                        Check(display.BackgroundImage.Width==1280 && display.FormBorderStyle==FormBorderStyle.None,
                              "Extended display output");
                        display.Frame(null);
                        Check(display.BackgroundImage==null,"Clear extended display");
                    }
                    session.EnableMedia("web","-",0,false);
                    session.Show(regular);
                    for(int i=0;i<150 && session.MediaStatus=="STARTING";i++) System.Threading.Thread.Sleep(100);
                    Check(session.MediaStatus=="READY","HLS worker startup");
                    Check(Encoding.UTF8.GetString(Get(url)).Contains("hls.min.js") &&
                          Get(url+"hls.min.js").Length>10000,"Packaged HLS viewer");
                    string manifest=Encoding.UTF8.GetString(Get(url+"video.m3u8"));
                    string segment=Array.Find(manifest.Split('\n'),x=>x.StartsWith("part"));
                    Check(manifest.Contains("#EXTM3U") && segment!=null && Get(url+segment.Trim())[0]==0x47,
                          "Live MPEG-TS over HTTP");
                    session.Dispose();
                    bool ended=false;
                    try {Get(url);} catch(WebException) {ended=true;}
                    Check(ended,"Session closed");
                    using(var next=new Session(IPAddress.Loopback))
                        Check(new Uri(url).AbsolutePath!=new Uri(next.Url).AbsolutePath,"New invitation");
                }
                return 0;
            } catch(Exception error) {Console.Error.WriteLine(error);return 1;}
        }
    }
}
