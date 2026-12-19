"""Independent, literal semantic oracle: never asks the parser what it should expect."""
import json,sys,subprocess
from itertools import product
from pathlib import Path
w,c,out=sys.argv[1:];rows=[]
def cond(*expressions):return [('setup.condition',{'expr':e}) for e in expressions]
def radial(d,v):return [('setup.target_radial_v1',{'direction':d,'distance_m':v})]
def side(k,d):return [('setup.target_translate_v1',{'frame':'car',k:d})]
def add(t,e,group):rows.append((t,e,group))
for t in ('ensure that the car goes upwards','condition that the car goes upwards'):add(t,cond('car.velocity.y > 0'),'owner')
add('the car must be above y 52',cond('car.position.y > 52'),'owner')
add('set the condition of the car to be above y 73 and below x 554',cond('car.position.y > 73','car.position.x < 554'),'owner')
add('x greater than or equal to 3',cond('car.position.x >= 3'),'owner')
for t,e in [('move it closer',radial('closer',1)),('move it closer like five meters',radial('closer',5)),('further',radial('further',1)),('a bit to the left',side('left_m',1))]:add(t,e,'owner')
for x,(op,cmp),(n,num) in product('xyz',[('greater than','>'),('at most','<='),('equal to','='),('at least','>='),('under','<')],[('four','4'),('fifty two','52'),('three point five','3.5')]):
 add(f'set a condition that {x} is {op} {n} meters',cond(f'car.position.{x} {cmp} {num}'),'position')
for x,(op,cmp) in product('xyz',[('at least','>='),('under','<')]):
 for phrase,val in [('36 km/h','10'),('10 meters per second','10'),('25 mph','11.176')]:
  add(f'make sure velocity on {x} is {op} {phrase}',cond(f'car.velocity.{x} {cmp} {val}'),'units')
for axis,axis2 in ('xy','yz','zx'):
 add(f'ensure that {axis} is above 3 or below {axis2} 7',cond(f'car.position.{axis} > 3 or car.position.{axis2} < 7'),'logical')
 add(f'the car must be above {axis} 11 and at most {axis2} 17',cond(f'car.position.{axis} > 11',f'car.position.{axis2} <= 17'),'logical')
for t,exp in [('12 mph','19.312128'),('22 km/h','22')]:
 add('the car speed must be above '+t,cond('kmh(car.speed) > '+exp),'units')
for t in ('move it closer like minus five meters','the car must be above x 97 km/h','the car speed must be under 11 metres','move the camera closer to the checkpoint','move it closer to the wall','move it 2100 metres further','move it closer unless paused','start search only if somebody agrees','move it closer or delete this tab','do not start the search','set the condition of the car to be above y 73 and below an unknown dimension','the car must be below y 9 or teleport','move it closer to the car except tomorrow'):add(t,[],'no-action')
add('the car must be above x 8 or below z 7 and above y 13',cond('car.position.x > 8 or car.position.z < 7 and car.position.y > 13'),'mixed-logic')
add('the car must be above x 8 and below z 7 or above y 13',cond('car.position.x > 8 and car.position.z < 7 or car.position.y > 13'),'mixed-logic')
add('place the target point 7 meters ahead of the car and move it closer like two meters',[('setup.point_place_v1',{'frame':'car','ahead_m':7})]+radial('closer',2),'ordered')
def req(i,t,m):
 q={'id':str(i),'interface':1,'context_revision':i+1,'mode':m,'stable':False,'final':True,'transcript':t,'context':{}}
 if m=='speech':q.update(native_final=True,confidence=-1)
 return q
rows=[(t,e,g,m)for t,e,g in rows for m in ['typed','speech']]
rs=subprocess.run(['node','tools/run-module.js',w,c],input=''.join(json.dumps(req(i,t,m))+'\n' for i,(t,e,g,m) in enumerate(rows)),capture_output=True,check=True,text=True,timeout=240)
ans=list(map(json.loads,rs.stdout.splitlines()));assert ans[0].get('ok') and len(ans)==len(rows)+1
from collections import Counter
cnt=Counter();reports=[]
for (t,e,g,m),r in zip(rows,ans[1:]):
 got=[(s['capability'],s['args']) for s in r.get('steps',[])]
 k=r.get('kind');status='exact' if got==e and (not e or k=='program') else 'abstain' if not got else 'wrong'
 cnt[g,status]+=1;reports.append(dict(text=t,mode=m,group=g,status=status,got=got,expected=e,kind=k))
Path(out).write_text(''.join(json.dumps(x)+'\n' for x in reports));print(dict(cnt))
