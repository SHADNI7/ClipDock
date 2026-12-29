from pathlib import Path
import sys,hashlib,zipfile,shutil,json,os,uuid
from PIL import Image,ImageDraw,ImageFont
r=Path(__file__).resolve().parent;project=r.parents[1];out=project/'outputs/1.0.6';assert not out.exists()
H=lambda p: hashlib.file_digest(Path(p).open('rb'),'sha256').hexdigest()
load=lambda p:json.loads(Path(p).read_text('utf-8-sig'))
assert len(sys.argv)>=6
dllsha,setupsha=[s.lower() for s in sys.argv[1:3]]
dll=r/'build/clip-dock.dll';setup=r/'QA/Installer/ClipDock-1.0.6-Setup.exe'
assert H(dll)==dllsha and H(setup)==setupsha
base=project/'outputs/1.0.5/ClipDock-1.0.5-Source.zip'
assert H(base)=='5fbe50092ed24d1e2997baa23da4eaf9ba98fa6c4fd0167bd297f0dce80e9397'
old=project/'outputs/1.0.5';oldReport=load(old/'QA-ClipDock-1.0.5.json')
q=r/'QA';results=q/'results';native=[];nativeDirs=[]
for name,phase,num in [(sys.argv[3],'full',274),(sys.argv[4],'persist',30)]:
 n=results/name;p=load(n/'native-result.json');assert p['fail']==0 and p['pass']>=num and p['phase']==phase
 fixture=Path(p['config']).parents[4];assert fixture.is_relative_to(q) and H(fixture/'plugins/clip-dock/clip-dock.dll')==dllsha
 assert all(k not in p['settings'] for k in ('whisperExe','whisperModel','clientId','accessToken','refreshToken','onlineDuration'))
 assert p['settings']['twitchDuration'] in (15,30,45,60) and p['settings']['completionSoundStyle'] in (0,1,2,3)
 assert p['settings']['anchor']==73 and p['settings']['historyExpanded']==False and p['settings']['chords']['0']==[112,49] and p['settings']['chords']['1']==[]
 p['moduleSha256']=dllsha;native.append(p);nativeDirs.append(n)
full=nativeDirs[0];media=load(full/'media-probe.json');rows=media['outputs']
assert len(rows)>=12 and all(x['videoCodec']=='h264' and x['audioCodec']=='aac' and H(Path(x['folder'])/x['name']).upper()==x['sha256'].upper() for x in rows)
assert len({x['name'] for x in rows})==len(rows) and sum(x['width']==1080 and x['height']==1920 for x in rows)>=4
assert any(x['width']==720 and x['height']==1280 for x in rows) and any(x['duration']==3 for x in rows)
assert len(native[0]['settings']['history'])==len(native[1]['settings']['history'])==len(rows)
installer=results/sys.argv[5];log=(installer/'installer-qa.txt').read_text('utf8',errors='replace');ni=len([l for l in log.splitlines() if l.startswith('PASS ')]);assert ni>=199 and 'FAIL' not in log
proof=q/'no-network-proof.txt';assert 'PASS retired auth/API/ASR strings absent' in proof.read_text('utf8') and dllsha in proof.read_text('utf8')
perf=oldReport['performanceFromUnchangedExactSource'];assert perf['sourceFiles']['clip_export_cpp'].lower()==H(r/'source/clip_export.cpp') and perf['sourceFiles']['clip_export_h'].lower()==H(r/'source/clip_export.h')
assert not any('whisper' in p.read_text('utf8',errors='ignore').lower() for p in (r/'source').glob('*.cpp'))
assert not any('subtitle' in p.name.lower() for p in (r/'source').iterdir())
T=out.parent/('.release-'+uuid.uuid4().hex[:8]);T.mkdir();Q=T/'QA';Q.mkdir()
def copy(a,b):
 a=Path(a);b.parent.mkdir(parents=True,exist_ok=True);assert a.is_file() and not b.exists(),(a,b);shutil.copyfile(a,b);assert H(a)==H(b)
def dump(p,data):p.write_text(json.dumps(data,ensure_ascii=False,indent=2)+'\n','utf8')
copy(setup,T/setup.name);copy(r/'source/README-RU.md',T/'README-RU.md');copy(r/'source/COPYING',T/'COPYING');copy(installer/'installer-qa.txt',Q/'installer-qa.txt');copy(proof,Q/'no-network-proof.txt');sound=q/'completion-sound-proof.txt';assert 'PASS total=38' in sound.read_text('utf-8-sig',errors='replace');copy(sound,Q/'completion-sound-proof.txt')
for p in installer.glob('*.png'):copy(p,Q/p.name)
for n,proof in zip(nativeDirs,native):
 dest=Q/('native-'+proof['phase']);dest.mkdir();dump(dest/'native-result.json',proof)
 for p in n.iterdir():
  if p.is_file() and p.name!='native-result.json' and p.suffix.lower() in ('.png','.txt','.log','.json'):copy(p,dest/p.name)
visual=[]
for name in sys.argv[6:]:
 n=results/name;p=load(n/'native-result.json');assert p['fail']==0 and p['pass']>0
 fixture=Path(p['config']).parents[4];assert fixture.is_relative_to(q) and H(fixture/'plugins/clip-dock/clip-dock.dll')==dllsha
 p['moduleSha256']=dllsha;visual.append(p)
 for f in n.iterdir():
  if f.is_file() and f.suffix.lower() in ('.png','.txt','.log','.json'):copy(f,Q/'native-extra'/name/f.name)
for p in (old/'QA/unchanged-exporter').rglob('*'):
 if p.is_file():copy(p,Q/'unchanged-exporter'/p.relative_to(old/'QA/unchanged-exporter'))
for name in ['ClipDock-Icon-QA.png','Icon-manifest.json']:
 p=q/'Installer'/name
 if not p.exists():p=old/'QA'/name
 copy(p,Q/name)
report={'version':'1.0.6','dllSha256':dllsha,'setupSha256':setupsha,'exactInstallerChecks':ni,'native':native,'nativeMedia':media,'additionalNativeQA':visual,'noNetworkAuthStaticProof':True,'completionWaveTests':38,'floatingDockAutoFitOnly':True,'fourTabs':['Клипы','VK','Twitch','Настройки'],'sharedVkAndMainDuration':True,'exporterTestsFromUnchangedExactSource':92,'performanceFromUnchangedExactSource':perf,'limits':['VK local-only; no VK API or upload.','Twitch and VK fully local-only; shared main/VK duration 15..175, Twitch preset separate 15/30/45/60. Optional official dashboard opens only at user request. No API/client/auth/token or publication.','Captions only in official Twitch editor if supported. No local ASR, no network audio upload; preexisting SRT not modified.','Local cover extraction retained via FFmpeg.','FFmpeg external installed 5.1+ with FFprobe, auto detection, no automatic install/download.','Stacked crop uses recorded pixels, not separate live camera sources. Audio tracks must actually exist; no source separation.','Safe guide approximate preview only; no platform overlay promise.','OBS Replay Buffer must be active and sufficient; shorter clips report actual available time.','Performance measured at the specified synthetic conditions in exact unchanged 1.0.2 exporter, not real live streaming/gameplay.','No main OBS profile or PC performance settings changed.']};dump(T/'QA-ClipDock-1.0.6.json',report)
paths={str(p.relative_to(r)).replace('\\','/'):p.read_bytes() for p in (r/'source').iterdir() if p.is_file() and (p.suffix in ('.cpp','.h','.md','.rc') or p.name=='COPYING')}
def put(name):paths[name]=(r/name).read_bytes()
for name in ('BUILD.md','prepare-sdk.py','build-native.cmd','build-export-test.cmd','package-1.0.6.py','QA-no-network.py'):put(name)
for name in ('chord-test.cpp','build-chord-test.cmd','live-preview-test.cpp','build-live-preview-test.cmd','clip-options-test.cpp','trim-dialog-test.cpp','trim-tools-test.cpp','build-trim-test.cmd','completion-sound-test.cpp','build-completion-sound-test.cmd'):put('QA/'+name)
for name in ('ClipDockSetup.cs','InstallerQa.cs','ClipDockSetup.manifest','Build-Setup.ps1','ClipDock.ico','ClipDock-64.png','make-icon.py'):put('QA/Installer/'+name)
for name in ('clipdock_qa.cpp','build-native-qa.cmd','DesktopRunner.cs','Prepare-PrivateOBS.ps1','Run-PrivateQA.ps1','Reset-PrivateProfile.ps1','Run-DiscoveryQA.ps1'):put('QA/Harness/'+name)
for name in ('nvenc_test.cpp','fake_ffmpeg.cpp','build-nvenc.cmd','verify_normalization_sync.py','build-compat.cmd'):put('QA/NVENC/'+name)
for name in ('QA/export-local/make-fixtures.ps1','QA/export-local/verify-sync.py'):put(name)
prefix='ClipDock-1.0.6-Source/';sr=[];source=T/'ClipDock-1.0.6-Source.zip'
with zipfile.ZipFile(source,'x',zipfile.ZIP_DEFLATED,compresslevel=5) as z:
 for name,data in sorted(paths.items()):
  sr.append(f'{hashlib.sha256(data).hexdigest()}\t{len(data)}\t{prefix+name}');z.writestr(prefix+name,data)
 z.writestr(prefix+'SHA256-MANIFEST.tsv','\n'.join(sr)+'\n')
with zipfile.ZipFile(source) as z:
 assert z.testzip() is None and len(z.infolist())==len(paths)+1
 for row in sr:
  h,size,name=row.split('\t');data=z.read(name);assert len(data)==int(size) and hashlib.sha256(data).hexdigest()==h
 assert not any(n.endswith(('.dll','.exe','.mkv','.mp4','.obj','.lib','.dpapi','.srt','.bin')) for n in z.namelist())
 assert not any(any(s in n.lower() for s in ('subtitle_tools','whisper','subtitle-tools','/source/twitch.','combined_twitch','/qa/twitch/')) for n in z.namelist())
(T/'Payload-SHA256.tsv').write_text('ClipDockOBS/1.0.6/33.0.3/windows-x64\n'+f'{dllsha}\t{dll.stat().st_size}\tclip-dock.dll\n'+f'{H(r/"source/README-RU.md")}\t{(r/"source/README-RU.md").stat().st_size}\tREADME-RU.md\n'+f'{H(r/"source/COPYING")}\t{(r/"source/COPYING").stat().st_size}\tCOPYING\n','utf8')
names=['FHD-graphite-local.png','FHD-blue-local.png','FHD-light-local.png','FHD-copper-local.png','FHD-amethyst-local.png','FHD-neon-local.png']
labels=['Graphite','Blue','Light','Copper','Amethyst','Neon']
ims=[Image.open(full/n).convert('RGB') for n in names];w=max(im.width for im in ims);h=max(im.height for im in ims);canvas=Image.new('RGB',(3*w+56,2*(h+42)+62),(17,24,29));d=ImageDraw.Draw(canvas);font=ImageFont.truetype(r'C:\Windows\Fonts\segoeui.ttf',19)
d.text((14,8),'ClipDock 1.0.6 | Six OBS themes',fill=(222,239,239),font=font)
for i,(im,label) in enumerate(zip(ims,labels)):
 x=14+(i%3)*(w+14);y=42+(i//3)*(h+42);d.text((x,y),label,fill=(212,228,232),font=font);canvas.paste(im,(x,y+28))
canvas.save(T/'ClipDock-1.0.6-QA.png')
# Four actual FHD pages, no mockup: one immediately readable screenshot summary.
pages=['FHD-graphite-local.png','FHD-graphite-vk.png','FHD-graphite-online.png','FHD-settings.png']
ims=[Image.open(full/n).convert('RGB') for n in pages];w=max(im.width for im in ims);h=max(im.height for im in ims);c=Image.new('RGB',(4*w+70,h+70),(17,24,29));d=ImageDraw.Draw(c);d.text((14,8),'ClipDock 1.0.6 | Four native OBS tabs',fill=(222,239,239),font=font)
for i,im in enumerate(ims):c.paste(im,(14+i*(w+14),45))
c.save(T/'ClipDock-1.0.6-Four-tabs.png')
# Exact floating-native screenshots, same width and no rescaling.
ims=[Image.open(full/n).convert('RGB') for n in ('floating-history-expanded.png','floating-history-collapsed.png','floating-history-expanded-again.png')]
w=max(im.width for im in ims);h=max(im.height for im in ims);c=Image.new('RGB',(3*w+56,h+70),(17,24,29));d=ImageDraw.Draw(c);d.text((14,8),'ClipDock 1.0.6 | Real floating dock collapse and restore',fill=(222,239,239),font=font)
for i,(im,lab) in enumerate(zip(ims,('Before','Collapsed','Restored'))):
 x=14+i*(w+14);d.text((x,33),lab,fill=(212,228,232),font=font);c.paste(im,(x,60))
c.save(T/'ClipDock-1.0.6-Collapse.png')


instZip=T/'ClipDock-1.0.6-Installer-Windows-x64.zip'
with zipfile.ZipFile(instZip,'x',zipfile.ZIP_DEFLATED,compresslevel=5) as z:
 for n in (setup.name,'README-RU.md','COPYING','Payload-SHA256.tsv'):z.write(T/n,n)
with zipfile.ZipFile(instZip) as z:assert z.testzip() is None and hashlib.sha256(z.read(setup.name)).hexdigest()==setupsha
sourceHash=H(source);installerZipHash=H(instZip);(T/'SHA256.txt').write_text(''.join(f'{H(p)}  {p.name}\n' for p in sorted(T.iterdir()) if p.is_file() and p.name!='SHA256.txt'),'utf8');os.rename(T,out)
assert H(out/setup.name)==setupsha and H(out/source.name)==sourceHash and H(out/instZip.name)==installerZipHash
print('PACKAGE PASS',out,'source entries',len(paths)+1,'setup',setupsha,'source',H(out/source.name),'installer zip',H(out/instZip.name),'QA PNG',len(list((out/'QA').rglob('*.png'))))
