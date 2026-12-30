# stand-in for lrclib.net, same answers shape, with made-up songs
import http.server,json,urllib.parse,time,sys
def st(t): return f"[{int(t//60):02d}:{t%60:05.2f}]"
W=["Every satellite is singing","Every satellite is slow","It's only noise until you're listening","It's only light until you go"]
t=1.0;y="version: '1.0'\nmetadata:\n  title: Satellite Hours\n  artist: Juno Field\nlines:\n";sy=''
for l in W:
  s=t;ws=l.split();w='';
  for i,x in enumerate(ws):
    e=t+.28+.03*len(x);q=(x+(' ' if i<len(ws)-1 else '')).replace("'","''");w+=f"  - text: '{q}'\n    start_ms: {int(t*1000)}\n    end_ms: {int(e*1000)}\n";t=e
  y+=f"- text: \"{l}\"\n  start_ms: {int(s*1000)}\n  end_ms: {int(t*1000)}\n  words:\n{w}";sy+=st(s)+l+'\n';t+=.8
y+="plain: |\n  Every satellite is singing\n"
def rec(i,tn,ar,d,sync=None,ws=False,lf=None,plain='x',ins=False): return dict(id=i,name=tn,trackName=tn,artistName=ar,albumName='Hours',duration=d,instrumental=ins,hasWordSync=ws,plainLyrics=plain,syncedLyrics=sync,lyricsfile=lf)
DB=[rec(1,'Satellite Hours','Juno Field',180.0,sy),rec(2,'Satellite Hours (Live)','Juno Field',260.0,sy),rec(3,'Satellite Hours','Juno Field',181.0,sy,True,y),rec(4,'Bramble','Ines Okoro',66.0,"[00:01.00]Bramble in the hedge row\n[00:05.00]Caf\u00e9 \"quotes\" \\ and \u591c\n"),rec(5,'Slow Tide','Mira Vale',33.0,None,plain="Only plain words\nNo timing here"),rec(6,'Soft Machines','Pilot Etude',72.0,None,plain=None,ins=True)]
class H(http.server.BaseHTTPRequestHandler):
  def do_GET(s):
    u=urllib.parse.urlparse(s.path);q={k:v[0] for k,v in urllib.parse.parse_qs(u.query).items()};lo=lambda a:a.lower();print(s.path,'| UA',s.headers.get('User-Agent'),flush=True)
    m=[r for r in DB if (lo(q['track_name']) in lo(r['trackName']) if 'track_name' in q else all(w in lo(r['trackName']+' '+r['artistName']) for w in lo(q.get('q','')).split())) and lo(q.get('artist_name','')) in lo(r['artistName'])]
    if u.path=='/api/get': m=[r for r in m if lo(r['trackName'])==lo(q['track_name']) and ('duration' not in q or abs(r['duration']-float(q['duration']))<=2)];b=json.dumps(m[0]) if m else '{"code":404,"name":"TrackNotFound"}';c=200 if m else 404
    else: b=json.dumps(m);c=200
    b=b.encode();s.send_response(c);s.send_header('Content-Type','application/json');s.send_header('Content-Length',str(len(b)));s.end_headers();s.wfile.write(b)
  def log_message(s,*a): pass
http.server.ThreadingHTTPServer(('127.0.0.1',8099),H).serve_forever()
