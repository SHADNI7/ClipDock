// ClipDock installer. Original local-only, no network/registry modifications or bundled FFmpeg.
using System;
using System.IO;
using System.Text;
using System.Linq;
using System.Diagnostics;
using System.Collections.Generic;
using System.Security.Cryptography;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Drawing;
using System.Windows.Forms;

internal sealed class PayloadFile {
 public readonly string Name,Hash;
 public readonly byte[] Data;
 public PayloadFile(string name,string resource,string expected){
  Name=name; Hash=expected.ToLowerInvariant();
  using(Stream s=Assembly.GetExecutingAssembly().GetManifestResourceStream(resource)){
   if(s==null)throw new InvalidDataException("Нет встроенного файла "+name);
   using(MemoryStream m=new MemoryStream()){s.CopyTo(m);Data=m.ToArray();}
  }
  if(InstallerCore.Digest(Data)!=Hash)throw new InvalidDataException("Не совпадает контрольная сумма "+Name);
 }
}
internal static class InstallerCore {
 public const string Version="1.0.6";
 const string Owner=".clipdock-install-v1.sha256";
 const string Signature="ClipDockInstaller/owned-files/v1";
 static readonly string[] Names={"clip-dock.dll","README-RU.md","COPYING"};
 static readonly StringComparer Cmp=StringComparer.OrdinalIgnoreCase;
 static PayloadFile[] payload;
 public static PayloadFile[] Files {
  get{
   if(payload==null)payload=new PayloadFile[]{
    new PayloadFile(Names[0],"ClipDock.payload.dll",PayloadHashes.Dll),
    new PayloadFile(Names[1],"ClipDock.payload.readme",PayloadHashes.Readme),
    new PayloadFile(Names[2],"ClipDock.payload.license",PayloadHashes.License)
   };
   return payload;
  }
 }
 public static string Digest(byte[] b){using(SHA256 s=SHA256.Create())return Hex(s.ComputeHash(b));}
 static string Hex(byte[] b){return BitConverter.ToString(b).Replace("-","").ToLowerInvariant();}
 static string DigestPath(string path){
  using(FileStream f=new FileStream(path,FileMode.Open,FileAccess.Read,FileShare.Read))
  using(SHA256 s=SHA256.Create())return Hex(s.ComputeHash(f));
 }
 static string Canon(string p){
  if(String.IsNullOrWhiteSpace(p))throw new IOException("Выберите папку OBS Studio.");
  string s=Path.GetFullPath(p.Trim()).TrimEnd(Path.DirectorySeparatorChar,Path.AltDirectorySeparatorChar);
  if(s.StartsWith(@"\\",StringComparison.Ordinal) || s.Length<4)throw new IOException("Нужна локальная папка OBS Studio, не сетевой путь и не корень диска.");
  if(s.IndexOfAny(Path.GetInvalidPathChars())>=0)throw new IOException("Недопустимый путь.");
  return s;
 }
 static string Child(string p,string n){
  string a=Path.GetFullPath(Path.Combine(p,n));
  if(!a.StartsWith(p+Path.DirectorySeparatorChar,StringComparison.OrdinalIgnoreCase))throw new IOException("Небезопасный путь.");
  return a;
 }
 static void RejectReparse(string p){
  string full=Path.GetFullPath(p); string root=Path.GetPathRoot(full);
  string rest=full.Substring(root.Length); string cursor=root;
  foreach(string part in rest.Split(new char[]{Path.DirectorySeparatorChar,Path.AltDirectorySeparatorChar},StringSplitOptions.RemoveEmptyEntries)){
   cursor=Path.Combine(cursor,part);
   try{
    FileAttributes a=File.GetAttributes(cursor);
    if((a&FileAttributes.ReparsePoint)!=0)throw new IOException("Ссылка или точка повторной обработки: "+cursor);
   }catch(FileNotFoundException){}catch(DirectoryNotFoundException){}
  }
 }
 public static string ObsBinary(string root){
  root=Canon(root); RejectReparse(root);
  string p=Child(root,"bin\\64bit\\obs64.exe");
  RejectReparse(p);
  if(!File.Exists(p))throw new IOException("В папке нет bin\\64bit\\obs64.exe.");
  try {
   using(FileStream f=new FileStream(p,FileMode.Open,FileAccess.Read,FileShare.Read))
   using(BinaryReader b=new BinaryReader(f)){
    if(f.Length<1024||b.ReadUInt16()!=0x5a4d)throw new IOException("Не найден корректный x64 OBS.");
    f.Position=0x3c; uint offset=b.ReadUInt32(); if(offset>f.Length-8)throw new IOException("Повреждён заголовок OBS.");
    f.Position=offset;if(b.ReadUInt32()!=0x00004550||b.ReadUInt16()!=0x8664)throw new IOException("Требуется 64-битная версия OBS.");
   }
   FileVersionInfo v=FileVersionInfo.GetVersionInfo(p);
   if(v.FileMajorPart!=33)throw new IOException("ClipDock проверен для OBS 33.0.3 x64. Выберите OBS Studio 33.");
  }catch(UnauthorizedAccessException){throw new IOException("Нет доступа к файлу OBS Studio.");}
  return p;
 }
 public static string Destination(string root,bool portable){
  root=Canon(root);
  string parent=portable?Child(root,"plugins"):Child(Canon(Environment.GetFolderPath(Environment.SpecialFolder.CommonApplicationData)),"obs-studio\\plugins");
  if(parent.Length+1+16+32+1+24>248)throw new IOException("Путь к OBS слишком длинный для безопасного обновления. Выберите более короткий локальный путь.");
  return Child(parent,"clip-dock");
 }
 static void ValidateRoots(string obsRoot,bool portable,bool uninstall){
  string bin=ObsBinary(obsRoot); string dest=Destination(obsRoot,portable);
  RejectReparse(dest);
  // Never update a loaded module. In portable mode, other independently installed OBS instances are not touched.
  foreach(Process p in Process.GetProcessesByName("obs64")){
   try{
    if(!portable)throw new IOException("Закройте OBS Studio перед установкой/удалением.");
    string actual;
    try{actual=Path.GetFullPath(p.MainModule.FileName);}catch{throw new IOException("Невозможно проверить открытый OBS. Закройте OBS перед изменением.");}
    if(Cmp.Equals(actual,bin))throw new IOException("Закройте выбранный OBS Studio перед изменением.");
   }finally{p.Dispose();}
  }
  if(!uninstall){
   string legacy=Child(Canon(obsRoot),"obs-plugins\\64bit\\clip-dock.dll");
   if(File.Exists(legacy))throw new IOException("Найдена другая копия ClipDock в старом каталоге OBS. Ничего не изменено.");
   foreach(string key in new string[]{"OBS_PLUGINS_PATH","OBS_LEGACY_PLUGINS_PATH"}){
    string other=Environment.GetEnvironmentVariable(key);
    if(!String.IsNullOrWhiteSpace(other)){
     try{
      string o=Canon(other);
      string alternate=Child(o,key=="OBS_PLUGINS_PATH"?"clip-dock\\clip-dock.dll":"clip-dock.dll");
      if(!Cmp.Equals(alternate,Child(dest,"clip-dock.dll"))&&File.Exists(alternate))throw new IOException("Обнаружена другая копия ClipDock в "+key+".");
     }catch(ArgumentException){throw new IOException("Переменная OBS с небезопасным путём: "+key);}
    }
   }
  }
 }
 static bool Exists(string path){return Directory.Exists(path)||File.Exists(path);}
 static string HashLine(PayloadFile f){return f.Hash+"  "+f.Name;}
 static bool ValidHex(string s){return s.Length==64&&s.All(c=>Uri.IsHexDigit(c));}
 static Dictionary<string,string> ValidateOwned(string dir){
  RejectReparse(dir);
  if(!Directory.Exists(dir))throw new IOException("Папка ClipDock не существует.");
  string marker=Child(dir,Owner);
  if(!File.Exists(marker))throw new IOException("Папка не принадлежит установщику ClipDock. Ничего не изменено.");
  RejectReparse(marker);
  if(new FileInfo(marker).Length>4096)throw new IOException("Повреждена метка владения.");
  string[] lines=File.ReadAllLines(marker,Encoding.UTF8);
  if(lines.Length!=Names.Length+1||lines[0]!=Signature)throw new IOException("Повреждена метка владения.");
  Dictionary<string,string> declared=new Dictionary<string,string>(Cmp);
  for(int i=1;i<lines.Length;i++){
   string line=lines[i];
   if(line.Length<67||line.Substring(64,2)!="  ")throw new IOException("Неверная запись метки владения.");
   string hash=line.Substring(0,64), name=line.Substring(66);
   if(!ValidHex(hash)||!Names.Contains(name,Cmp)||declared.ContainsKey(name))throw new IOException("Неизвестный или повторный файл метки владения.");
   declared.Add(name,hash.ToLowerInvariant());
  }
  foreach(string entry in Directory.GetFileSystemEntries(dir)){
   string name=Path.GetFileName(entry);
   RejectReparse(entry);
   if(Directory.Exists(entry)||(!Cmp.Equals(name,Owner)&&!declared.ContainsKey(name)))throw new IOException("В папке ClipDock обнаружены сторонние файлы. Ничего не изменено: "+name);
  }
  foreach(string name in Names){
   string p=Child(dir,name); RejectReparse(p);
   if(!File.Exists(p)||!declared.ContainsKey(name)||DigestPath(p)!=declared[name])throw new IOException("Файл ClipDock изменён или отсутствует: "+name+". Ничего не изменено.");
  }
  return declared;
 }
 static void WriteNew(string path,byte[] buffer){
  using(FileStream f=new FileStream(path,FileMode.CreateNew,FileAccess.Write,FileShare.None)){f.Write(buffer,0,buffer.Length);f.Flush(true);}
 }
 static void RemoveKnown(string dir,bool verify){
  RejectReparse(dir);
  if(verify)ValidateOwned(dir);
  // Nonrecursive, explicit names only. A racing unexpected file always remains intact.
  foreach(string n in Names){string p=Child(dir,n);if(File.Exists(p)){RejectReparse(p);File.Delete(p);}}
  string marker=Child(dir,Owner);if(File.Exists(marker)){RejectReparse(marker);File.Delete(marker);}
  Directory.Delete(dir,false);
 }
 public static string Install(string obsRoot,bool portable){
  ValidateRoots(obsRoot,portable,false);
  string target=Destination(obsRoot,portable),parent=Path.GetDirectoryName(target);
  bool had=Exists(target);
  if(had)ValidateOwned(target);
  // Validate payload hashes before filesystem writes.
  PayloadFile[] supplied=Files;
  RejectReparse(parent);Directory.CreateDirectory(parent);RejectReparse(parent);
  string stage=Child(parent,".clipdock-stage-"+Guid.NewGuid().ToString("N"));
  string backup=Child(parent,".clipdock-backup-"+Guid.NewGuid().ToString("N"));
  if(Exists(stage)||Exists(backup))throw new IOException("Временная папка уже существует.");
  Directory.CreateDirectory(stage);
  bool staged=true,movedOld=false,committed=false;
  try{
   RejectReparse(stage);
   foreach(PayloadFile f in supplied)WriteNew(Child(stage,f.Name),f.Data);
   string marker=Signature+"\n"+String.Join("\n",supplied.Select(HashLine).ToArray())+"\n";
   WriteNew(Child(stage,Owner),new UTF8Encoding(false).GetBytes(marker));
   ValidateOwned(stage);
   if(had){ValidateOwned(target);Directory.Move(target,backup);movedOld=true;}
   else if(Exists(target))throw new IOException("Папка назначения появилась во время установки.");
   try{Directory.Move(stage,target);staged=false;committed=true;ValidateOwned(target);}
   catch{
    if(committed){try{Directory.Move(target,stage);staged=true;committed=false;}catch{throw new IOException("Операция прервана; резервная копия каталога оставлена: "+backup);}}
    if(movedOld&&!Exists(target)){Directory.Move(backup,target);movedOld=false;}throw;
   }
   if(movedOld){try{RemoveKnown(backup,true);movedOld=false;}catch{return "Установлено, контрольные суммы совпадают. Предыдущий каталог оставлен: "+backup;}}
   return (had?"Обновлено":"Установлено")+". Контрольные суммы совпадают. Откройте ClipDock в меню док-панелей OBS.";
  }finally{
   if(staged&&Directory.Exists(stage)){try{RemoveKnown(stage,false);}catch{/* Never recurse into foreign files. */}}
  }
 }
 public static string Uninstall(string obsRoot,bool portable){
  ValidateRoots(obsRoot,portable,true);
  string target=Destination(obsRoot,portable);
  if(!Exists(target))return "ClipDock не найден в выбранной папке.";
  ValidateOwned(target);
  string parent=Path.GetDirectoryName(target);
  string temp=Child(parent,".clipdock-remove-"+Guid.NewGuid().ToString("N"));
  Directory.Move(target,temp);
  try{RemoveKnown(temp,true);}catch{
   if(!Exists(target)&&Directory.Exists(temp)){try{Directory.Move(temp,target);}catch{}}
   throw;
  }
  return "ClipDock удалён. Настройки OBS и сохранённые клипы не затронуты.";
 }
}

internal sealed class SetupForm:Form {
 TextBox obsPath,target;
 CheckBox portable;
 Label version,status,info;
 Button setup,remove,browse;
 readonly bool qa;
 readonly float qaScale;
 static readonly Color Bg=Color.FromArgb(21,27,34),Card=Color.FromArgb(36,45,54),Fg=Color.FromArgb(232,239,243),Sub=Color.FromArgb(161,176,188),Accent=Color.FromArgb(82,185,173);
 static Icon BrandIcon(int size){
  using(Stream s=Assembly.GetExecutingAssembly().GetManifestResourceStream("ClipDock.brand.ico")){
   if(s==null)throw new InvalidDataException("Нет встроенного значка ClipDock");
   using(Icon i=new Icon(s,new Size(size,size)))return (Icon)i.Clone();
  }
 }
 public SetupForm(bool qaMode=false,float scale=1){
  qa=qaMode;qaScale=scale;
  Text="ClipDock • Установка";Name="clipdockInstaller";Icon=BrandIcon(32);ShowIcon=true;
  FormBorderStyle=FormBorderStyle.FixedDialog;MaximizeBox=false;MinimizeBox=false;StartPosition=FormStartPosition.CenterScreen;
  BackColor=Bg;ForeColor=Fg;Font=new Font("Segoe UI",10f);
  AutoScaleMode=qa?AutoScaleMode.None:AutoScaleMode.Dpi;AutoScaleDimensions=new SizeF(96,96);
  ClientSize=new Size(572,470);
  var t=new TableLayoutPanel(){Name="rootLayout",Dock=DockStyle.Fill,Padding=new Padding(17,11,17,11),ColumnCount=1,RowCount=7,BackColor=Bg};
  t.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,100));
  foreach(float h in new float[]{62,38,116,86,48,64,34})t.RowStyles.Add(new RowStyle(SizeType.Absolute,h));
  Controls.Add(t);
  var header=new TableLayoutPanel(){Name="header",Dock=DockStyle.Fill,ColumnCount=3,RowCount=1,Margin=new Padding(0)};
  header.ColumnStyles.Add(new ColumnStyle(SizeType.Absolute,62));header.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,70));header.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,30));header.RowStyles.Add(new RowStyle(SizeType.Percent,100));
  var title=new Label(){Name="productTitle",Text="ClipDock",Dock=DockStyle.Fill,TextAlign=ContentAlignment.MiddleLeft,Font=new Font("Segoe UI",25f,FontStyle.Bold),ForeColor=Fg,Margin=new Padding(0)};
  version=new Label(){Name="versionBadge",Text="v"+InstallerCore.Version,Font=new Font("Segoe UI",13f,FontStyle.Bold),ForeColor=Accent,TextAlign=ContentAlignment.MiddleRight,Dock=DockStyle.Fill,Margin=new Padding(0,7,4,0)};
  var logo=new PictureBox(){Name="brandIcon",Dock=DockStyle.Fill,Margin=new Padding(0,5,8,5),SizeMode=PictureBoxSizeMode.Zoom};
  using(Stream image=Assembly.GetExecutingAssembly().GetManifestResourceStream("ClipDock.brand.png")){if(image==null)throw new InvalidDataException("Нет логотипа ClipDock");using(Image original=Image.FromStream(image))logo.Image=new Bitmap(original);}
  header.Controls.Add(logo,0,0);header.Controls.Add(title,1,0);header.Controls.Add(version,2,0);t.Controls.Add(header,0,0);
  t.Controls.Add(new Label(){Name="compatibility",Text="Нативный док для OBS Studio 33.0.3 • Windows x64",Dock=DockStyle.Fill,ForeColor=Sub,Margin=new Padding(0),TextAlign=ContentAlignment.MiddleLeft},0,1);
  var card=new TableLayoutPanel(){Name="obsCard",Dock=DockStyle.Fill,BackColor=Card,Padding=new Padding(12,6,12,6),Margin=new Padding(0,3,0,5),RowCount=3,ColumnCount=2};
  card.RowStyles.Add(new RowStyle(SizeType.Absolute,30));card.RowStyles.Add(new RowStyle(SizeType.Absolute,38));card.RowStyles.Add(new RowStyle(SizeType.Percent,100));
  card.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,100));card.ColumnStyles.Add(new ColumnStyle(SizeType.Absolute,104));
  var l=new Label(){Text="Папка OBS Studio",Name="obsLabel",Dock=DockStyle.Fill,ForeColor=Fg,TextAlign=ContentAlignment.MiddleLeft,Font=new Font("Segoe UI",10f,FontStyle.Bold),Margin=new Padding(0)};card.Controls.Add(l,0,0);card.SetColumnSpan(l,2);
  obsPath=new TextBox(){Name="obsPath",Dock=DockStyle.Fill,BackColor=Bg,ForeColor=Fg,BorderStyle=BorderStyle.FixedSingle,Margin=new Padding(0,4,8,4)};
  browse=ButtonFor("Обзор…","browseButton",Color.FromArgb(65,80,89));browse.Margin=new Padding(0,2,0,2);browse.Click+=delegate{using(var f=new FolderBrowserDialog()){f.Description="Выберите корневую папку OBS Studio";f.SelectedPath=obsPath.Text;if(f.ShowDialog(this)==DialogResult.OK)obsPath.Text=f.SelectedPath;}};
  card.Controls.Add(obsPath,0,1);card.Controls.Add(browse,1,1);
  portable=new CheckBox(){Name="portableCheck",Text="Переносная (Portable) версия OBS",ForeColor=Fg,Dock=DockStyle.Fill,Margin=new Padding(0),AutoSize=false};card.Controls.Add(portable,0,2);card.SetColumnSpan(portable,2);t.Controls.Add(card,0,2);
  var dest=new TableLayoutPanel(){Name="targetCard",Dock=DockStyle.Fill,RowCount=2,ColumnCount=1,Margin=new Padding(0,2,0,4)};
  dest.RowStyles.Add(new RowStyle(SizeType.Absolute,25));dest.RowStyles.Add(new RowStyle(SizeType.Percent,100));dest.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,100));
  dest.Controls.Add(new Label(){Name="targetLabel",Text="Куда будет установлен плагин",Dock=DockStyle.Fill,ForeColor=Sub,Margin=new Padding(0),AutoSize=false},0,0);
  target=new TextBox(){Name="targetPath",Dock=DockStyle.Fill,ReadOnly=true,Multiline=true,WordWrap=true,ScrollBars=ScrollBars.Vertical,BackColor=Card,ForeColor=Fg,BorderStyle=BorderStyle.FixedSingle,Margin=new Padding(0,3,0,0)};
  dest.Controls.Add(target,0,1);t.Controls.Add(dest,0,3);
  var buttons=new TableLayoutPanel(){Name="actions",Dock=DockStyle.Fill,ColumnCount=2,RowCount=1,Margin=new Padding(0,2,0,4)};
  buttons.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,60));buttons.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,40));buttons.RowStyles.Add(new RowStyle(SizeType.Percent,100));
  setup=ButtonFor("Установить / обновить","installButton",Color.FromArgb(35,119,107));setup.Margin=new Padding(0,0,6,0);
  remove=ButtonFor("Удалить плагин","uninstallButton",Color.FromArgb(107,67,65));remove.Margin=new Padding(6,0,0,0);
  buttons.Controls.Add(setup,0,0);buttons.Controls.Add(remove,1,0);t.Controls.Add(buttons,0,4);
  info=new Label(){Name="infoText",Text="Закройте выбранный OBS. FFmpeg не входит в пакет: используется уже установленная копия или путь, указанный в ClipDock.",Dock=DockStyle.Fill,ForeColor=Sub,Margin=new Padding(0),TextAlign=ContentAlignment.MiddleLeft};t.Controls.Add(info,0,5);
  status=new Label(){Name="statusLabel",Text="Готов к установке",Dock=DockStyle.Fill,ForeColor=Accent,Margin=new Padding(0),TextAlign=ContentAlignment.MiddleLeft,AutoEllipsis=false};t.Controls.Add(status,0,6);
  obsPath.Text=Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ProgramFiles),"obs-studio");
  obsPath.TextChanged+=delegate{ShowTarget();};portable.CheckedChanged+=delegate{ShowTarget();};
  setup.Click+=delegate{RunOperation(false);};remove.Click+=delegate{if(MessageBox.Show(this,"Удалить только проверенные файлы ClipDock? Настройки и клипы останутся.","ClipDock",MessageBoxButtons.YesNo,MessageBoxIcon.Question)==DialogResult.Yes)RunOperation(true);};
  ShowTarget();
  if(qa&&Math.Abs(qaScale-1)>0.001f){
   // Test actual controls at an explicit DPI-equivalent factor without changing the user's display settings.
   Scale(new SizeF(qaScale,qaScale));
  }
 }
 Button ButtonFor(string text,string name,Color color){
  return new Button(){Name=name,Text=text,Dock=DockStyle.Fill,BackColor=color,ForeColor=Fg,FlatStyle=FlatStyle.Flat,Font=new Font("Segoe UI",10f,FontStyle.Bold),UseVisualStyleBackColor=false,FlatAppearance={BorderSize=0}};
 }
 void ShowTarget(){try{target.Text=InstallerCore.Destination(obsPath.Text,portable.Checked);status.Text="Готов к установке";status.ForeColor=Accent;}catch(Exception ex){target.Text="";status.Text="Проверьте выбранный путь";info.Text=ex.Message;status.ForeColor=Color.Salmon;}}
 void RunOperation(bool delete){
  setup.Enabled=remove.Enabled=false;UseWaitCursor=true;
  try{string message=delete?InstallerCore.Uninstall(obsPath.Text,portable.Checked):InstallerCore.Install(obsPath.Text,portable.Checked);status.ForeColor=Accent;status.Text=delete?"Удаление завершено":"Установка завершена";info.Text=message;}
  catch(UnauthorizedAccessException){status.ForeColor=Color.Salmon;status.Text="Нет прав доступа";info.Text="Для обычной установки запустите установщик от имени администратора.";}
  catch(Exception e){status.ForeColor=Color.Salmon;status.Text="Операция не выполнена";info.Text=e.Message;}
  finally{UseWaitCursor=false;setup.Enabled=remove.Enabled=true;}
 }
 public void SetFixture(string path){obsPath.Text=path;portable.Checked=true;}
}
internal static class Program {
 [STAThread]static int Main(string[] args){
  Application.EnableVisualStyles();Application.SetCompatibleTextRenderingDefault(false);
#if QA
  if(args.Length>0&&args[0]=="--qa"){return InstallerQa.Run(args);}
#endif
  Application.Run(new SetupForm());return 0;
 }
}

