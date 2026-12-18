using System;
using System.Drawing;
using System.IO;
using System.Net;
using System.Text;
using System.Windows.Forms;

namespace Emite {
    static class Tests {
        static void Check(bool success,string name) {
            if(!success) throw new Exception(name);
            Console.WriteLine("OK  "+name);
        }
        static byte[] Get(string url) {
            using(var client=new WebClient()) {
                client.Proxy=null;
                return client.DownloadData(url);
            }
        }

        public static int Run() {
            try {
                using(var window=new MainWindow()) {
                    window.CreateControl();
                    Check(window.Controls.Count>10,"Windows UI");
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
