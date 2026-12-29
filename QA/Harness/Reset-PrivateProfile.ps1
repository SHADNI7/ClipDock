param([Parameter(Mandatory=$true)][string]$Root,[Parameter(Mandatory=$true)][string]$Dll,[Parameter(Mandatory=$true)][string]$QaDll)
$ErrorActionPreference='Stop'
$Root=[IO.Path]::GetFullPath($Root);$base=[IO.Path]::GetFullPath((Split-Path -Parent $PSScriptRoot)).TrimEnd('\')+'\'
if(!$Root.StartsWith($base,[StringComparison]::OrdinalIgnoreCase)){throw "Unsafe fixture path"}
$exe=Join-Path $Root 'bin\64bit\obs64.exe';if(!(Test-Path -LiteralPath $exe)){throw "Expected private OBS missing"}
foreach($p in Get-Process -Name obs64 -ErrorAction SilentlyContinue){if($p.MainModule.FileName -eq $exe){throw 'Private OBS still running'}}
$archive=Join-Path $Root ('Archived-QA-'+[Guid]::NewGuid().ToString('N').Substring(0,8))
New-Item -ItemType Directory -Path $archive | Out-Null
foreach($name in @('config','Clips','ClipsChanged','Replays')){
 $old=Join-Path $Root $name
 if(Test-Path -LiteralPath $old){$resolved=(Resolve-Path -LiteralPath $old).Path;if(!$resolved.StartsWith($Root+'\',[StringComparison]::OrdinalIgnoreCase)){throw "Unsafe move source"};Move-Item -LiteralPath $resolved -Destination (Join-Path $archive $name)}
}
$cfg=Join-Path $Root 'config\obs-studio';$profile=Join-Path $cfg 'basic\profiles\ClipDockQA';$scenes=Join-Path $cfg 'basic\scenes';$pluginCfg=Join-Path $cfg 'plugin_config\clip-dock'
$clips=Join-Path $Root 'Clips';$changed=Join-Path $Root 'ClipsChanged';$replays=Join-Path $Root 'Replays'
foreach($d in @($profile,$scenes,$pluginCfg,$clips,$changed,$replays)){New-Item -ItemType Directory -Force -Path $d|Out-Null}
$ff=(Get-Command ffmpeg.exe -ErrorAction Stop).Source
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
$ws=Join-Path $cfg 'plugin_config\obs-websocket';New-Item -ItemType Directory -Force -Path $ws|Out-Null;'{"server_enabled":false,"server_port":44961,"auth_required":true}' | Set-Content -LiteralPath (Join-Path $ws 'config.json') -Encoding utf8
# Only existing public stock service-list cache from preliminary private profile; no account or credential data.
$oldService=Join-Path $archive 'config\obs-studio\plugin_config\rtmp-services'
if(Test-Path -LiteralPath $oldService){$newService=Join-Path $cfg 'plugin_config\rtmp-services';New-Item -ItemType Directory -Force -Path $newService|Out-Null;foreach($f in @('meta.json','package.json','services.json')){if(Test-Path -LiteralPath (Join-Path $oldService $f)){Copy-Item -LiteralPath (Join-Path $oldService $f) -Destination (Join-Path $newService $f)}}}
Copy-Item -LiteralPath $Dll -Destination (Join-Path $Root 'plugins\clip-dock\clip-dock.dll') -Force
Copy-Item -LiteralPath $QaDll -Destination (Join-Path $Root 'plugins\clipdock-qa\clipdock-qa.dll') -Force
(Get-FileHash -LiteralPath (Join-Path $Root 'plugins\clip-dock\clip-dock.dll') -Algorithm SHA256).Hash
"Fresh private profile ready; prior test data archived only inside fixture: $archive"

