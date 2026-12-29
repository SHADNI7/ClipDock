// Launch only a supplied QA executable on an isolated, never-switched Windows desktop.
using System;
using System.IO;
using System.Text;
using System.Runtime.InteropServices;
using System.ComponentModel;

internal static class DesktopRunner {
 [StructLayout(LayoutKind.Sequential,CharSet=CharSet.Unicode)]
 struct STARTUPINFO {public uint cb;public string lpReserved,lpDesktop,lpTitle;public uint dwX,dwY,dwXSize,dwYSize,dwXCountChars,dwYCountChars,dwFillAttribute,dwFlags;public ushort wShowWindow,cbReserved2;public IntPtr lpReserved2,hStdInput,hStdOutput,hStdError;}
 [StructLayout(LayoutKind.Sequential)]struct PROCESS_INFORMATION{public IntPtr hProcess,hThread;public uint dwProcessId,dwThreadId;}
 [StructLayout(LayoutKind.Sequential)]struct BASIC{public long PerProcessUserTimeLimit,PerJobUserTimeLimit;public uint LimitFlags;public UIntPtr MinimumWorkingSetSize,MaximumWorkingSetSize;public uint ActiveProcessLimit;public UIntPtr Affinity;public uint PriorityClass,SchedulingClass;}
 [StructLayout(LayoutKind.Sequential)]struct IOCOUNTERS{public ulong ReadOperationCount,WriteOperationCount,OtherOperationCount,ReadTransferCount,WriteTransferCount,OtherTransferCount;}
 [StructLayout(LayoutKind.Sequential)]struct EXTENDED{public BASIC BasicLimitInformation;public IOCOUNTERS IoInfo;public UIntPtr ProcessMemoryLimit,JobMemoryLimit,PeakProcessMemoryUsed,PeakJobMemoryUsed;}
 [DllImport("user32.dll",CharSet=CharSet.Unicode,SetLastError=true)]static extern IntPtr CreateDesktop(string name,string device,IntPtr devMode,uint flags,uint access,IntPtr attrib);
 [DllImport("user32.dll",SetLastError=true)]static extern bool CloseDesktop(IntPtr h);
 [DllImport("kernel32.dll",CharSet=CharSet.Unicode,SetLastError=true)]static extern bool CreateProcess(string app,StringBuilder cmd,IntPtr pa,IntPtr ta,bool inherit,uint flags,IntPtr env,string cwd,ref STARTUPINFO s,out PROCESS_INFORMATION p);
 [DllImport("kernel32.dll",CharSet=CharSet.Unicode,SetLastError=true)]static extern IntPtr CreateJobObject(IntPtr a,string name);
 [DllImport("kernel32.dll",SetLastError=true)]static extern bool SetInformationJobObject(IntPtr h,int info,ref EXTENDED x,int len);
 [DllImport("kernel32.dll",SetLastError=true)]static extern bool AssignProcessToJobObject(IntPtr h,IntPtr p);
 [DllImport("kernel32.dll",SetLastError=true)]static extern bool TerminateJobObject(IntPtr h,uint code);
 [DllImport("kernel32.dll",SetLastError=true)]static extern bool TerminateProcess(IntPtr h,uint code);
 [DllImport("kernel32.dll",SetLastError=true)]static extern uint ResumeThread(IntPtr h);
 [DllImport("kernel32.dll",SetLastError=true)]static extern uint WaitForSingleObject(IntPtr h,uint ms);
 [DllImport("kernel32.dll",SetLastError=true)]static extern bool GetExitCodeProcess(IntPtr h,out uint code);
 [DllImport("kernel32.dll",SetLastError=true)]static extern bool CloseHandle(IntPtr h);
 static string Quote(string s){
  StringBuilder b=new StringBuilder();b.Append('"');int slash=0;
  foreach(char c in s){if(c=='\\'){slash++;continue;}if(c=='"'){b.Append('\\',slash*2+1);b.Append('"');slash=0;continue;}b.Append('\\',slash);slash=0;b.Append(c);}
  b.Append('\\',slash*2);b.Append('"');return b.ToString();
 }
 static int Main(string[] args){
  if(args.Length<3)return 80;
  string exe=Path.GetFullPath(args[0]),cwd=Path.GetFullPath(args[1]);uint sec; string qaRoot=Path.GetFullPath(Path.Combine(AppDomain.CurrentDomain.BaseDirectory,"..")).TrimEnd(Path.DirectorySeparatorChar)+Path.DirectorySeparatorChar;
  if(!UInt32.TryParse(args[2],out sec)||sec<1||sec>900||!File.Exists(exe)||!Directory.Exists(cwd)||!exe.StartsWith(qaRoot,StringComparison.OrdinalIgnoreCase)||!cwd.StartsWith(qaRoot,StringComparison.OrdinalIgnoreCase))return 81;
  string name="ClipDock_QA_"+Guid.NewGuid().ToString("N");IntPtr desktop=IntPtr.Zero,job=IntPtr.Zero;PROCESS_INFORMATION pi=new PROCESS_INFORMATION();
  try{
   desktop=CreateDesktop(name,null,IntPtr.Zero,0,0x000F01FF,IntPtr.Zero);if(desktop==IntPtr.Zero)throw new Win32Exception(Marshal.GetLastWin32Error(),"Private desktop creation failed");
   job=CreateJobObject(IntPtr.Zero,null);if(job==IntPtr.Zero)throw new Win32Exception(Marshal.GetLastWin32Error(),"Private job creation failed");
   EXTENDED l=new EXTENDED();l.BasicLimitInformation.LimitFlags=0x2000;
   if(!SetInformationJobObject(job,9,ref l,Marshal.SizeOf(typeof(EXTENDED))))throw new Win32Exception(Marshal.GetLastWin32Error(),"Set job limit failed");
   STARTUPINFO s=new STARTUPINFO();s.cb=(uint)Marshal.SizeOf(typeof(STARTUPINFO));s.lpDesktop=@"WinSta0\"+name;
   StringBuilder cmd=new StringBuilder(Quote(exe));for(int i=3;i<args.Length;i++){cmd.Append(" ");cmd.Append(Quote(args[i]));}
   if(!CreateProcess(exe,cmd,IntPtr.Zero,IntPtr.Zero,false,0x4,IntPtr.Zero,cwd,ref s,out pi))throw new Win32Exception(Marshal.GetLastWin32Error(),"Private process launch failed");
   if(!AssignProcessToJobObject(job,pi.hProcess)){TerminateProcess(pi.hProcess,82);throw new Win32Exception(Marshal.GetLastWin32Error(),"Cannot protect private process tree");}
   Console.WriteLine("CLIPDOCK QA PID "+pi.dwProcessId+" DESKTOP "+name);
   if(ResumeThread(pi.hThread)==0xffffffff)throw new Win32Exception(Marshal.GetLastWin32Error(),"Resume private process failed");
   uint wait=WaitForSingleObject(pi.hProcess,sec*1000);
   if(wait==0x102){TerminateJobObject(job,83);WaitForSingleObject(pi.hProcess,5000);Console.WriteLine("PRIVATE QA TIMEOUT, terminated owned job only");return 83;}
   if(wait!=0)throw new Win32Exception(Marshal.GetLastWin32Error(),"Wait failed");
   uint code;if(!GetExitCodeProcess(pi.hProcess,out code))throw new Win32Exception(Marshal.GetLastWin32Error(),"Get exit failed");
   Console.WriteLine("PRIVATE QA EXIT "+code);return unchecked((int)code);
  }catch(Exception e){Console.Error.WriteLine(e);if(pi.hProcess!=IntPtr.Zero)TerminateProcess(pi.hProcess,84);return 84;}
  finally{if(pi.hThread!=IntPtr.Zero)CloseHandle(pi.hThread);if(pi.hProcess!=IntPtr.Zero)CloseHandle(pi.hProcess);if(job!=IntPtr.Zero)CloseHandle(job);if(desktop!=IntPtr.Zero)CloseDesktop(desktop);}
 }
}

