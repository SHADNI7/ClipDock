param([Parameter(Mandatory=$true)][string]$Root,[Parameter(Mandatory=$true)][string]$Dll,[Parameter(Mandatory=$true)][string]$QaDll)
$ErrorActionPreference='Stop'
$Root=[IO.Path]::GetFullPath($Root)
$base=[IO.Path]::GetFullPath((Split-Path -Parent $PSScriptRoot)).TrimEnd('\')+'\'
if(!$Root.StartsWith($base,[StringComparison]::OrdinalIgnoreCase)){throw "Unsafe private root"}
if(Test-Path -LiteralPath $Root){throw "Private root already exists; choose a fresh fixture"}
$obs='C:\Program Files\obs-studio'
$ff=(Get-Command ffmpeg.exe -ErrorAction Stop).Source; $probe=Join-Path (Split-Path -Parent $ff) 'ffprobe.exe'
if(!(Test-Path -LiteralPath $probe)){throw "Existing ffprobe not found next to ffmpeg"}
$bin=Join-Path $Root 'bin\64bit'
$core=Join-Path $Root 'core'
$data=Join-Path $Root 'data'
$cfg=Join-Path $Root 'config\obs-studio'
$profile=Join-Path $cfg 'basic\profiles\ClipDockQA'
$scenes=Join-Path $cfg 'basic\scenes'
$pluginCfg=Join-Path $cfg 'plugin_config\clip-dock'
$clips=Join-Path $Root 'Clips';$changed=Join-Path $Root 'ClipsChanged';$replays=Join-Path $Root 'Replays'
foreach($d in @($bin,$core,$data,$profile,$scenes,$pluginCfg,$clips,$changed,$replays,(Join-Path $Root 'plugins\clip-dock'),(Join-Path $Root 'plugins\clipdock-qa'),(Join-Path $Root 'obs-plugins\64bit'))){New-Item -ItemType Directory -Force -Path $d|Out-Null}
# Copy only OBS program files and known bundled core modules. No user profile, browser module, third-party legacy plugin, mic/camera or account.
Get-ChildItem -LiteralPath (Join-Path $obs 'bin\64bit') -File | Where-Object Extension -In '.dll','.exe' | ForEach-Object {Copy-Item -LiteralPath $_.FullName -Destination $bin}
foreach($d in @('iconengines','imageformats','platforms','styles')){Copy-Item -LiteralPath (Join-Path $obs "bin\64bit\$d") -Destination $bin -Recurse}
foreach($d in @('libobs','obs-studio','obs-scripting')){Copy-Item -LiteralPath (Join-Path $obs "data\$d") -Destination $data -Recurse}
foreach($name in @('aja','aja-output-ui','coreaudio-encoder','decklink','decklink-captions','decklink-output-ui','frontend-tools','image-source','nv-filters','obs-browser','obs-ffmpeg','obs-filters','obs-nvenc','obs-outputs','obs-qsv11','obs-text','obs-transitions','obs-vst','obs-webrtc','obs-websocket','obs-x264','rtmp-services','text-freetype2','vlc-video','win-capture','win-dshow','win-wasapi')){
 $src=Join-Path $obs "core\$name"; if(!(Test-Path -LiteralPath $src -PathType Container)){throw "Required OBS core component absent: $name"}
 $dest=Join-Path $core $name;New-Item -ItemType Directory -Path $dest|Out-Null
 Get-ChildItem -LiteralPath $src -File | Where-Object Extension -NE '.pdb' | ForEach-Object {Copy-Item -LiteralPath $_.FullName -Destination $dest}
 Get-ChildItem -LiteralPath $src -Directory|ForEach-Object{Copy-Item -LiteralPath $_.FullName -Destination $dest -Recurse}
}
Copy-Item -LiteralPath $Dll -Destination (Join-Path $Root 'plugins\clip-dock\clip-dock.dll')
Copy-Item -LiteralPath $QaDll -Destination (Join-Path $Root 'plugins\clipdock-qa\clipdock-qa.dll')
New-Item -ItemType Directory -Path (Join-Path $Root 'plugins\clip-dock\data'),(Join-Path $Root 'plugins\clipdock-qa\data')|Out-Null
'' | Set-Content -LiteralPath (Join-Path $Root 'portable_mode.txt') -Encoding ascii
@"
[General]
FirstRun=true
Language=ru-RU
[Basic]
Profile=ClipDockQA
ProfileDir=ClipDockQA
SceneCollection=ClipDockQA
SceneCollectionFile=ClipDockQA
ConfigOnNewProfile=false
[BasicWindow]
PreviewEnabled=true
StudioMode=false
WarnBeforeStartingStream=false
WarnBeforeStoppingStream=false
WarnBeforeStoppingRecord=false
WarnBeforeStoppingReplayBuffer=false
ShowMissingFilesDialog=false
SysTrayEnabled=false
"@ | Set-Content -LiteralPath (Join-Path $cfg 'user.ini') -Encoding utf8
@"
[General]
LastVersion=553648131
EnableAutoUpdates=false
[BasicWindow]
Theme=Default
"@ | Set-Content -LiteralPath (Join-Path $cfg 'global.ini') -Encoding utf8
$rep=$replays.Replace('\','/')
@"
[General]
Name=ClipDockQA
[Output]
Mode=Simple
FilenameFormatting=%CCYY-%MM-%DD_%hh-%mm-%ss
[SimpleOutput]
VBitrate=1200
ABitrate=96
RecEncoder=x264
RecQuality=Small
RecFormat2=mkv
RecRB=true
RecRBTime=22
RecRBSize=256
RecRBPrefix=Replay
FilePath=$rep
UseAdvanced=false
[Video]
BaseCX=640
BaseCY=360
OutputCX=640
OutputCY=360
FPSCommon=20
FPSType=0
ColorFormat=NV12
ColorSpace=709
ColorRange=Partial
[Audio]
SampleRate=48000
ChannelSetup=Stereo
"@ | Set-Content -LiteralPath (Join-Path $profile 'basic.ini') -Encoding utf8
@{name='ClipDockQA';sources=@();scene_order=@()} | ConvertTo-Json -Depth 3 | Set-Content -LiteralPath (Join-Path $scenes 'ClipDockQA.json') -Encoding utf8
@{folder=$clips.Replace('\','/');localDuration=15;onlineDuration=60;theme='graphite';crop='center';anchor=50;extraPortrait=$false;completionSound=$true;ffmpeg=$ff.Replace('\','/');history=@();whisperExe='C:/ClipDock-QA/legacy-whisper.exe';whisperModel='C:/ClipDock-QA/legacy-model.bin'}|ConvertTo-Json -Depth 3 | Set-Content -LiteralPath (Join-Path $pluginCfg 'clipdock.json') -Encoding utf8
'legacy subtitle file must survive upgrade' | Set-Content -LiteralPath (Join-Path $clips 'older-existing.srt') -Encoding ascii
'fixture legacy client ID, not real' | Set-Content -LiteralPath (Join-Path $pluginCfg 'twitch-client-id.txt') -Encoding ascii
'fixture legacy token, not real' | Set-Content -LiteralPath (Join-Path $pluginCfg 'twitch-session.bin') -Encoding ascii
$ws=Join-Path $cfg 'plugin_config\obs-websocket'; New-Item -ItemType Directory -Force -Path $ws|Out-Null; '{"server_enabled":false,"server_port":44961,"auth_required":true}' | Set-Content -LiteralPath (Join-Path $ws 'config.json') -Encoding utf8
# Synthetic generated graphic only, not a protected recording or scene.
Add-Type -AssemblyName System.Drawing
$b=[Drawing.Bitmap]::new(640,360,[Drawing.Imaging.PixelFormat]::Format24bppRgb)
$g=[Drawing.Graphics]::FromImage($b);$g.Clear([Drawing.Color]::FromArgb(20,27,34))
$colors=@([Drawing.Color]::FromArgb(167,45,65),[Drawing.Color]::FromArgb(29,129,117),[Drawing.Color]::FromArgb(53,91,184))
for($i=0;$i -lt 3;$i++){$br=[Drawing.SolidBrush]::new($colors[$i]);$g.FillRectangle($br,$i*214,0,214,360);$br.Dispose()}
$white=[Drawing.SolidBrush]::new([Drawing.Color]::White);$dark=[Drawing.SolidBrush]::new([Drawing.Color]::FromArgb(230,11,18,24))
$g.FillRectangle($dark,214,115,212,130);$font=[Drawing.Font]::new('Segoe UI',20,[Drawing.FontStyle]::Bold,[Drawing.GraphicsUnit]::Pixel);$font2=[Drawing.Font]::new('Segoe UI',13,[Drawing.FontStyle]::Regular,[Drawing.GraphicsUnit]::Pixel)
$g.DrawString('CLIPDOCK QA',$font,$white,233,150);$g.DrawString('LOCAL SYNTHETIC',$font2,$white,255,190)
$b.Save((Join-Path $Root 'pattern.png'),[Drawing.Imaging.ImageFormat]::Png)
$g.Dispose();$b.Dispose();$white.Dispose();$dark.Dispose();$font.Dispose();$font2.Dispose()
# Verify exact DLL after transfer and not touching user OBS.
$hash=(Get-FileHash -LiteralPath $Dll -Algorithm SHA256).Hash
if($hash -ne (Get-FileHash -LiteralPath (Join-Path $Root 'plugins\clip-dock\clip-dock.dll') -Algorithm SHA256).Hash){throw "ClipDock copy hash mismatch"}
Get-Item -LiteralPath (Join-Path $bin 'obs64.exe'),(Join-Path $Root 'plugins\clip-dock\clip-dock.dll') | Select Name,Length
"PRIVATE FIXTURE READY $Root / ffmpeg=$ff"

