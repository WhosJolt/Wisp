import subprocess,time,array,math,os,sys
e=dict(os.environ,DISPLAY=':77',XDG_RUNTIME_DIR='/tmp/xdg')
def x(*a): subprocess.run(['xdotool',*map(str,a)],env=e)
for ext in sys.argv[1:]:
  subprocess.run(['bash','-c',f'W=1.6 ./run.sh "Z:\\\\home\\\\user\\\\wt\\\\Music\\\\ZTest\\\\Chirp\\\\{ext}.{ext}"'])
  time.sleep(.6);open('/tmp/pos.txt','w').close()
  p=subprocess.Popen(['parec','-d','out.monitor','--format=s16le','--rate=44100','--channels=1','--latency-msec=10'],stdout=open('/tmp/r.raw','wb'),env=e);
  out=[]
  for fx in (.5,.8,.25):
    x('mousemove',374+int(1172*fx),821,'click',1);time.sleep(1.6)
    subprocess.run(['./w','poke.exe','32860']);time.sleep(.05);t=time.time()*1000;n=os.path.getsize('/tmp/r.raw')//2;out.append((t,n))
    time.sleep(.4)
  p.kill();a=array.array('h');d=open('/tmp/r.raw','rb').read();a.frombytes(d[:len(d)//2*2])
  L=[l.split() for l in open('/tmp/pos.txt')]
  for (t,n),l in zip(out,L):
    # frequency around the logged moment, from zero crossings over 0.5 s before
    end=n-int((t-int(l[0]))*44.1);w=a[end-22050:end];z=[i for i in range(1,len(w)) if w[i-1]<0<=w[i]]
    f=(len(z)-1)*44100/(z[-1]-z[0]) if len(z)>9 else 0;heard=(f-300)/10+.25
    print(ext,'app says %.2f s, sound is at %.2f s, diff %.0f ms'%(int(l[1])/1000,heard,(int(l[1])/1000-heard)*1000))
