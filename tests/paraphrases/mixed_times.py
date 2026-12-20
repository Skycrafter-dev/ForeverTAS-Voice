#!/usr/bin/env python3
"""Independent expected physical dimensions and signed magnitudes, on both input paths."""
import json,sys,subprocess
from pathlib import Path
from collections import Counter
w,c,out=sys.argv[1:4];cases=[]
def case(t,cap=None,**args):cases.append((t,cap,args))
for p,n in [('six seconds and a half',6.5),('six seconds and a quarter',6.25),
 ('six seconds and three quarters',6.75),('six and a half seconds',6.5),('six and a quarter seconds',6.25),
 ('six and three quarters seconds',6.75),('six point five seconds',6.5),('half a second',.5),
 ('a second and a half',1.5),('five seconds and two tenths',5.2)]:
    case('Jump to '+p,'viewer.seek',argument=str(n))
    case('Go back '+p,'viewer.rewind',integer=round(1000*n))
    case('Set the pass window from zero seconds to '+p,'setup.input_window',from_ms=0,to_ms=round(1000*n))
case('set the pass window from a second and a half to six seconds and a quarter','setup.input_window',from_ms=1500,to_ms=6250)
for p,n in [('one minute and a half',90),('a minute and a quarter',75),('three and three quarters minutes',225),
            ('half a minute',30),('a minute and a half',90),('one point five minutes',90)]:
    case('restart the search every '+p,'search.restart_every',integer=n)
for p in ('twelve seconds and a half','six seconds and a quarter','one second and a half','a quarter of a second'):
    case('restart the search every '+p)
for p in ('the very last input change','the final input','the latest input event','the very final input'):
    case('Jump to '+p,'viewer.input_jump',integer=2)
case('go to the previous input change','viewer.input_jump',integer=-1)
for p,n in [('a point three metres ahead',3),('a point at three metres ahead',3),('a point point three metres ahead',.3),('a point at 2.5 metres ahead',2.5)]:
    case('Make it '+p,'setup.point_place_v1',frame='car',ahead_m=n)
case('put a box point three metres ahead of the car','MULTI')
q=[];rows=[]
for t,cap,expected in cases:
 for m in ['typed','speech']:
    i=len(q);r=dict(id=str(i),context_revision=i+1,interface=1,transcript=t,mode=m,final=True,context={})
    if m=='speech':r.update(native_final=True,confidence=-1)
    q.append(r);rows.append((t,m,cap,expected))
run=subprocess.run(['node','tools/run-module.js',w,c],input=''.join(json.dumps(z)+'\n' for z in q),text=True,capture_output=True,check=True)
res=list(map(json.loads,run.stdout.splitlines()));assert res.pop(0).get('ok')and len(res)==len(rows)
bad=[];n=Counter()
for (t,m,cap,ex),r in zip(rows,res):
    steps=r.get('steps',[])
    if cap is None:ok=r['kind']!='program' and not steps and not r.get('options')
    elif cap=='MULTI':ok=[s['capability']for s in steps]==['setup.box_target','setup.box_place']and steps[1]['args']==dict(ahead_m=.3,left_m=0,up_m=0)
    else:ok=len(steps)==1 and steps[0]['capability']==cap and all(steps[0]['args'].get(k)==v for k,v in ex.items())
    n[m,ok]+=1
    if not ok:bad.append(dict(text=t,mode=m,capability=cap,args=ex,got=r))
Path(out).write_text(json.dumps(bad));print(dict(n));sys.exit(bool(bad))
