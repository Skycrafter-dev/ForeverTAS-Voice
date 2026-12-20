#!/usr/bin/env python3
"""Development contracts with explicit independent meanings; not the sealed gate."""
import json, os, subprocess, sys
from pathlib import Path
from collections import Counter
w,c,out=sys.argv[1:4]
cases=[]
def case(text,*steps):
    cases.append((text,list(steps)))
def cond(expr):
    return ('setup.condition',{'expr':expr})
def window(lo,hi):
    return ('setup.input_window',{'from_ms':lo,'to_ms':hi})
def move(axis,d,kind='box'):
    return ('setup.target_translate_v1',{'frame':'car',axis:d,'target_kind':kind})
def resize(length,width,**rest):
    return ('setup.target_resize_v1',dict(length_m=length,width_m=width,mode='set',**rest))
def command(a,**fields):
    # All catalog intent defaults, not just the one field expected to change.
    args=dict(action=a,argument='',integer=0,opened_replay_seek=None,option_value='',
              pass_window=None,pickup_reference=0,predicate=[2,1],rate=0,
              replay_choice=None,replay_event=None,replay_followup=0)
    return (a,dict(args,**fields))
case('change the conditions to the car above Y seventy seven.',cond('car.position.y > 77'))
case('and set my input modifications to be between three seconds and five point six.',window(3000,5600))
case('change my input passes to be between three and five point six seconds.',window(3000,5600))
case('Change the time frame to be between three and five and a half.',window(3000,5500))
case('The time frame should be between four and seven.',window(4000,7000))
case('Move the box back.',move('ahead_m',-1))
case('Shrink the box to 2 by 4 meters.',resize(2,4))
case('Make the box lower.',move('up_m',-1))
case('lower the box by one meter',move('up_m',-1))
case("change the target back to finish time and the car's Y coordinate must be above 155",command('search.set_target',argument='finish time'),cond('car.position.y > 155'))
case('Go back one more second.',command('viewer.rewind',integer=1000))
case('Go to five seconds.',command('viewer.seek',argument='5'))
case('Go back.',command('viewer.back'))
case('The car must be above Y seventy seven.',cond('car.position.y > 77'))
case('And X below 54.',cond('car.position.x < 54'))
case('Change the target to finish time.',command('search.set_target',argument='finish time'))
case('Put a box five meters in front of the car.',('setup.box_target',{}),('setup.box_place',{'ahead_m':5,'left_m':0,'up_m':0}))
case('Move the box five meters forward.',move('ahead_m',5))
case('Undo.',command('app.undo_voice_edit'))
case('Delete the entire condition script.',command('search.clear_condition'))
case('go to the last input.',command('viewer.input_jump',integer=2))
case('Go back one second.',command('viewer.rewind',integer=1000))
case('Lower the selected point by 2.5 metres',move('up_m',-2.5,'point'))
case('Raise the current box by six meters.',move('up_m',6))
case('Move the selected box right.',move('left_m',-1))
case('The time frame must be between zero and zero point eight seconds.',window(0,800))
case('Shrink the box to three by four by two meters.',resize(3,4,height_m=2))
case('Go back two more seconds.',command('viewer.rewind',integer=2000))
case('Set my constraints to the car below X 12.',cond('car.position.x < 12'))
for t in ('do not lower the box', 'go back one more', 'what if I shrink the box to 2 by 4 meters',
          'lower the box by eleven seconds','the time frame should be between four and tomorrow',
          'change the time frame to be between four and two',
          'lower the box by 2001 meters','shrink the box to zero by four meters',
          'set my input passes to be between 2 and 6 minutes or start the camera',
          'the car above which coordinate','make sure the text box appears lower','raise the box unless I say no'):
    case(t)
rows=[(t,e,m) for t,e in cases for m in ['typed','speech']]
reqs=[]
for i,(t,e,m) in enumerate(rows):
    q=dict(id=str(i),interface=1,context_revision=i+1,mode=m,stable=False,final=True,transcript=t,context={})
    if m=='speech':q.update(native_final=True,confidence=-1)
    reqs.append(q)
p=subprocess.run(['node','tools/run-module.js',w,c],input=''.join(json.dumps(q)+'\n' for q in reqs),capture_output=True,check=True,text=True,timeout=240)
ans=list(map(json.loads,p.stdout.splitlines()));assert ans[0]['ok'] and len(ans)==len(rows)+1
counts=Counter();report=[]
for (t,e,m),r in zip(rows,ans[1:]):
    got=[(s['capability'],s['args']) for s in r.get('steps',[])]
    ok=got==e and (r['kind']=='program' if e else r['kind']!='program' and not r.get('options'))
    counts[m,ok]+=1;report.append(dict(text=t,mode=m,expected=e,got=got,kind=r['kind'],ok=ok))
Path(out).write_text(''.join(json.dumps(x)+'\n' for x in report))
print(dict(counts))
sys.exit(any(not x['ok'] for x in report))
