param([Parameter(Mandatory=$true)][string]$Dll,[Parameter(Mandatory=$true)][string]$Readme,[Parameter(Mandatory=$true)][string]$Copying,[Parameter(Mandatory=$true)][string]$Output,[switch]$QA)
$ErrorActionPreference='Stop'
$source=$PSScriptRoot
$Icon=Join-Path $source "ClipDock.ico"
$Logo=Join-Path $source "ClipDock-64.png"
foreach($f in $Dll,$Readme,$Copying,$Icon,$Logo){if(!(Test-Path -LiteralPath $f -PathType Leaf)){throw "Missing payload: $f"}}
if(!(Test-Path -LiteralPath (Split-Path -Parent $Output) -PathType Container)){throw "Output parent missing"}
$dir=Split-Path -Parent $Output
$h1=(Get-FileHash -LiteralPath $Dll -Algorithm SHA256).Hash.ToLowerInvariant()
$h2=(Get-FileHash -LiteralPath $Readme -Algorithm SHA256).Hash.ToLowerInvariant()
$h3=(Get-FileHash -LiteralPath $Copying -Algorithm SHA256).Hash.ToLowerInvariant()
$hashes=Join-Path $dir ('PayloadHashes-'+[IO.Path]::GetFileNameWithoutExtension($Output)+'.cs')
@"
using System.Reflection;
[assembly:AssemblyTitle("ClipDock Setup")]
[assembly:AssemblyDescription("ClipDock OBS Studio x64 installer")]
[assembly:AssemblyCompany("ClipDock")]
[assembly:AssemblyProduct("ClipDock")]
[assembly:AssemblyVersion("1.0.6.0")]
[assembly:AssemblyFileVersion("1.0.6.0")]
internal static class PayloadHashes {
 public const string Dll="$h1";
 public const string Readme="$h2";
 public const string License="$h3";
}
"@ | Set-Content -LiteralPath $hashes -Encoding utf8
$csc='C:\Windows\Microsoft.NET\Framework64\v4.0.30319\csc.exe'
$args=@('/nologo','/target:winexe','/platform:x64','/optimize+','/warn:4','/reference:System.dll','/reference:System.Core.dll','/reference:System.Drawing.dll','/reference:System.Windows.Forms.dll',('/win32manifest:'+ (Join-Path $source 'ClipDockSetup.manifest')),('/out:'+$Output),('/win32icon:'+$Icon),('/resource:' + $Icon + ',ClipDock.brand.ico'),('/resource:' + $Logo + ',ClipDock.brand.png'),('/resource:'+$Dll+',ClipDock.payload.dll'),('/resource:'+$Readme+',ClipDock.payload.readme'),('/resource:'+$Copying+',ClipDock.payload.license'),(Join-Path $source 'ClipDockSetup.cs'),$hashes)
if($QA){$args+=@('/define:QA',(Join-Path $source 'InstallerQa.cs'))}
& $csc @args
if($LASTEXITCODE -ne 0){throw "Installer compile failed: $LASTEXITCODE"}
Get-FileHash -LiteralPath $Output -Algorithm SHA256 | Format-List

