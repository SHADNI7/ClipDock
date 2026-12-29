"""Verify tail trim plus two audio tracks against synthetic marker; no external media."""
from pathlib import Path
import subprocess,os,json,array,math,sys
q=Path(__file__).resolve().parent;ff=sys.argv[1];fp=sys.argv[2];run=lambda cmd:subprocess.check_output(cmd,stderr=subprocess.DEVNULL)
def probe(file):return json.loads(run([fp,'-v','error','-show_entries','format=duration:stream=codec_type,start_time,duration','-of','json',str(file)]))
def marker_video(file):
 frames=json.loads(run([fp,'-v','error','-select_streams','v:0','-show_frames','-show_entries','frame=best_effort_timestamp_time','-of','json',str(file)]))['frames'];raw=run([ff,'-v','error','-threads','1','-i',str(file),'-map','0:v:0','-vf','crop=20:20:10:10','-fps_mode','passthrough','-pix_fmt','rgb24','-f','rawvideo','-']);frame_size=20*20*3
 for i in range(len(raw)//frame_size):
  f=raw[i*frame_size:(i+1)*frame_size];r=sum(f[::3])/400;g=sum(f[1::3])/400;b=sum(f[2::3])/400
  if r>130 and r-g>70 and r-b>70:return float(frames[i]['best_effort_timestamp_time'])
 raise AssertionError('No video marker')
def marker_audio(file,track):
 p=probe(file);streams=[s for s in p['streams'] if s['codec_type']=='audio'];offset=float(streams[track].get('start_time','0'));raw=run([ff,'-v','error','-threads','1','-i',str(file),'-map',f'0:a:{track}','-vn','-ar','8000','-ac','1','-f','s16le','-']);samples=array.array('h');samples.frombytes(raw);window=80
 for i in range(0,len(samples)-window,window):
  if math.sqrt(sum(x*x for x in samples[i:i+window])/window)/32768>.025:return offset+i/8000
 raise AssertionError('No audio marker')
for base,source,fps,tolerance in [(q,q/'synthetic-replay-long.mkv',2,.55),(q/'sync30',q/'sync30/source.mkv',30,.05)]:
 result=json.loads((base/'Outputs-final/proof.json').read_text('utf8'))['results'][0];assert result['seconds']==15 and result['audio']==2
 clip=base/'Outputs-final'/result['file'];s_v=marker_video(source);s_a=[marker_audio(source,i) for i in range(2)];c_v=marker_video(clip);c_a=[marker_audio(clip,i) for i in range(2)];duration=float(probe(source)['format']['duration']);expected=s_v-(duration-15);sync={'source_video_marker_s':s_v,'source_audio_markers_s':s_a,'clip_video_marker_s':c_v,'clip_audio_markers_s':c_a,'expected_video_tail_marker_s':expected,'video_trim_error_s':abs(c_v-expected),'clip_av_sync_delta_s':[abs(c_v-a) for a in c_a],'video_frame_interval_s':1/fps,'tolerance_s':tolerance,'note':'Synthetic marker and two original test signals; accurate tail seek; timestamps passthrough; no protected music.'};assert abs(c_v-expected)<tolerance and max(sync['clip_av_sync_delta_s'])<tolerance and abs(c_a[0]-c_a[1])<.03;sync['passed']=True;(base/'AV-sync-final-proof.json').write_text(json.dumps(sync,indent=2));print(json.dumps(sync,indent=2))