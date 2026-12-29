"""Prepare official OBS 33.0.3 + matching Qt SDK without touching OBS or its profiles."""
from pathlib import Path
import hashlib, urllib.request, zipfile, subprocess, re, sys
root=Path(__file__).resolve().parent; sdk=root/'sdk';sdk.mkdir(exist_ok=True)
items={
 'obs-studio-33.0.3.zip':('https://codeload.github.com/obsproject/obs-studio/zip/refs/tags/33.0.3','85a9d6d3dcdb6c972a445e8f0b3c03e1db9d914e9666c3a94bf0a15df4cadce7'),
 'windows-deps-qt6-2026-10-23-x64.zip':('https://github.com/obsproject/obs-deps/releases/download/2026-10-23/windows-deps-qt6-2026-10-23-x64.zip','78cd7a138464bb6edcdd3b85fcd63a5a7c69e369629963f3bc395bab74fb3f47'),
 'OBS-33.0.3-CMakePresets.json':('https://raw.githubusercontent.com/obsproject/obs-studio/33.0.3/CMakePresets.json','3336dbfa51d0ecff1d4e09405824039a15392ea3b620acf857f82914a7e1c814')}
for name,(url,h) in items.items():
 p=sdk/name
 if not p.exists():
  part=p.with_suffix(p.suffix+'.part');assert not part.exists(),part
  with urllib.request.urlopen(url,timeout=200) as src,part.open('xb') as dst:
   while chunk:=src.read(1024*1024):dst.write(chunk)
  assert hashlib.file_digest(part.open('rb'),'sha256').hexdigest()==h,(name,'download mismatch')
  part.rename(p)
 assert hashlib.file_digest(p.open('rb'),'sha256').hexdigest()==h,name

def extract(path,target,select):
 target.mkdir(exist_ok=True)
 with zipfile.ZipFile(path) as a:
  assert a.testzip() is None
  for n in a.namelist():
   dest=select(n)
   if not dest:continue
   p=target/dest;assert p.resolve().is_relative_to(target.resolve()),n;p.parent.mkdir(parents=True,exist_ok=True)
   data=a.read(n)
   if p.exists():assert p.read_bytes()==data,p
   else:p.write_bytes(data)

def obs(n):
 prefix='obs-studio-33.0.3/'
 if not n.startswith(prefix) or n.endswith('/'):return None
 p=n.removeprefix(prefix)
 return p if ((p.startswith('libobs/') or p.startswith('frontend/')) and p.endswith(('.h','.hpp','.c','.cpp','.in','.cmake','.txt','.json'))) or p in ['COPYING','CMakePresets.json'] else None
extract(sdk/'obs-studio-33.0.3.zip',sdk/'obs-official',obs)
want={'lib/Qt6Core.lib','lib/Qt6Gui.lib','lib/Qt6Widgets.lib','lib/Qt6Network.lib'}
extract(sdk/'windows-deps-qt6-2026-10-23-x64.zip',sdk/'qt6',lambda n:n if not n.endswith('/') and (n.startswith('include/') or n in want) else None)
config=sdk/'obsconfig.h';config.write_text('#pragma once\n#define OBS_DATA_PATH "data"\n#define OBS_PLUGIN_PATH "obs-plugins/64bit"\n#define OBS_PLUGIN_DESTINATION "obs-plugins/64bit"\n#define OBS_INSTALL_PREFIX ""\n#define OBS_RELEASE_CANDIDATE 0\n#define OBS_BETA 0\n','utf8')
# Import libraries based only on the installed OBS exports. Default path for matching 33.0.3.
obsbin=Path(sys.argv[1]) if len(sys.argv)>1 else Path(r'C:\Program Files\obs-studio\bin\64bit')
vsbin=Path(sys.argv[2]) if len(sys.argv)>2 else Path(r'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Tools\MSVC\14.44.35207\bin\Hostx64\x64')
for n in ('obs','obs-frontend-api'):
 lines=subprocess.check_output([str(vsbin/'dumpbin.exe'),'/exports',str(obsbin/(n+'.dll'))],text=True,errors='replace')
 exports=sorted(set(re.findall(r'^\s+\d+\s+[0-9A-Fa-f]+\s+[0-9A-Fa-f]+\s+([^\s=]+)',lines,re.M)));assert len(exports)>50,n
 definition=sdk/(n+'.def');definition.write_text('LIBRARY '+n+'.dll\nEXPORTS\n'+'\n'.join(exports)+'\n','ascii')
 subprocess.run([str(vsbin/'lib.exe'),'/nologo','/machine:x64','/def:'+str(definition),'/out:'+str(sdk/(n+'.lib'))],check=True)
print('Official OBS 33.0.3 / Qt SDK ready. Verify installed OBS version before build.')