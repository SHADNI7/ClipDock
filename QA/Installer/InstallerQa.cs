#if QA
using System;
using System.IO;
using System.Text;
using System.Linq;
using System.Drawing;
using System.Drawing.Imaging;
using System.Collections.Generic;
using System.Windows.Forms;
using System.Runtime.InteropServices;
internal static class InstallerQa {
 static int ok=0,bad=0;
 static readonly List<string> lines=new List<string>();
 static void Check(bool x,string n){if(x)ok++;else bad++;lines.Add((x?"PASS ":"FAIL ")+n);}
 static bool Refuses(Action f){try{f();return false;}catch(IOException){return true;}catch(UnauthorizedAccessException){return true;}}
 static void Write(string p,string s){Directory.CreateDirectory(Path.GetDirectoryName(p));File.WriteAllText(p,s,new UTF8Encoding(false));}
 static string Fixture(string parent,string name,string exemplar){
  string r=Path.Combine(parent,name);string d=Path.Combine(r,"bin","64bit");Directory.CreateDirectory(d);
  File.Copy(exemplar,Path.Combine(d,"obs64.exe"),false);return r;
 }
 static void SameFile(string path,string expected,string n){Check(File.Exists(path)&&InstallerCore.Digest(File.ReadAllBytes(path))==expected,n);}
 static void SnapshotFonts(Control c,Dictionary<Control,Font> map){map[c]=(Font)c.Font.Clone();foreach(Control x in c.Controls)SnapshotFonts(x,map);}
 static void ScaleFonts(Control c,float targetDpi){
  // Snapshot first, otherwise inherited fonts compound when nested containers change.
  float actual;using(Graphics g=c.CreateGraphics()){actual=g.DpiY;}
  float f=targetDpi/actual;
  Dictionary<Control,Font> map=new Dictionary<Control,Font>();SnapshotFonts(c,map);
  foreach(var pair in map){Font o=pair.Value;pair.Key.Font=new Font(o.FontFamily,o.Size*f,o.Style,o.Unit);o.Dispose();}
 }
 [DllImport("shell32.dll",CharSet=CharSet.Unicode)]static extern uint ExtractIconEx(string file,int index,[Out] IntPtr[] large,[Out] IntPtr[] small,uint count);
 [DllImport("user32.dll")]static extern bool DestroyIcon(IntPtr icon);
 [DllImport("user32.dll")]static extern IntPtr SendMessage(IntPtr hwnd,uint msg,IntPtr wparam,IntPtr lparam);
 [DllImport("user32.dll")]static extern bool PrintWindow(IntPtr hwnd,IntPtr hdc,uint flags);
 [DllImport("user32.dll")]static extern bool GetWindowRect(IntPtr hwnd,out NativeRect r);
 [StructLayout(LayoutKind.Sequential)]struct NativeRect{public int Left,Top,Right,Bottom;}
 static Bitmap RenderIcon(Icon i,int size){var b=new Bitmap(size,size,PixelFormat.Format32bppArgb);using(var g=Graphics.FromImage(b)){g.Clear(Color.Transparent);g.DrawIcon(i,new Rectangle(0,0,size,size));}return b;}
 static Bitmap NeutralBitmap(Image image,int side){var b=new Bitmap(side,side,PixelFormat.Format32bppArgb);using(var g=Graphics.FromImage(b)){g.Clear(Color.FromArgb(22,27,34));g.InterpolationMode=System.Drawing.Drawing2D.InterpolationMode.HighQualityBicubic;g.DrawImage(image,new Rectangle(0,0,side,side));}return b;}
 static double CompareImage(Image actual,string file){
  if(actual==null)return 1;int side=Math.Max(16,Math.Min(256,actual.Width));double best=1;byte[] ico=File.ReadAllBytes(file);int count=BitConverter.ToUInt16(ico,4);
  using(var a=NeutralBitmap(actual,side))for(int i=0;i<count;i++){int entry=6+i*16,len=BitConverter.ToInt32(ico,entry+8),off=BitConverter.ToInt32(ico,entry+12);if(off<0||len<8||off+len>ico.Length)continue;
   using(var ms=new MemoryStream(ico,off,len,false))using(var png=Image.FromStream(ms))using(var b=NeutralBitmap(png,side)){
    double total=0;int n=0;for(int y=0;y<side;y++)for(int x=0;x<side;x++){Color p=a.GetPixel(x,y),q=b.GetPixel(x,y);if(p.R==22&&p.G==27&&p.B==34&&q.R==22&&q.G==27&&q.B==34)continue;total+=Math.Abs(p.R-q.R)+Math.Abs(p.G-q.G)+Math.Abs(p.B-q.B);n++;}if(n>0)best=Math.Min(best,total/(n*3*255.0));
   }
  }return best;
 }
 static double CompareIcon(Icon actual,string file){if(actual==null)return 1;using(var a=RenderIcon(actual,Math.Max(16,actual.Width)))return CompareImage(a,file);}
 static void VerifyIconResource(string release,string ico,string outdir){
  var sizes=new HashSet<int>();using(var f=File.OpenRead(ico))using(var b=new BinaryReader(f)){Check(b.ReadUInt16()==0&&b.ReadUInt16()==1,"source ICO valid icon directory");int count=b.ReadUInt16();for(int i=0;i<count;i++){int w=b.ReadByte(),h=b.ReadByte();sizes.Add(w==0?256:w);b.ReadBytes(14);Check(w==h,"square ICO frame "+(w==0?256:w));}Check(count>=6&&sizes.Contains(16)&&sizes.Contains(32)&&sizes.Contains(48)&&sizes.Contains(256),"multi-size ICO actual frames "+String.Join(",",sizes.OrderBy(x=>x)));}
  Check(ExtractIconEx(release,-1,null,null,0)>0,"release PE has shell icon resource group");using(var associated=Icon.ExtractAssociatedIcon(release)){double d=CompareIcon(associated,ico);Check(associated!=null&&d<.16,"actual Windows associated release EXE icon matches original, normalized pixel error="+d.ToString("F4"));if(associated!=null)using(var b=RenderIcon(associated,associated.Width))b.Save(Path.Combine(outdir,"Explorer-associated-icon.png"),ImageFormat.Png);}
  IntPtr[] large={IntPtr.Zero},small={IntPtr.Zero};uint nicons=ExtractIconEx(release,0,large,small,1);Check(nicons>0&&large[0]!=IntPtr.Zero&&small[0]!=IntPtr.Zero,"Windows ExtractIconEx obtains actual PE large and small icons");
  foreach(var pair in new[]{new KeyValuePair<string,IntPtr>("large",large[0]),new KeyValuePair<string,IntPtr>("small",small[0])})if(pair.Value!=IntPtr.Zero){try{using(var icon=(Icon)Icon.FromHandle(pair.Value).Clone()){double d=CompareIcon(icon,ico);Check(d<.16,"actual PE "+pair.Key+" icon matches original, pixel error="+d.ToString("F4"));using(var b=RenderIcon(icon,icon.Width))b.Save(Path.Combine(outdir,"PE-icon-"+pair.Key+".png"),ImageFormat.Png);}}finally{DestroyIcon(pair.Value);}}
 }
 static void VerifyWindowIcon(Form form,string ico,string outdir,int percent){
  Check(form.Icon!=null&&form.ShowIcon,"DPI "+percent+" managed form enables native icon (actual HWND pixels checked below)");var logos=form.Controls.Find("brandIcon",true);var logo=logos.Length==1?logos[0] as PictureBox:null;double logoError=logo==null?1:CompareImage(logo.Image,ico);Check(logo!=null&&logo.Image!=null&&logoError<.16,"DPI "+percent+" real header logo image matches source PNG frame, error="+logoError.ToString("F4"));
  IntPtr h=SendMessage(form.Handle,0x007F,new IntPtr(0),IntPtr.Zero);if(h==IntPtr.Zero)h=SendMessage(form.Handle,0x007F,new IntPtr(2),IntPtr.Zero);if(h==IntPtr.Zero)h=SendMessage(form.Handle,0x007F,new IntPtr(1),IntPtr.Zero);
  double d=1;if(h!=IntPtr.Zero)using(var icon=(Icon)Icon.FromHandle(h).Clone()){d=CompareIcon(icon,ico);using(var b=RenderIcon(icon,icon.Width))b.Save(Path.Combine(outdir,"Titlebar-icon-"+percent+".png"),ImageFormat.Png);}
  Check(h!=IntPtr.Zero&&d<.16,"DPI "+percent+" actual HWND WM_GETICON matches original pixel error="+d.ToString("F4"));
  NativeRect wr;bool captured=false;if(GetWindowRect(form.Handle,out wr)&&wr.Right>wr.Left&&wr.Bottom>wr.Top){using(var b=new Bitmap(wr.Right-wr.Left,wr.Bottom-wr.Top,PixelFormat.Format32bppArgb)){using(var g=Graphics.FromImage(b)){IntPtr dc=g.GetHdc();try{captured=PrintWindow(form.Handle,dc,2);if(!captured)captured=PrintWindow(form.Handle,dc,0);}finally{g.ReleaseHdc(dc);}}if(captured)b.Save(Path.Combine(outdir,"Installer-native-titlebar-"+percent+".png"),ImageFormat.Png);}}
  Check(captured,"DPI "+percent+" native window titlebar capture on isolated desktop");
 }
 static void Geometry(Control c,string n){
  foreach(Control x in c.Controls){
   if(!x.Visible)continue;
   Rectangle b=x.Bounds,pr=c.ClientRectangle;
   Check(b.Left>=-1&&b.Top>=-1&&b.Right<=pr.Right+2&&b.Bottom<=pr.Bottom+2,n+" bounds "+(x.Name==""?x.GetType().Name:x.Name)+" "+b.ToString()+" parent="+pr.ToString());
   if(x is Label||x is Button||x is CheckBox){
    if(!String.IsNullOrEmpty(x.Text)){
     var f=TextFormatFlags.WordBreak|TextFormatFlags.NoPadding;
     int width=x.ClientSize.Width-(x is CheckBox?Math.Max(15,(int)(x.Font.Size*1.6f)):x is Button?12:2);
     var m=TextRenderer.MeasureText(x.Text,x.Font,new Size(Math.Max(1,width),1000),f);
     Check(m.Height<=x.ClientSize.Height+2,n+" text height "+x.Name+" measured="+m.Height+" actual="+x.ClientSize.Height);
     if(x is Button||x.Name=="versionBadge"){
      var one=TextRenderer.MeasureText(x.Text,x.Font,new Size(2000,1000),TextFormatFlags.NoPadding|TextFormatFlags.SingleLine);
      Check(one.Width<=width+2,n+" text width "+x.Name+" measured="+one.Width+" actual="+width);
     }
    }
   }
   if(x is TextBox&&!(x as TextBox).Multiline)Check(x.Height>=(x as TextBox).PreferredHeight-1,n+" native text field height "+x.Name);
   Geometry(x,n);
  }
 }
 public static int Run(string[] args){
  string parent=args[1],outdir=args[2],exemplar=args[3];
  parent=Path.GetFullPath(parent);outdir=Path.GetFullPath(outdir);
  if(!parent.Contains(@"\ClipDock\work\V106\QA\")||!outdir.Contains(@"\ClipDock\work\V106\QA\"))return 89;
  Directory.CreateDirectory(parent);Directory.CreateDirectory(outdir);
  try{
   string r=Fixture(parent,"Portable OBS Studio with a long destination directory for testing at different display scales",exemplar);
   string d=InstallerCore.Destination(r,true);
   string outside=Path.Combine(r,"plugins","foreign-fixture","preserve.txt");Write(outside,"unrelated");
   string clip=Path.Combine(r,"UserClips","original clip.mp4");Write(clip,"synthetic user content");
   InstallerCore.Install(r,true);Check(Directory.Exists(d),"new exact installation");
   foreach(PayloadFile f in InstallerCore.Files)SameFile(Path.Combine(d,f.Name),f.Hash,"embedded "+f.Name);
   Check(File.ReadAllText(outside)=="unrelated","unrelated plugin preserved");
   InstallerCore.Install(r,true);Check(Directory.GetDirectories(Path.Combine(r,"plugins")).Length==2,"atomic update, no stray stages/backups");
   string dll=Path.Combine(d,"clip-dock.dll");File.AppendAllText(dll,"modified fixture");
   string changed=InstallerCore.Digest(File.ReadAllBytes(dll));
   Check(Refuses(delegate{InstallerCore.Install(r,true);}),"modified owned file blocks update");
   Check(Refuses(delegate{InstallerCore.Uninstall(r,true);}),"modified file blocks delete");
   SameFile(dll,changed,"tampered file left unchanged");
   File.WriteAllBytes(dll,InstallerCore.Files.First(f=>f.Name=="clip-dock.dll").Data);
   string extra=Path.Combine(d,"user-file-preserve.txt");Write(extra,"unknown local content");
   Check(Refuses(delegate{InstallerCore.Install(r,true);}),"unexpected file blocks update");
   Check(Refuses(delegate{InstallerCore.Uninstall(r,true);}),"unexpected file blocks delete");
   Check(File.ReadAllText(extra)=="unknown local content","unexpected file preserved");
   File.Delete(extra);
   string marker=Path.Combine(d,".clipdock-install-v1.sha256");byte[] owned=File.ReadAllBytes(marker);
   File.WriteAllText(marker,Encoding.UTF8.GetString(owned).Replace("clip-dock.dll","..\\foreign-fixture\\preserve.txt"));
   Check(Refuses(delegate{InstallerCore.Uninstall(r,true);}),"traversal marker rejected");
   Check(File.ReadAllText(outside)=="unrelated","traversal target unchanged");
   File.WriteAllBytes(marker,owned);
   InstallerCore.Uninstall(r,true);Check(!Directory.Exists(d),"clean owned uninstall removes only plugin directory");
   Check(File.ReadAllText(clip)=="synthetic user content","user clip preserved");
   Check(File.ReadAllText(outside)=="unrelated","foreign plugin preserved after uninstall");
   Check(InstallerCore.Uninstall(r,true).Contains("не найден"),"absent uninstall idempotent");
   string unowned=Fixture(parent,"UnownedDirectory",exemplar),unknown=InstallerCore.Destination(unowned,true);
   string sentinel=Path.Combine(unknown,"unrelated-owner.txt");Write(sentinel,"other product");
   Check(Refuses(delegate{InstallerCore.Install(unowned,true);}),"unowned directory rejected");
   Check(Refuses(delegate{InstallerCore.Uninstall(unowned,true);}),"unowned delete rejected");
   Check(File.ReadAllText(sentinel)=="other product","unowned data preserved");
   string legacy=Fixture(parent,"LegacyConflict",exemplar),old=Path.Combine(legacy,"obs-plugins","64bit","clip-dock.dll");Write(old,"another copy");
   Check(Refuses(delegate{InstallerCore.Install(legacy,true);}),"duplicate legacy DLL rejected");
   Check(File.ReadAllText(old)=="another copy","legacy DLL preserved");
   Check(Refuses(delegate{InstallerCore.Install(Path.Combine(parent,"Missing"),true);}),"invalid OBS root rejected");
   if(args.Length>4&&args[4]!="--skip-upgrade"){
    // Exact previously delivered local installer payload, inspected as resources only; never execute the old installer.
    string oldR=Fixture(parent,"PreviousVersionFixture",exemplar),oldDest=InstallerCore.Destination(oldR,true);Directory.CreateDirectory(oldDest);
    string oldSetup=Path.GetFullPath(args[4]);var oldAsm=System.Reflection.Assembly.LoadFile(oldSetup);var oldNames=new[]{"clip-dock.dll","README-RU.md","COPYING"};var oldResources=new[]{"ClipDock.payload.dll","ClipDock.payload.readme","ClipDock.payload.license"};
    var hashLines=new List<string>();for(int i=0;i<oldNames.Length;i++){string f=Path.Combine(oldDest,oldNames[i]);using(var from=oldAsm.GetManifestResourceStream(oldResources[i]))using(var to=File.Create(f)){if(from==null)throw new IOException("Prior test payload missing");from.CopyTo(to);}hashLines.Add(InstallerCore.Digest(File.ReadAllBytes(f))+"  "+oldNames[i]);}
    Write(Path.Combine(oldDest,".clipdock-install-v1.sha256"),"ClipDockInstaller/owned-files/v1\n"+String.Join("\n",hashLines)+"\n");
    string config=Path.Combine(oldR,"config","obs-studio","plugin_config","clip-dock","clipdock.json");string legacyCfg="{\"anchor\":31,\"theme\":\"blue\",\"history\":[{\"name\":\"fixture\"}],\"whisperExe\":\"legacy-whisper.exe\",\"whisperModel\":\"legacy-model.bin\"}";Write(config,legacyCfg);
    string keep=Path.Combine(oldR,"clips","old-clip.mp4");Write(keep,"synthetic previous-version clip");string oldSrt=Path.Combine(oldR,"clips","older-existing.srt");Write(oldSrt,"legacy subtitle sentinel");string oldClient=Path.Combine(Path.GetDirectoryName(config),"twitch-client-id.txt"),oldToken=Path.Combine(Path.GetDirectoryName(config),"twitch-session.bin");Write(oldClient,"fixture legacy client ID, not real");Write(oldToken,"fixture legacy token, not real");
    Check(InstallerCore.Digest(File.ReadAllBytes(Path.Combine(oldDest,"clip-dock.dll")))!=PayloadHashes.Dll,"prior exact DLL differs from 1.0.6");
    InstallerCore.Install(oldR,true);SameFile(Path.Combine(oldDest,"clip-dock.dll"),PayloadHashes.Dll,"actual 1.0.5 ownership upgraded to exact 1.0.6 DLL");
    Check(File.ReadAllText(config)==legacyCfg,"previous version config unchanged during upgrade");Check(File.ReadAllText(keep)=="synthetic previous-version clip","previous user clip unchanged during upgrade");Check(File.ReadAllText(oldSrt)=="legacy subtitle sentinel","existing local subtitle preserved unchanged during upgrade");Check(File.ReadAllText(oldClient)=="fixture legacy client ID, not real"&&File.ReadAllText(oldToken)=="fixture legacy token, not real","inert prior credential files preserved during upgrade");
    InstallerCore.Uninstall(oldR,true);Check(!Directory.Exists(oldDest)&&File.ReadAllText(config)==legacyCfg&&File.ReadAllText(keep)=="synthetic previous-version clip","1.0.6 uninstall preserves existing config and clips");Check(File.ReadAllText(oldSrt)=="legacy subtitle sentinel","existing local subtitle preserved unchanged during uninstall");Check(File.ReadAllText(oldClient)=="fixture legacy client ID, not real"&&File.ReadAllText(oldToken)=="fixture legacy token, not real","inert prior credential files preserved during uninstall");
   }
   if(args.Length<7)throw new IOException("QA requires final release installer and source ICO");
   VerifyIconResource(Path.GetFullPath(args[5]),Path.GetFullPath(args[6]),outdir);
   foreach(int percent in new int[]{100,125,150,175}){
    float scale=percent/100f;
    using(SetupForm form=new SetupForm(true,scale)){
     ScaleFonts(form,96f*scale);
     form.SetFixture(r);form.Show();form.PerformLayout();Application.DoEvents();
     Geometry(form,"DPI "+percent);VerifyWindowIcon(form,Path.GetFullPath(args[6]),outdir,percent);
     using(Bitmap bmp=new Bitmap(form.Width,form.Height)){
      form.DrawToBitmap(bmp,new Rectangle(0,0,bmp.Width,bmp.Height));
      bmp.Save(Path.Combine(outdir,"Installer-"+percent+".png"),ImageFormat.Png);
     }
     form.Hide();
    }
   }
  }catch(Exception e){Check(false,e.ToString());}
  lines.Insert(0,"CLIPDOCK INSTALLER QA "+ok+"/"+(ok+bad));
  File.WriteAllLines(Path.Combine(outdir,"installer-qa.txt"),lines.ToArray(),new UTF8Encoding(false));
  return bad==0?0:1;
 }
}
#endif

