#!/usr/bin/env python3
"""Independent absolute ranges, attitude semantics, and tentative review negotiation."""
import collections,json,subprocess,sys
from pathlib import Path
w,c,out=sys.argv[1:4];cases=[]
def case(text,*want):cases.append((text,list(want)))
def step(cap,**args):return cap,args
def win(lo,hi):return step('setup.input_window',from_ms=lo,to_ms=hi)
def cnd(expr):return step('setup.condition',expr=expr)
def target(n):return step('search.set_target',argument=n)
case('Target finish time, then set the pass window from 3 to 5.5 seconds.',target('finish time'),win(3000,5500))
case('The target should be finish time, and the input modifications should be from four to seven seconds.',target('finish time'),win(4000,7000))
case('Change my target back to finish time and my car Y should be above 155.',target('finish time'),cnd('car.position.y > 155'))
case('My input time frame should be from 4 to 7 and my car Y should be above 155.',win(4000,7000),cnd('car.position.y > 155'))
case('The passes should touch the run from four seconds and a half until seven point six.',win(4500,7600))
case('Only change inputs from 4500 milliseconds through 7600 milliseconds.',win(4500,7600))
case('My pass window should be from 250 milliseconds to 2.5 seconds.',win(250,2500))
case('Only touch inputs from the four-second mark to the seven-second mark.',win(4000,7000))
case('My input changes should start at half a second and finish at seven point two.',win(500,7200))
case('The yaw angle should be higher than twelve degrees.',cnd('deg(car.yaw) > 12'))
case('yaw angle should be positive',cnd('car.yaw > 0'))
case('pitch should be no more than 0.1 radians',cnd('car.pitch <= 0.1'))
case('pitch angle of the car needs to be lower than 30 degrees',cnd('deg(car.pitch) < 30'))
case('The car should be belly up.',cnd('(abs(deg(car.roll)) > 90 and abs(deg(car.pitch)) < 90)'))
case('The roll of the car should be below zero?',step('setup.review_condition_v1',expr='car.roll < 0'))
case('Roll below zero?',step('setup.review_condition_v1',expr='car.roll < 0'))
case('Could you make sure that roll is below zero?',cnd('car.roll < 0'))
for t in ('Is roll below zero?','Should the pitch be above 45 degrees?', 'Do not change my input window.',
          'Can I change my pass window between 4 and 7?', 'My pass window should be from 7 to 4 seconds.',
          'My input window should be between four and seven tomorrow.',
          'The evaluation window for finishing should be from 4 to 7',
          'Switch to finish time and put the car through the screen',
          'Only modify inputs from 3 kilograms to 5 seconds.',
          'It should modify inputs from -1 to 5 seconds.',
          'What if I make the car upside down?'):
    case(t)
rows=[];q=[]
for t,e in cases:
 for m in ['typed','speech']:
    i=len(q);r=dict(id=str(i),context_revision=i+1,interface=1,transcript=t,mode=m,final=True,context={})
    if m=='speech':r.update(native_final=True,confidence=-1)
    q.append(r);rows.append((r,e))
def run(caps):
 r=subprocess.run(['node','tools/run-module.js',w,str(caps)],input=''.join(json.dumps(z)+'\n' for z in q),text=True,capture_output=True,check=True)
 out=list(map(json.loads,r.stdout.splitlines()));assert out.pop(0).get('ok')and len(out)==len(rows)
 return out
caps=json.loads(Path(c).read_text());capname='setup.review_condition_v1'
caps['capabilities'].append({'name':capname,'kind':'setup','safety':'undoable'})
newcaps=Path(out).with_suffix('.caps.json');newcaps.write_text(json.dumps(caps))
legacy=run(c);new=run(newcaps)
bad=[];n=collections.Counter()
for (r,e),old,ans in zip(rows,legacy,new):
    ss=ans.get('steps',[])
    if not e:
        ids=[s['capability']for s in ss]
        ok=not ids or r['transcript']=='Is roll below zero?' and set(ids)<= {'app.explain'}
        ok=ok and not ans.get('options')
    else:
        ok=len(ss)==len(e)
        if ok:ok=all(a==s['capability'] and all(s['args'].get(k)==v for k,v in x.items())for (a,x),s in zip(e,ss))
        if e[0][0]==capname:ok=ok and old['kind']=='none' and not old.get('steps')
    n[r['mode'],ok]+=1
    if not ok:bad.append(dict(text=r['transcript'],mode=r['mode'],expected=e,got=ans))
Path(out).write_text(json.dumps(bad));print(dict(n));sys.exit(bool(bad))
