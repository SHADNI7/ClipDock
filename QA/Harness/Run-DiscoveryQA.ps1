param([Parameter(Mandatory=$true)][string]$Root,[Parameter(Mandatory=$true)][string]$ResultsRoot)
$ErrorActionPreference='Stop'
$Root=[IO.Path]::GetFullPath($Root);$ResultsRoot=[IO.Path]::GetFullPath($ResultsRoot);$prefix=[IO.Path]::GetFullPath((Split-Path -Parent $PSScriptRoot)).TrimEnd('\')+'\'
if(!$Root.StartsWith($prefix,[StringComparison]::OrdinalIgnoreCase) -or !$ResultsRoot.StartsWith($prefix,[StringComparison]::OrdinalIgnoreCase)){throw 'Unsafe discovery fixture'}
$cfg=Join-Path $Root 'config\obs-studio\plugin_config\clip-dock\clipdock.json'
function Park-PrivateCfg {if(Test-Path -LiteralPath $cfg){$resolved=(Resolve-Path -LiteralPath $cfg).Path;if(!$resolved.StartsWith($Root+'\',[StringComparison]::OrdinalIgnoreCase)){throw 'Unsafe profile path'};Move-Item -LiteralPath $resolved -Destination (Join-Path $Root ('previous-private-config-'+[Guid]::NewGuid().ToString('N')+'.json'))}}
$run=Join-Path $PSScriptRoot 'Run-PrivateQA.ps1'
Park-PrivateCfg
& $run -Root $Root -Results (Join-Path $ResultsRoot 'DiscoveryPresent') -Phase discovery-present
Park-PrivateCfg
# Process environment only; no registry/user/Machine environment changes. Local OBS dependencies stay available.
$empty=Join-Path $Root 'EmptyStandardRoots';New-Item -ItemType Directory -Force -Path $empty|Out-Null
$names=@('PATH','ProgramFiles','LOCALAPPDATA','ProgramData','SystemDrive');$saved=@{}
foreach($n in $names){$saved[$n]=[Environment]::GetEnvironmentVariable($n,'Process')}
try{
 [Environment]::SetEnvironmentVariable('PATH',((Join-Path $Root 'bin\64bit')+';'+(Join-Path $env:SystemRoot 'System32')),'Process')
 foreach($n in @('ProgramFiles','LOCALAPPDATA','ProgramData','SystemDrive')){[Environment]::SetEnvironmentVariable($n,$empty,'Process')}
 & $run -Root $Root -Results (Join-Path $ResultsRoot 'DiscoveryMissing') -Phase discovery-missing
}finally{foreach($n in $names){[Environment]::SetEnvironmentVariable($n,$saved[$n],'Process')}}