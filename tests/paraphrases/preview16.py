#!/usr/bin/env python3
"""Independent contracts for angle/target semantics and device grounding."""
from pathlib import Path
import collections,json,subprocess,sys
w,c,out=sys.argv[1:4];cases=[]
def case(text,cap=None,args=None,ctx=None):
    cases.append((text,cap,args or {},ctx or {}))
def condition(t,expr):case(t,'setup.condition',{'expr':expr})
condition('The car should be upside down.','(abs(deg(car.roll)) > 90 and abs(deg(car.pitch)) < 90)')
condition('Keep the car upright.','(abs(deg(car.roll)) <= 90 or abs(deg(car.pitch)) >= 90)')
condition('The roll of the car should be below zero','car.roll < 0')
condition('roll below zero','car.roll < 0')
condition('Require pitch at least 45 degrees','deg(car.pitch) >= 45')
condition('yaw is above -1 rad','car.yaw > -1')
condition('car yaw is smaller than 0.1 radians','car.yaw < 0.1')
case('The roll of the car should be below zero?')
for t,a in [('Put my box down one meter again',{'up_m':-1}),('It should be one meter above where the box is now',{'up_m':1}),
            ('Put the selected box forward 2 m',{'ahead_m':2})]:
    case(t,'setup.target_translate_v1',dict(a,frame='car',target_kind='box'))
case('My target should be a point three meters ahead of the car','setup.point_place_v1',{'ahead_m':3,'frame':'car'})
case('Put a box one meter above the car','MULTI')
for t in ('It should be 2001 meters above where the box is now','Put my box down three seconds','Is the car upside down?',
          'What is the roll of the car?','Enable GPU controls','Enable GPU root fools',
          'Enable GPU search','Use fake GPU search'):
    case(t)
for id in ['cuda','hip']:
    case('Use '+id+' search','search.set_backend',{'argument':id})
    ctx=dict(local_gpu_choices_v1=[id])
    case('Enable GPU search.','search.set_backend',{'argument':id},ctx)
    case('Can you enable GPU search?','search.set_backend',{'argument':id},ctx)
    case('Should I enable GPU search?',ctx=ctx)
    case('Is GPU search enabled?',ctx=ctx)
    case('Enable GPU search?',ctx=ctx) # may offer an explicitly typed step, no write.
    case('Enable GPU search','search.set_backend',{'argument':id},
        dict(local_gpu_choices_v1=['cuda','hip'],selected_local_gpu_v1=id))
case('Enable GPU search',ctx=dict(local_gpu_choices_v1=['cuda','hip']))
case('Enable GPU search',ctx=dict(local_gpu_choices_v1=['bad','remote','cpu']))
for t,cap,a in [('Roll the replay from here.','viewer.play',{}),('Put the replay at 5.2.','viewer.seek',{'argument':'5.2'}),
                ('Scrub the timeline to five seconds and two tenths.','viewer.seek',{'argument':'5.2'}),
                ('Back it up one second.','viewer.rewind',{'integer':1000}),('A second earlier than this.','viewer.rewind',{'integer':1000}),
                ('One notch faster, please.','viewer.faster',{}),('Drop the playback speed a step.','viewer.slower',{}),
                ('What time is it in the replay?','viewer.clock',{}),('What tabs do I have open?','tabs.list',{}),
                ('One tab to the right.','tabs.next',{}),('Hop back a tab.','tabs.previous',{}),('Start another empty tab.','tabs.new',{})]:
    case(t,cap,a)
case('Bruteforce distance to finish at 8 seconds','DISTANCE',{'at_ms':8000})
case('Run basic brute force distance to the finish at five seconds and a half.','DISTANCE',{'at_ms':5500})
case('Vootfalls distance to finish at eight seconds.')
case('What if I bruteforce distance to finish at 8 seconds?')
case('Bruteforce distance to finish at 8.001 seconds')
case('Do not bruteforce distance to finish at 8 seconds')
rqs=[];rows=[]
for t,cap,a,ctx in cases:
 for m in ['typed','speech']:
    i=len(rqs);r=dict(id=str(i),context_revision=i+1,interface=1,transcript=t,mode=m,final=True,context=ctx)
    if m=='speech':r.update(native_final=True,confidence=-1)
    rqs.append(r);rows.append((r,cap,a))
def run(caps):
    return subprocess.run(['node','tools/run-module.js',w,str(caps)],input=''.join(json.dumps(z)+'\n' for z in rqs),text=True,capture_output=True,check=True)
# The frozen current host must refuse the plan, not silently run its Start leg.
old=list(map(json.loads,run(c).stdout.splitlines()));assert old.pop(0).get('ok')
assert all(r['kind']=='none' and not r.get('steps') for (_,cap,_),r in zip(rows,old) if cap=='DISTANCE')
simulated=json.loads(Path(c).read_text());simulated['capabilities'].append({'name':'setup.distance_to_finish_v1','safety':'undoable','kind':'setup'})
versioned=Path(out).with_suffix('.caps.json');versioned.write_text(json.dumps(simulated))
proc=run(versioned)
res=list(map(json.loads,proc.stdout.splitlines()));assert res.pop(0).get('ok')and len(res)==len(rows)
bad=[];n=collections.Counter()
for (q,cap,ex),r in zip(rows,res):
    t=q['transcript'];ss=r.get('steps',[])
    if cap is None:ok=(r['kind']!='program' and not ss and (not r.get('options') or t=='Enable GPU search?')) or (t=='What is the roll of the car?' and [s['capability']for s in ss]==['app.explain'])
    elif cap=='DISTANCE':ok=[s['capability']for s in ss]==['setup.distance_to_finish_v1','search.start'] and ss[0]['args']==ex
    elif cap=='MULTI':ok=[s['capability']for s in ss]==['setup.box_target','setup.box_place']and ss[1]['args']==dict(ahead_m=0,left_m=0,up_m=1)
    else:ok=len(ss)==1 and ss[0]['capability']==cap and all(ss[0]['args'].get(k)==v for k,v in ex.items())
    n[q['mode'],ok]+=1
    if not ok:bad.append(dict(text=t,mode=q['mode'],capability=cap,args=ex,got=r))
Path(out).write_text(json.dumps(bad));print(dict(n));sys.exit(bool(bad))
