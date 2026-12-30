import subprocess,random,math,os
from PIL import Image,ImageDraw,ImageFilter
random.seed(4)
W=[("Paper Lanterns","Mira Vale","Harbor Lights",1,"mp3"),("Slow Tide","Mira Vale","Harbor Lights",2,"mp3"),("Half Past Rain","Mira Vale","Harbor Lights",3,"mp3"),("Glass Orchard","Mira Vale","Harbor Lights",4,"mp3"),
("Neon Koi","Tetra Dusk","Night Market",1,"flac"),("Vending Machine Moon","Tetra Dusk","Night Market",2,"flac"),("Last Train to Everywhere","Tetra Dusk","Night Market",3,"flac"),
("夜明けのうた","青いランプ","透明な街",1,"mp3"),("星をひろう","青いランプ","透明な街",2,"mp3"),
("Copper Sky","The Low Rooms","Field Notes",1,"ogg"),("Kettle & Bones","The Low Rooms","Field Notes",2,"ogg"),("Long Way Down the Hall","The Low Rooms","Field Notes",3,"ogg"),
("Bramble","Ines Okoro","Bramble",1,"mp3"),("Ember Season","Ines Okoro","Ember Season",1,"wav"),("Soft Machines","Pilot Etude","Soft Machines",1,"m4a"),("Café del Río","Señor Niño","Verano",1,"mp3")]
cols={"Harbor Lights":((18,42,66),(255,170,90)),"Night Market":((40,12,52),(255,70,140)),"透明な街":((12,60,70),(120,240,220)),"Field Notes":((92,66,34),(240,214,150)),"Bramble":((30,60,30),(190,230,110)),"Ember Season":((70,20,14),(255,120,60)),"Soft Machines":((40,46,60),(150,180,255)),"Verano":((240,190,60),(230,80,50))}
os.makedirs('Music',exist_ok=True)
for al,(a,b) in cols.items():
  S=900;im=Image.new('RGB',(S,S),a);d=ImageDraw.Draw(im)
  g=Image.new('RGB',(S,S),a);gd=ImageDraw.Draw(g);cx,cy=random.randint(250,650),random.randint(200,600);gd.ellipse((cx-300,cy-300,cx+300,cy+300),fill=b);g=g.filter(ImageFilter.GaussianBlur(110));im=Image.blend(im,g,.85);d=ImageDraw.Draw(im)
  for i in range(7):
    y=430+i*70;pts=[(x,y+34*math.sin(x/ (70+i*13)+i*1.7)) for x in range(-10,S+20,10)]+[(S,S),(0,S)];c=tuple(int(a[k]*(1-i/9)*.8+b[k]*i/30) for k in range(3));d.polygon(pts,fill=c)
  d.ellipse((cx-90,cy-90,cx+90,cy+90),fill=tuple(min(255,int(v*1.05+20)) for v in b));im.save(f'c_{al}.png'.replace('/','_'))
for i,(t,ar,al,n,ext) in enumerate(W):
  p=f'Music/{ar}/{al}';os.makedirs(p,exist_ok=True);o=f'{p}/{n:02d} {t.replace("&","and")}.{ext}'
  f=random.choice([220,247,262,294,330]);du=30+i*3 if i else 60
  src=f"sine=f={f}:r=44100:d={du}[a];sine=f={f*1.5}:r=44100:d={du}[b];sine=f={f*2}:r=44100:d={du},tremolo=f=2:d=0.8[c];[a][b][c]amix=3,aformat=channel_layouts=stereo"
  meta=['-metadata',f'title={t}','-metadata',f'artist={ar}','-metadata',f'album={al}','-metadata',f'track={n}','-metadata','date=2024']
  cmd=['ffmpeg','-v','error','-y','-f','lavfi','-i',src]
  if ext in('mp3','flac','m4a'): cmd+=['-i',f'c_{al}.png','-map','0:a','-map','1:v','-c:v','mjpeg' if ext!='flac' else 'png','-disposition:v','attached_pic']
  if ext=='mp3': cmd+=['-b:a','160k','-id3v2_version','3']
  if ext=='ogg': cmd+=['-c:a','libvorbis']; Image.open(f'c_{al}.png').save(f'{p}/cover.jpg')
  if ext=='m4a': cmd+=['-c:a','aac']
  if ext=='wav': Image.open(f'c_{al}.png').save(f'{p}/cover.jpg')
  r=subprocess.run(cmd+meta+[o],capture_output=True,text=True)
  if r.returncode: print(o,r.stderr[-300:])
