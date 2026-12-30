import subprocess,time,os
def wr(app,t,ar,al,st,pos,dur,at,rate=1.0):
  open('/tmp/mock.tmp','w').write('\n'.join(map(str,[app,t,ar,al,st,int(pos),int(dur),int(at),rate]))+'\n');os.rename('/tmp/mock.tmp','/tmp/mock.txt')
now=lambda:time.time()*1000
def pos():
  open('/tmp/pos.txt','w').close();subprocess.run(['./w','poke.exe','32860']);time.sleep(.08);a,p,pl=open('/tmp/pos.txt').read().split();return int(a),int(p),int(pl)
def chk(name,exp,tol=60):
  a,p,pl=pos();e=exp(a);print(('ok  ' if abs(p-e)<=tol else 'BAD ')+f'{name}: got {p} want {e:.0f} playing {pl}')
t0=now();wr('Spotify.exe','Song A','X','Y',4,10000,200000,t0);time.sleep(1.2);chk('start mid song',lambda a:10000+a-t0)
wr('Spotify.exe','Song A','X','Y',4,10000,200000,now());time.sleep(1);chk('same place resent with a new time',lambda a:10000+a-t0)
t1=now();wr('Spotify.exe','Song A','X','Y',4,90000,200000,t1);time.sleep(1);chk('jump ahead',lambda a:90000+a-t1)
t2=now();p2=90000+t2-t1;wr('Spotify.exe','Song A','X','Y',5,p2,200000,t2);time.sleep(1.5);chk('paused',lambda a:p2)
t3=now();wr('Spotify.exe','Song A','X','Y',4,p2,200000,t3);time.sleep(1);chk('resumed',lambda a:p2+a-t3,450)
# next song: title changes first, old position still showing, right one half a second later
t4=now();wr('Spotify.exe','Song B','X','Y',4,p2,200000,t3);time.sleep(.6);wr('Spotify.exe','Song B','X','Y',4,600,180000,now());t5=now();time.sleep(1);chk('next song, late position',lambda a:600+a-t5)
t6=now();wr('chrome.exe','Song C','X','Y',4,5000,100000,t6,1.5);time.sleep(1.5);chk('1.5x speed in a browser',lambda a:5000+(a-t6)*1.5)
t7=now();wr('odd.exe','Song D','X','Y',4,7000,100000,-11644473600000);time.sleep(1.5);chk('player that gives no time stamp',lambda a:7000+a-t7,450)
os.remove('/tmp/mock.txt');time.sleep(1);print('nothing playing ->',pos())
