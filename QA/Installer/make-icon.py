"""Original ClipDock crop/play brand. Independent optical renders for Windows ICO slots."""
from pathlib import Path
from PIL import Image,ImageDraw,ImageFilter,ImageFont
import io,struct,json,hashlib
r=Path(__file__).resolve().parent
sizes=[16,24,32,48,64,128,256]
frames=[]
for n in sizes:
 k=8;im=Image.new('RGBA',(n*k,n*k),(0,0,0,0));d=ImageDraw.Draw(im);s=n*k/256
 def P(x):return round(x*s)
 def box(v):return tuple(P(x) for x in v)
 # Dark graphite tile and restrained pale border; transparent outside.
 d.rounded_rectangle(box((7,7,249,249)),radius=P(48),fill=(14,28,34,255),outline=(67,100,103,255),width=max(1,P(5 if n>=32 else 7)))
 # Landscape footage frame, turquoise outline and quiet interior.
 w=13 if n<=32 else 11
 d.rounded_rectangle(box((34,69,199,179)),radius=P(16),fill=(26,63,67,255),outline=(86,211,183,255),width=max(1,P(w)))
 # A vertical crop card overlaps; filled high-contrast viewport.
 d.rounded_rectangle(box((115,42,220,214)),radius=P(17),fill=(83,211,180,255),outline=(184,248,216,255),width=max(1,P(5)))
 # Dark play triangle reads at 16px; no intricate scissors at tiny sizes.
 d.polygon([(P(150),P(100)),(P(150),P(156)),(P(190),P(128))],fill=(13,43,43,255))
 # Crop corner at landscape upper-left is visually distinct from rounded card.
 t=max(1,P(10 if n<=32 else 8))
 d.line((P(25),P(44),P(60),P(44)),fill=(222,246,235,255),width=t)
 d.line((P(25),P(44),P(25),P(80)),fill=(222,246,235,255),width=t)
 im=im.resize((n,n),Image.Resampling.LANCZOS)
 b=io.BytesIO();im.save(b,format='PNG');frames.append((n,im,b.getvalue()))
# Exact multi-size PNG-backed Windows ICO with explicit directory.
head=struct.pack('<HHH',0,1,len(frames));offset=6+16*len(frames);entries=[];payload=[]
for n,im,png in frames:
 entries.append(struct.pack('<BBBBHHII',0 if n==256 else n,0 if n==256 else n,0,0,1,32,len(png),offset));payload.append(png);offset+=len(png)
next(im for n,im,_ in frames if n==64).save(r/'ClipDock-64.png')
ico=r/'ClipDock.ico';ico.write_bytes(head+b''.join(entries)+b''.join(payload))
with Image.open(ico) as obj: assert set(obj.ico.sizes())=={(n,n) for n in sizes}
sheet=Image.new('RGB',(960,350),(26,35,43));d=ImageDraw.Draw(sheet);font=ImageFont.truetype(r'C:\Windows\Fonts\segoeui.ttf',18)
d.text((16,12),'ClipDock · Windows icon / 7 native sizes',fill=(222,239,235),font=font)
x=20
for n,im,_ in frames:
 scale=2 if n<=64 else 1;shown=im.resize((n*scale,n*scale),Image.Resampling.NEAREST);sheet.paste(shown,(x,55+(256-shown.height)//2),shown);d.text((x,320),f'{n}px',font=font,fill=(178,218,206));x+=shown.width+20
sheet.save(r/'ClipDock-Icon-QA.png')
(r/'Icon-manifest.json').write_text(json.dumps({'original':True,'sizes':sizes,'sha256':hashlib.sha256(ico.read_bytes()).hexdigest(),'bytes':ico.stat().st_size},indent=2),'utf8')
print('ICON PASS',sizes,ico.stat().st_size,hashlib.sha256(ico.read_bytes()).hexdigest())