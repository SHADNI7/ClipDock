param([Parameter(Mandatory=$true)][string]$Root,[Parameter(Mandatory=$true)][string]$Results,[ValidateSet('full','persist','ui','screens','discovery-present','discovery-missing')][string]$Phase='full')
$ErrorActionPreference='Stop'
$Root=[IO.Path]::GetFullPath($Root);$Results=[IO.Path]::GetFullPath($Results);$base=[IO.Path]::GetFullPath((Split-Path -Parent $PSScriptRoot)).TrimEnd('\')+'\'
if(!$Root.StartsWith($base,[StringComparison]::OrdinalIgnoreCase) -or !$Results.StartsWith($base,[StringComparison]::OrdinalIgnoreCase)){throw "Unsafe QA path"}
New-Item -ItemType Directory -Force -Path $Results|Out-Null
$env:CLIPDOCK_QA_ROOT=$Root.Replace('\','/');$env:CLIPDOCK_QA_RESULT=$Results.Replace('\','/');$env:CLIPDOCK_QA_PHASE=$Phase
# Ensure user environment can't load third-party plugin paths into private OBS.
$env:OBS_PLUGINS_PATH='';$env:OBS_LEGACY_PLUGINS_PATH='';$env:OBS_LEGACY_PLUGINS_DATA_PATH=''
$bin=Join-Path $Root 'bin\64bit';$exe=Join-Path $bin 'obs64.exe'
$runner=Join-Path $PSScriptRoot 'DesktopRunner.exe'
& $runner $exe $bin 420 --portable --multi --disable-updater --disable-missing-files-check --unfiltered_log --profile ClipDockQA --collection ClipDockQA
$code=$LASTEXITCODE
if(Test-Path -LiteralPath (Join-Path $Results 'native-result.json')){Get-Content -LiteralPath (Join-Path $Results 'native-result.json') -Raw}
if($code -ne 0){throw "Private OBS process exit $code"}
if(!(Test-Path -LiteralPath (Join-Path $Results 'native-result.json'))){throw "Native QA module did not produce results"}
$r=Get-Content -LiteralPath (Join-Path $Results 'native-result.json') -Raw|ConvertFrom-Json
if($r.fail -gt 0){throw "Native QA failed $($r.fail) checks"}

