#!/usr/bin/env python3
"""A selected target must never turn into a new target during relative motion."""
import json,sys,subprocess
from pathlib import Path
w,c,out=sys.argv[1:4];cases=[]
def case(text,want,**args):cases.append((text,want,args))
def box(text,**args):case(text,'setup.target_translate_v1',frame='car',target_kind='box',**args)
for d,k,v in [('back','ahead_m',-1),('backward','ahead_m',-1),('backwards','ahead_m',-1),
              ('forward','ahead_m',1),('up','up_m',1),('down','up_m',-1),
              ('left','left_m',1),('right','left_m',-1)]:
    box(f'Put my box one metre {d} again.',**{k:v})
    box(f'Place the selected box two metres {d}.',**{k:2*v})
box('Put my box down one meter again.',up_m=-1)
box('It should be one meter above where the box is now.',up_m=1)
case('Put my point one metre back.', 'setup.target_translate_v1',frame='car',target_kind='point',ahead_m=-1)
case('Put it 1.5 meters right.', 'setup.target_translate_v1',frame='car',left_m=-1.5)
case('Place a box 5 m in front of my car.', 'NEW',ahead_m=5,left_m=0,up_m=0)
case('Put a box one meter above the car.', 'NEW',ahead_m=0,left_m=0,up_m=1)
case('Let me pick where my search results go.', 'settings.results_picker')
case('Could you choose where the results are saved?', 'settings.results_picker')
case('Where are results saved?', 'results.folder')
for t in ('Do not put my box one metre back.', 'Should I put my box one metre back?',
          'Put my box one metre behind the car.', 'Put the box 2 metres in front of my car.',
          'Put my selected point three meters left of the car.', 'Put my box 3000 metres left.',
          'Put the box down ten seconds.', 'Put my box one metre back and get rid of the UI for no reason.'):
    case(t,None)
q=[];rows=[]
for t,want,args in cases:
 for m in ['typed','speech']:
    i=len(q);r=dict(id=str(i),context_revision=i+1,interface=1,transcript=t,mode=m,final=True,context={})
    if m=='speech':r.update(native_final=True,confidence=-1)
    q.append(r);rows.append((r,want,args))
r=subprocess.run(['node','tools/run-module.js',w,c],input=''.join(json.dumps(z)+'\n' for z in q),text=True,capture_output=True,check=True)
res=list(map(json.loads,r.stdout.splitlines()));assert res.pop(0).get('ok')and len(res)==len(rows)
bad=[]
for (q,want,a),x in zip(rows,res):
    ss=x.get('steps',[])
    if want is None:ok=x['kind']!='program' and not ss and not x.get('options')
    elif want=='NEW':ok=[s['capability']for s in ss]==['setup.box_target','setup.box_place'] and ss[1]['args']==a
    else:ok=len(ss)==1 and ss[0]['capability']==want and all(ss[0]['args'].get(k)==v for k,v in a.items())
    if not ok:bad.append(dict(text=q['transcript'],mode=q['mode'],want=want,args=a,got=x))
Path(out).write_text(json.dumps(bad));print(len(rows)-len(bad),'/',len(rows));sys.exit(bool(bad))
