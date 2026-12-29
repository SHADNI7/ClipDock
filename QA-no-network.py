from pathlib import Path
import hashlib,subprocess
r=Path(__file__).parent;dll=r/'build/clip-dock.dll'
b=dll.read_bytes().lower()
bad=['whisper-cli','clipdocksubtitles','whisperexe','whispermodel','startsubtitles','result.srt','ggml-small','id.twitch.tv','api.twitch.tv','oauth2','client_secret','clientid','twitch-session.bin','cryptprotectdata','winhttp','qnetworkaccessmanager','qnetworkrequest']
assert all(x.encode() not in b and x.encode('utf-16le') not in b for x in bad)
assert 'https://dashboard.twitch.tv/'.encode('utf-16le') in b
dump=Path(r'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Tools\MSVC\14.44.35207\bin\Hostx64\x64\dumpbin.exe')
result=subprocess.check_output([str(dump),'/DEPENDENTS',str(dll)]).decode('utf8',errors='replace')
for dependency in ('Qt6Network.dll','winhttp.dll','crypt32.dll','ws2_32.dll'):
 assert dependency.lower() not in result.lower()
assert 'obs.dll' in result and 'Qt6Widgets.dll' in result
assert not any(p.name in ('twitch.cpp','twitch.h','combined_twitch.h') for p in (r/'source').iterdir())
proof='PASS retired auth/API/ASR strings absent from frozen DLL\nPASS direct QtNetwork/WinHTTP/Crypt32/Winsock dependencies absent\nPASS official user-initiated dashboard URL present\nDLL SHA256 '+hashlib.file_digest(dll.open('rb'),'sha256').hexdigest()+'\n'+result
(r/'QA/no-network-proof.txt').write_text(proof,'utf8')
print(proof)
