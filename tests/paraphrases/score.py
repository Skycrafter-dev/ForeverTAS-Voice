"""Score baseline/candidate with a known native catalog oracle and the WASM host ABI."""
import argparse,json,subprocess,re,sys
from pathlib import Path
from collections import Counter
p=argparse.ArgumentParser();p.add_argument('module');p.add_argument('capabilities');p.add_argument('split',choices=['development','local-heldout']);p.add_argument('out');x=p.parse_args()
here=Path(__file__).parent;repo=here.parent.parent
a=[json.loads(s) for s in subprocess.check_output([sys.executable,'-B',str(here/'generate.py')],text=True).splitlines()]
a=[row for row in a if row[1] in ('base',x.split)]
def makeq(i,t):return {'id':str(i),'interface':1,'context_revision':i+1,'mode':'speech','confidence':-1,'native_final':True,'stable':False,'preview_staged':False,'final':True,'transcript':t,'context':{}}
q=[makeq(i,row[2]) for i,row in enumerate(a)]
rs=subprocess.run(['node',str(repo/'tools/run-module.js'),x.module,x.capabilities],input='\n'.join(map(json.dumps,q))+'\n',capture_output=True,check=True,text=True,timeout=430)
rr=[json.loads(y) for y in rs.stdout.splitlines()];assert rr[0].get('ok') and len(rr)==len(a)+1
def semantics(v):
 return [(s['capability'],s.get('args',{})) for s in v.get('steps',[])]
base={};out=[];counts=Counter()
for (k,d,t),v in zip(a,rr[1:]):
 got=semantics(v);kind=v.get('kind')
 if d=='base':
  base[k]=(got,kind,v);continue
 expected,ek,original=base[k]
 if not expected or expected[0][0]!=k:result='unresolved-oracle'
 elif kind!='program' or not got:result='abstain'
 elif got!=expected:result='wrong'
 else:result='exact'
 counts[result]+=1;out.append({'action':k,'text':t,'result':result,'kind':kind,'expected':expected,'got':got,'base_kind':ek})
Path(x.out).write_text(''.join(json.dumps(r)+'\n' for r in out))
print(dict(counts), 'actions:',len(base),'utterances:',len(out))
