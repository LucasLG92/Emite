using System;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Net;
using System.Text;
using System.Threading;
using System.Threading.Tasks;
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
            check(start.Text=="Elegir ventana" && window.AccessibleRole==AccessibleRole.RadioButton &&
                  window.AccessibilityObject.State.HasFlag(AccessibleStates.Checked) &&
                  !audio.AccessibilityObject.State.HasFlag(AccessibleStates.Checked),"Accessible source choice and next step");
            check(darkChoice.TabStop && !lightChoice.TabStop && window.TabStop && !screen.TabStop,
                  "Only the selected member of each radio pair is a tab stop");
            var navigate=typeof(Tile).GetMethod("ProcessDialogKey",System.Reflection.BindingFlags.Instance|System.Reflection.BindingFlags.NonPublic);
            navigate.Invoke(window,new object[]{Keys.Down});
            check(full && screen.Focused && screen.TabStop && !window.TabStop && start.Text=="Elegir pantalla",
                  "Arrow selects the adjacent source without starting capture");
            navigate.Invoke(screen,new object[]{Keys.Up});
            appearanceFile=Path.Combine(Path.GetTempPath(),Guid.NewGuid().ToString("N"),"appearance.txt");
            try {
                navigate.Invoke(darkChoice,new object[]{Keys.Left});
                check(lightChoice.Focused && lightChoice.TabStop && !darkChoice.TabStop,"Theme keyboard navigation follows selection");
                check(Theme.Light && ReadAppearance(appearanceFile) && lightChoice.Selected &&
                      BackColor.R>245 && Theme.Text.R<40 && window.Selected,"Light Obsidian persists without changing source");
                darkChoice.PerformClick();
                check(!ReadAppearance(appearanceFile) && darkChoice.AccessibilityObject.State.HasFlag(AccessibleStates.Checked) &&
                      BackColor.R==23 && first.BackColor.R==28 && Theme.Text.R==230,"Restore original Obsidian surfaces");
            } finally {
                if(File.Exists(appearanceFile)) File.Delete(appearanceFile);
                if(Directory.Exists(Path.GetDirectoryName(appearanceFile))) Directory.Delete(Path.GetDirectoryName(appearanceFile));
                appearanceFile=null;
            }
            int reads=0;
            BeginInvoke(new Action(delegate {
                var sheet=Application.OpenForms.OfType<Sheet>().Single();
                var search=sheet.Controls.OfType<TextBox>().Single();
                var list=sheet.Controls.OfType<ListBox>().Single();
                var confirm=(Button)sheet.AcceptButton;
                search.Text="  CLASE ";
                check(list.Items.Count==1 && list.SelectedIndex<0 && !confirm.Enabled,"Filter by title without selecting");
                list.SelectedIndex=0;
                search.Text="otra";
                check(list.Items.Count==0 && !confirm.Enabled && sheet.Controls.OfType<Label>().Any(x=>x.Text.Contains("Sin resultados")),
                      "Filtering clears stale consent and explains empty results");
                search.Clear();
                check(list.Items.Count==2 && !confirm.Enabled && reads==1,"Search reuses the window snapshot");
                sheet.Close();
            }));
            check(!PickSourceFrom(delegate {
                reads++;
                return new[]{Emite.Capture.ForTestWindow(Handle,"Clase de música"),
                             Emite.Capture.ForTestWindow(Handle,"Apuntes")};
            }),"Cancelling a search leaves capture off");
            ecoChoice.PerformClick();
            check(eco && ecoChoice.Selected && description.Text.Contains("Eco"),"Eco in setup summary");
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
            check(start.Text=="Choose screen" && screen.Sub.Contains("notifications") &&
                  audio.AccessibilityObject.State.HasFlag(AccessibleStates.Checked),"Desktop and audio warning");
            BeginInvoke(new Action(delegate {
                var sheet=Application.OpenForms.OfType<Sheet>().Single();
                check(sheet.Controls.OfType<Label>().Any(x=>x.Text.Contains("Privacy")),"F1 shortcut guide");
                sheet.Close();
            }));
            Shortcuts(this,new KeyEventArgs(Keys.F1));
            BeginInvoke(new Action(delegate {
                var sheet=Application.OpenForms.OfType<Sheet>().Single();
                var list=sheet.Controls.OfType<ListBox>().Single();
                var confirm=(Button)sheet.AcceptButton;
                check(list.SelectedIndex<0 && !confirm.Enabled,"No implicit source confirmation");
                if(list.Items.Count>0) {
                    list.SelectedIndex=0;
                    check(confirm.Enabled,"Explicit selection enables sharing");
                    sheet.Controls.OfType<Tile>().Single(x=>x.Text=="Refresh").PerformClick();
                    check(list.SelectedIndex<0 && !confirm.Enabled,"Refresh resets source consent");
                }
                sheet.Close();
            }));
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
                var meter=new UsageMeter();
                check(resources.Visible && meter.Read(0,session.WorkerHandle).Contains("RAM ") &&
                      meter.Read(1000,session.WorkerHandle).Contains("%"),"CPU and memory in live view");
                check(!home.Visible && live.Visible && start.Text=="Stop sharing","Session controls");
                check(privacy.Glyph==Symbol.Hide && freeze.Glyph==Symbol.Pause && zoom.Glyph==Symbol.ZoomIn,
                      "Live symbols show the next action");
                copiedUntil=1000;
                UpdateCopyAction();
                check(copy.Glyph==Symbol.Check && copy.Text=="Link copied","Copy feedback shows a tick");
                copiedUntil=0;
                UpdateCopyAction();
                check(copy.Glyph==Symbol.Copy,"Copy feedback resets");
                var originalSession=session;
                lightChoice.PerformClick();
                check(Theme.Light && session==originalSession && live.Visible && qr.BackColor==Color.White &&
                      resources.BackColor==Theme.Side && sound,"Switch live theme without changing the session");
                darkChoice.PerformClick();
                Shortcuts(this,new KeyEventArgs(Keys.Control|Keys.Shift|Keys.E));
                check(!eco && !ecoLive.Selected,"Change Eco without restarting");
                Shortcuts(this,new KeyEventArgs(Keys.Control|Keys.Shift|Keys.A));
                check(muted && mute.Selected && mute.Text=="Unmute stream","Live mute shortcut");
                freeze.PerformClick();
                check(paused && !zoom.Enabled && clock.Interval==500 && freeze.Text=="Resume","Freeze disables zoom and slows polling");
                privacy.PerformClick();
                check(hidden && !paused && !freeze.Enabled,"Privacy replaces frozen image");
                check(privacy.Glyph==Symbol.Show && help.GetToolTip(privacy).StartsWith("Show"),"Privacy action and tooltip change together");
                Shortcuts(this,new KeyEventArgs(Keys.Control|Keys.Shift|Keys.A));
                check(muted && !mute.Enabled && description.Text.Contains("Muted"),"Privacy locks audio shortcut");
                privacy.PerformClick();
                check(!hidden && zoom.Enabled && freeze.Enabled && muted && clock.Interval==100,"Resume presentation without changing mute");
                mute.PerformClick();
                check(!muted && !mute.Selected,"Unmute from session controls");
                freeze.PerformClick();
                check(freeze.Glyph==Symbol.Resume && help.GetToolTip(freeze).StartsWith("Resume"),"Frozen state offers resume");
                check(!muted && !mute.Enabled && description.Text.Contains("Muted"),"Frozen video reports silenced audio");
                freeze.PerformClick();
                check(!muted && mute.Enabled && description.Text.Contains("With audio"),"Live audio restored after freeze");
                BeginInvoke(new Action(delegate {
                    var sheet=Application.OpenForms.OfType<Sheet>().Single();
                    sheet.Controls.OfType<Tile>().Single(x=>x.AccessibleName=="Top right").PerformClick();
                }));
                zoneButton.PerformClick();
                check(zoom.Glyph==Symbol.ZoomOut,"Magnified view offers zoom out");
                check(large && zoomZone==2 && liveSource.Text.Contains("Top right"),"Choose a zoom area");
                Shortcuts(this,new KeyEventArgs(Keys.Control|Keys.Shift|Keys.Right));
                check(zoomZone==2,"Pan stops at the right edge");
                Shortcuts(this,new KeyEventArgs(Keys.Control|Keys.Shift|Keys.Down));
                check(zoomZone==5,"Pan down without resetting zoom");
                freeze.PerformClick();
                Shortcuts(this,new KeyEventArgs(Keys.Control|Keys.Shift|Keys.Home));
                check(zoomZone==5 && !zoneButton.Enabled,"Frozen area cannot move");
                privacy.PerformClick();
                Shortcuts(this,new KeyEventArgs(Keys.Control|Keys.Shift|Keys.Left));
                check(hidden && zoomZone==5 && !zoneButton.Enabled,"Privacy blocks zoom shortcuts");
                privacy.PerformClick();
                Shortcuts(this,new KeyEventArgs(Keys.Control|Keys.Shift|Keys.Home));
                check(large && zoomZone==Viewport.Center,"Center zoom from the keyboard");
                zoom.PerformClick();
                string invitation=session.Url;
                source=Emite.Capture.ForTestWindow(Handle);
                var previousSource=source;
                var card=Tests.Get(invitation+"frame");
                BeginInvoke(new Action(delegate {
                    var picker=Application.OpenForms.OfType<Sheet>().Single();
                    picker.Controls.OfType<Tile>().Single(x=>x.Text=="3 min").PerformClick();
                    ((Button)picker.AcceptButton).PerformClick();
                }));
                Shortcuts(this,new KeyEventArgs(Keys.Control|Keys.Shift|Keys.T));
                check(remaining==180 && hidden && !change.Enabled && session.IsSilent &&
                      !Tests.Get(invitation+"frame").SequenceEqual(card),"Exercise timer replaces capture with a private card");
                session.Mute(true);
                session.Mute(false);
                UpdateTimer(179001);
                check(remaining==1 && session.IsSilent && Countdown.Format(remaining)=="00:01",
                      "Countdown rounds up and stays silent even after unmute");
                UpdateTimer(180000);
                check(remaining==0 && hidden && session.IsSilent && status.Text=="Time’s up",
                      "Timer expiry cannot reveal a source");
                timerButton.PerformClick();
                check(hidden && countdown==null && Tests.Get(invitation+"frame").SequenceEqual(card),
                      "Ending timer returns to privacy");
                privacy.PerformClick();
                check(!hidden && change.Enabled && session.Url==invitation,"Explicit resume preserves invitation");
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
                sound=false;
                session=new Session(IPAddress.Loopback);
                Render();
                TickFrame();
                check(standby && pending==null && clock.Interval==250 && !freeze.Enabled && !mute.Visible,
                      "Silent link slows polling and skips capture until a viewer requests frames");
                ChangeAccess(true);
                var firstUrl=session.Url;
                BeginInvoke(new Action(delegate {accessSheet.Close();}));
                access.PerformClick();
                check(firstUrl==session.Url && qr.Visible,"Closing QR preview keeps the invitation");
                BeginInvoke(new Action(delegate {
                    accessSheet.Controls.OfType<Tile>().Single(x=>x.Text=="Renew link").PerformClick();
                }));
                Shortcuts(this,new KeyEventArgs(Keys.Control|Keys.Shift|Keys.L));
                check(session.Url!=firstUrl && qr.Visible && Tests.Revoked(firstUrl),
                      "Renewing browser access invalidates the first QR");
                string secondUrl=session.Url;
                BeginInvoke(new Action(delegate {
                    accessSheet.Controls.OfType<Tile>().Single(x=>x.Text=="Close access").PerformClick();
                }));
                access.PerformClick();
                check(!session.IsOpen && !qr.Visible && qr.Image==null && closed.Visible &&
                      Tests.Revoked(secondUrl+"frame") && !session.HasViewer,"Close browser access without stopping");
                copy.PerformClick();
                check(session.IsOpen && qr.Visible && session.Url!=secondUrl && Tests.Get(session.Url).Length>0,
                      "Reopen with a fresh QR");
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

        internal static bool Revoked(string url) {
            try {Get(url);return false;}
            catch(WebException error) {
                using(var response=error.Response as HttpWebResponse)
                    return response!=null && response.StatusCode==HttpStatusCode.NotFound;
            }
        }

        static void CheckWebDemand() {
            long now=0;
            using(var session=new Session(IPAddress.Loopback,()=>Interlocked.Read(ref now))) {
                session.EnableWeb(false); // Real HLS worker, no audio endpoint needed on CI.
                string url=session.Url;
                Check(Encoding.UTF8.GetString(Get(url)).Contains("hls.min.js") &&
                      Get(url+"hls.min.js").Length>10000,"Web player loads without encoding");
                session.RefreshWeb();
                Check(Get(url+"watch.js").Length>0 && Get(url+"player.css").Length>0 &&
                      Get(url+"join.css").Length>0, "Watch controls and styles are packaged");
                Check(!session.HasViewer && session.MediaStatus=="","Invitation alone leaves the HLS worker asleep");
                var waiting=Task.Run(()=> {
                    try {Get(url+"video.m3u8");return false;}
                    catch(WebException) {return true;}
                });
                Check(SpinWait.SpinUntil(()=>session.HasViewer,3000),"Manifest is waiting before rotation");
                session.ReplaceInvitation(true);
                Check(waiting.Wait(3000) && waiting.Result && !session.HasViewer &&
                      Revoked(url+"video.m3u8"),"Renewal cancels pending requests and their encoder demand");
                url=session.Url;
                for(int round=0;round<2;round++) {
                    var first=Task.Run(()=>Get(url+"video.m3u8"));
                    var second=Task.Run(()=>Get(url+"video.m3u8"));
                    Check(SpinWait.SpinUntil(()=>session.HasViewer,3000),"Playlist request wakes the session");
                    session.RefreshWeb();
                    session.RefreshWeb();
                    Check(Task.WaitAll(new Task[]{first,second},15000) &&
                          Encoding.UTF8.GetString(first.Result).Contains("#EXTINF:") &&
                          Encoding.UTF8.GetString(second.Result).Contains("#EXTINF:") &&
                          session.MediaStatus=="READY","Concurrent players receive video on the same link");
                    var meter=new UsageMeter();
                    meter.Read(0,IntPtr.Zero);
                    Check(meter.Read(1000,session.WorkerHandle).Contains("CPU …") &&
                          meter.Read(2000,session.WorkerHandle).Contains("%"),"Reset CPU baseline when encoder starts");
                    Interlocked.Add(ref now,29999);
                    session.RefreshWeb();
                    Check(session.MediaStatus=="READY","Keep encoder during viewer grace period");
                    Interlocked.Add(ref now,1);
                    session.RefreshWeb();
                    Check(!session.HasViewer && session.MediaStatus=="" && session.Url==url,
                          "Idle timeout releases encoder without changing invitation");
                }
            }
        }

        static void CheckSymbols() {
            // Reserve a margin around each icon to detect overflow at actual button sizes.
            foreach(int size in new[]{18,21}) {
                using(var bitmap=new Bitmap(size+8,size+8))
                using(var g=Graphics.FromImage(bitmap)) {
                    foreach(Symbol name in Enum.GetValues(typeof(Symbol))) {
                        if(name==Symbol.None) continue;
                        g.Clear(Color.White);
                        Symbols.Draw(g,name,new Rectangle(4,4,size,size),Color.Black,size);
                        int ink=0;
                        for(int y=0;y<bitmap.Height;y++)
                            for(int x=0;x<bitmap.Width;x++) {
                                if(bitmap.GetPixel(x,y).R>190) continue;
                                if(x<4 || y<4 || x>=4+size || y>=4+size)
                                    throw new Exception("Symbol exceeds bounds: "+name);
                                ink++;
                            }
                        if(ink<8) throw new Exception("Blank symbol: "+name);
                        if(name==Symbol.Moon && bitmap.GetPixel(4+size*2/3,4+size/3).R<240)
                            throw new Exception("Moon cutout is obscured");
                    }
                }
                Check(true,"All symbols stay visible and inside their bounds at "+size+" px");
            }
        }

        public static int Run() {
            try {
                CheckSymbols();
                var pace=new CapturePace();
                int normal=0,eco=0,slides=0;
                for(int i=0;i<100;i++) if(pace.Due()) {normal++;pace.Recorded(true,false);}
                pace.Reset();
                for(int i=0;i<100;i++) if(pace.Due()) {eco++;pace.Recorded(true,true);}
                pace.Reset();
                for(int i=0;i<100;i++) if(pace.Due()) {slides++;pace.Recorded(i==0,false);}
                Check(normal==100 && eco==50 && slides==37,"Pacing for motion, Eco and static slides");
                pace.Recorded(true,false);
                Check(pace.Due(),"Full speed after a slide changes");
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
                    var cache=new SlideCache();
                    var still=cache.Encode(test,false);
                    Check(Object.ReferenceEquals(still,cache.Encode(test,false)),"Reuse the encoded slide");
                    session.Show((byte[])still.Clone());
                    cache.ShareFrame(still,session.PublishedFrame);
                    Check(Object.ReferenceEquals(session.PublishedFrame,cache.Encode(test,false)),
                          "Cache shares the published JPEG array");
                    session.Show(null);
                    g.FillRectangle(Brushes.Green,4,8,2,2);
                    var edited=cache.Encode(test,false);
                    Check(!Object.ReferenceEquals(still,edited) && edited.SequenceEqual(Session.Encode(test,false)),
                          "Tiny edits outside the center invalidate a slide");
                    Check(cache.Encode(test,true).SequenceEqual(Session.Encode(test,true)),"Zoom invalidates a slide");
                    g.FillRectangle(Brushes.Navy,4,8,2,2);
                    var regular=Session.Encode(test,false);
                    var zoom=Session.Encode(test,true);
                    using(var grid=new Bitmap(400,320))
                    using(var paint=Graphics.FromImage(grid)) {
                        for(int i=0;i<16;i++)
                            using(var fill=new SolidBrush(Color.FromArgb(8+15*i,8+15*i,8+15*i)))
                                paint.FillRectangle(fill,(i%4)*100,(i/4)*80,100,80);
                        var regionCache=new SlideCache();
                        for(int i=0;i<9;i++) {
                            var view=new Viewport(grid.Size,true,i);
                            using(var cropped=grid.Clone(view.Region,grid.PixelFormat))
                            using(var display=new Bitmap(new MemoryStream(regionCache.Encode(cropped,view))))
                            using(var window=new Bitmap(new MemoryStream(regionCache.Encode(grid,view)))) {
                                int expected=8+15*(i%3+4*(i/3));
                                Check(display.Size==grid.Size && window.Size==grid.Size &&
                                      Math.Abs(display.GetPixel(20,20).R-expected)<5 &&
                                      Math.Abs(window.GetPixel(20,20).R-expected)<5,
                                      "Monitor and window zoom area "+(i+1));
                            }
                        }
                    }
                    var odd=new Viewport(new Size(1921,1081),true,8);
                    Check(odd.Region.Right==1921 && odd.Region.Bottom==1081 && odd.Output.Width==1280,
                          "Odd-sized displays retain the bottom-right edge");
                    var screen=new Viewport(new Size(3840,2160),true);
                    Check(screen.Region.Size==new Size(1920,1080) && screen.Output==new Size(1280,720),
                          "4K zoom reads one quarter of the screen and preserves output resolution");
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
                    Check(!session.HasViewer,"Loading the page alone does not start capture");
                    Check(session.Show(regular) && !session.Show((byte[])regular.Clone()),"Skip exact duplicate frames");
                    session.Mute(true);
                    session.Freeze(true);
                    session.Freeze(false);
                    session.Show(regular);
                    Check(session.IsSilent,"Mute survives freeze and resume");
                    session.Mute(false);
                    Check(!session.IsSilent,"Live audio can resume on a static slide");
                    string frame=url+"frame?t=1";
                    using(var viewer=new WebClient {Proxy=null}) {
                        Check(viewer.DownloadData(frame).SequenceEqual(regular) && session.HasViewer,"JPEG delivery starts demand");
                        string id=viewer.ResponseHeaders["X-Emite-Frame"];
                        viewer.Headers["X-Emite-Frame"]=id;
                        Check(id!=null && viewer.DownloadData(frame).Length==0,"No repeat payload for an unchanged slide");
                        viewer.Headers["X-Emite-Frame"]=id;
                        viewer.Headers["X-Emite-Wait"]="1";
                        var pending=Task.Run(()=>viewer.DownloadData(frame));
                        Check(SpinWait.SpinUntil(()=>session.PendingFrames>0,2000),"Unchanged slides hold a single request");
                        session.Show(null);
                        Check(pending.Wait(2000) && pending.Result.SequenceEqual(session.PublishedFrame) &&
                              session.PendingFrames==0,"Privacy wakes waiting viewers with the new card");
                        viewer.Headers["X-Emite-Frame"]=id;
                        Check(viewer.DownloadData(frame).Length>0 && viewer.ResponseHeaders["X-Emite-Frame"]!=id &&
                              session.IsSilent,"Privacy always invalidates the last frame");
                    }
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
                    string receiver=session.ReceiverUrl;
                    session.ReplaceInvitation(false);
                    Check(Revoked(url+"video.m3u8") && Revoked(url+segment.Trim()) && Revoked(url+"hls.min.js"),
                          "Expired audience cannot fetch playlists, segments or scripts");
                    Check(Revoked(receiver) && Revoked(receiver+"frame") && Get(receiver+"video.m3u8").Length>0 &&
                          Get(receiver+segment.Trim())[0]==0x47,"Receiver keeps media but cannot open the viewer");
                    session.ReplaceInvitation(true);
                    Check(receiver==session.ReceiverUrl && Get(session.Url+"video.m3u8").Length>0 &&
                          Revoked(url+"frame"),"Fresh browser URL leaves receiver route unchanged");
                    session.Dispose();
                    bool ended=false;
                    try {Get(url);} catch(WebException) {ended=true;}
                    Check(ended,"Session closed");
                    using(var next=new Session(IPAddress.Loopback))
                        Check(new Uri(url).AbsolutePath!=new Uri(next.Url).AbsolutePath,"New invitation");
                }
                CheckWebDemand();
                return 0;
            } catch(Exception error) {Console.Error.WriteLine(error);return 1;}
        }
    }
}
