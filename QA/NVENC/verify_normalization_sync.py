"""Independent actual FFprobe / decoded PCM/visual marker checks for exporter outputs. Synthetic authorized media only."""
from pathlib import Path
import subprocess,sys,json,array,math
R=Path(__file__).parent;ff,fp,source=sys.argv[1:4];sync=R/'sync';jobs=json.loads((sync/'sync-result.json').read_text('utf8'))['results'];run=lambda args:subprocess.check_output(args,stderr=subprocess.DEVNULL)
def probe(file):return json.loads(run([fp,'-v','error','-show_entries','format=duration:stream=codec_type,start_time,duration,codec_name,width,height,avg_frame_rate','-of','json',str(file)]))
def marker_video(file):
 frames=json.loads(run([fp,'-v','error','-select_streams','v:0','-show_frames','-show_entries','frame=best_effort_timestamp_time','-of','json',str(file)]))['frames'];raw=run([ff,'-v','error','-threads','1','-i',str(file),'-map','0:v:0','-vf','crop=20:20:10:10','-fps_mode','passthrough','-pix_fmt','rgb24','-f','rawvideo','-']);size=1200
 for i in range(len(raw)//size):
  f=raw[i*size:(i+1)*size];r=sum(f[::3])/400;g=sum(f[1::3])/400;b=sum(f[2::3])/400
  if r>130 and r-g>70 and r-b>70:return float(frames[i]['best_effort_timestamp_time'])
 raise AssertionError('No video marker')
def audio(file,track):
 p=probe(file);streams=[s for s in p['streams'] if s['codec_type']=='audio'];offset=float(streams[track].get('start_time','0'));raw=run([ff,'-v','error','-threads','1','-i',str(file),'-map',f'0:a:{track}','-vn','-ar','48000','-ac','1','-f','s16le','-']);samples=array.array('h');samples.frombytes(raw);peak=max(abs(x) for x in samples)/32768.;window=480;onset=None
 for i in range(0,len(samples)-window,window):
  if math.sqrt(sum(x*x for x in samples[i:i+window])/window)/32768>.025:onset=offset+i/48000;break
 assert onset is not None,track
 return {'onset_s':onset,'peak':peak,'peak_dbfs':20*math.log10(max(peak,1e-10))}
s_v=marker_video(source);s_a=[audio(source,i) for i in range(2)];report={'source_video_marker_s':s_v,'source_tracks':s_a,'trim_start_sec':8,'outputs':[]}
for job in jobs:
 file=Path(job['output']);v=marker_video(file);a=[audio(file,i) for i in range(job['audio'])];d=[abs(v,x['onset_s']) if False else abs(v-x['onset_s']) for x in a];assert abs(v-(s_v-8))<.055,('video marker',v,s_v-8)
 assert max(d)<.055,('AV sync',d);assert max(x['peak'] for x in a)<.98,('no clipping',a)
 report['outputs'].append({'label':job['label'],'video_marker_s':v,'audio':a,'AV_delta_s':d,'video_trim_error_sec':abs(v-(s_v-8)),'probe':probe(file),'passed':True})
report['passed']=True;(R/'Normalization-Sync-Proof.json').write_text(json.dumps(report,indent=2));print(json.dumps(report,indent=2))
