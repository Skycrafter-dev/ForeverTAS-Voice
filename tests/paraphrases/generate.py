"""Local public-style evaluation. No external/sealed data. A pair's expected result
is the *complete* semantics of its canonical catalog example (validated separately)."""
import json,re,hashlib,sys
from pathlib import Path
here=Path(__file__).parent
repo=here.parent.parent
catalog=dict(re.findall(r'\{A::\w+,\s*E::\w+,\s*"([^"]+)",\s*"([^"]*)"',(repo/"grammar/src/app/local_intent.cpp").read_text()))
dev=dict(l.split('\t',1) for l in (here/'dev.tsv').read_text().splitlines() if l)
assert len(catalog)==133 and set(catalog)==set(dev)
def human(x):
 return x.replace("’","'")
def holdout(x,a):
 # Alternate surface families, quantity forms and discourse placement. These
 # are reserved for the candidate run, not the development failure reports.
 items=((r'\bshow\b','display'),(r'\blist\b','give me a list of'),(r'\binputs\b','input events'),(r'\bcurrent\b','active'),(r'\bselected\b','highlighted'),(r'\bsaved\b','stored'),(r'\bsetups\b','saved configurations'),(r'\bonly\b','exclusively'),(r'\bduplicate\b','make a copy of'),(r'\bopen\b','bring up'),(r'\bremove\b','take out'),(r'\bevery\b','each'),(r'\brestart\b','start over'),(r'\bactivate\b','turn on'),(r'\bdisable\b','switch off'),(r'\benable\b','switch on'),(r'\bgo to\b','take me to'),(r'\brename\b','change the name of'),(r'\b2\b','two'),(r'\b1\b','one'),(r'\b5\b','five'))
 def one(s):
  # Leave labels after 'as' and tab/setup names alone.
  if ' as ' in s: head,tail=s.split(' as ',1);return one(head)+' as '+tail
  for p,repl in items:
   if re.search(p,s,re.I):return re.sub(p,repl,s,count=1,flags=re.I)
  return s
 return [f"Uh, {one(x)} please", f"Okay, {one(a.rstrip('?'))}, thanks"]
cases=[]
for i,(k,a) in enumerate(catalog.items()):
 d=human(dev[k]);cases.extend([(k,"base",a),(k,"development",d)])
 for u in holdout(d,a):cases.append((k,"local-heldout",u))
for row in cases:print(json.dumps(row,ensure_ascii=True))
