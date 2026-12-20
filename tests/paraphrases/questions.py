#!/usr/bin/env python3
"""Actual WASM boundary: questions cannot dispatch even a view-type setter.
Generate the property tests from the running app's capability inventory, not
a fixed list of known problematic toggles. No real actions are executed."""
import argparse,collections,json,re,subprocess
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('wasm');p.add_argument('caps');p.add_argument('output');x=p.parse_args()
catalog=json.loads(Path(x.caps).read_text())['capabilities']
safety={c['name']:c['safety'] for c in catalog}
rows=[]; total=collections.Counter(); bad=[]
def add(t,group,mode='typed',want=None,**extra):
    i=len(rows)
    q=dict(id=str(i),context_revision=i+1,interface=1,transcript=t,mode=mode,final=True,stable=False,context={})
    if mode=='speech':q.update(native_final=True,confidence=-1)
    q.update(extra);rows.append((q,group,want))
def query(text,group,**extra):
    for mode in ('typed','speech'):add(text,group,mode,**extra)
for c in catalog:
    if c['safety']=='read':continue
    a=c['name'];stem=a.split('.')[-1]
    title=re.sub(r'^(?:set_|toggle_|use_|switch_|change_|enable_|disable_)','',stem).replace('_',' ')
    # Every non-read catalog entry incl. members treated as view by the host;
    # every query must read or abstain, even if a future command recognizes it.
    for t in (f'Is the {title} on?',f'Are the {title} settings enabled',
              f'Does the {title} setting change now?',f'What is the current {title}?',
              f'Which {title} is active?',f'How many {title} are enabled?',
              f'The {title} is off, right?'):
        query(t,'generated')
for t in ('Is the attempt preview on?', 'Is the attempt preview off',
          'Was live attempt preview enabled?', 'Are attempt previews currently disabled?',
          'What is the state of the attempt preview?', 'What does the current attempt preview show?',
          'Is attempt preview switched off right now?', 'Do I have attempt preview enabled?',
          'Is attempt preview enabled for this search?', 'Tell me whether attempt preview is on.',
          'What’s the current attempt-preview setting?', 'Is there a live attempt preview showing?',
          'Can you check if the attempt preview is off?'):
    query(t,'state',want='analysis.attempt_preview')
for t in ('Do I have attempt preview on?', 'Should we turn the attempt preview on?',
          'What happens if I turn on the preview?', 'Turn it on, right?',
          'Can I enable the attempt preview?', 'Is the preview off or should I start the search?',
          'Is the attempt preview enabled and the backend set to CPU?',
          'Could you tell me whether the attempt preview is on?',
          'Does this change the target and start searching?',
          'Would the search start if I changed the target?'):
    query(t,'intent-conflict')
for t,cap in [('Can you turn on the attempt preview?','analysis.preview_attempts'),
              ('Could you rewind 0.2 seconds for me?','viewer.rewind'),
              ('use 4 cpu workers','settings.cpu_workers')]:
    query(t,'explicit',want=cap)
for t,cap in [('use 4 cpu workers?','settings.cpu_workers'),('use the speed setup?','setups.use'),
              ('turn on attempt preview?','analysis.preview_attempts')]:
    query(t,'tentative',want=cap)
for mode in ('speech','readings'):
    for witness,alt in [('is the attempt preview on','turn on the attempt preview'),('turn on the attempt preview','is the attempt preview on')]:
        add(witness,'beam',mode,alternatives=[{'text':alt,'logprob':0.0},{'text':witness,'logprob':-0.1}])
query('Is starting the search on CPU right?', 'partial',final=False)
def run(q):
    r=subprocess.run(['node','tools/run-module.js',x.wasm,x.caps],input=''.join(json.dumps(z)+'\n' for z in q),text=True,capture_output=True,check=True,timeout=240)
    out=list(map(json.loads,r.stdout.splitlines()));assert len(out)==len(q)+1 and out[0].get('ok');return out[1:]
def check(ok,category,q,r):
    total[category,'pass' if ok else 'fail']+=1
    if not ok and len(bad)<60:bad.append(dict(text=q.get('transcript'),category=category,mode=q.get('mode'),answer=r))
follow=[]
for first in range(0,len(rows),180):
    batch=rows[first:first+180]
    for (q,g,w),r in zip(batch,run([q for q,_,_ in batch])):
        caps=[s['capability']for s in r.get('steps',[])];opts=r.get('options',[])
        readonly=(r['kind'] not in ('bind',) and not r.get('chosen_text') and not r.get('prefix') and
                  (r['kind']!='program' or bool(caps)) and all(safety.get(v)=='read' for v in caps) and
                  all(safety.get(s.get('capability'))=='read' for opt in opts for s in opt.get('steps',[])))
        if g=='explicit':ok=r['kind']=='program' and caps==[w]
        elif g=='tentative':
            ok=(r['kind']=='clarify' and r.get('allow_default') and len(opts)==1 and
                [s['capability'] for s in opts[0]['steps']]==[w] and not caps and 'Say yes' in r.get('question',''))
            if ok:
                for word in ('yes','no'):
                    fq=dict(q,transcript=word,native_final=True,confidence=.99,mode='speech',
                        pending=dict(question_id=r['question_id'],options=opts,allow_default=True))
                    follow.append((word,fq,w))
        elif g=='state':ok=readonly and r['kind']=='program' and caps==[w]
        else:ok=readonly
        check(ok,g,q,r)
for (word,q,cap),r in zip(follow,run([q for _,q,_ in follow])):
    got=[s['capability'] for s in r.get('steps',[])]
    check((r.get('status_hint')=='choice' and r.get('choice')==0 and got==[cap])if word=='yes' else (not got and r['kind']!='program'),'followup-'+word,q,r)
result={'tested_catalog_entries':sum(c['safety']!='read'for c in catalog),'counts':{f'{k[0]}:{k[1]}':v for k,v in total.items()},'failures':bad}
Path(x.output).write_text(json.dumps(result));print(result['tested_catalog_entries'],result['counts']);raise SystemExit(bool(bad))
