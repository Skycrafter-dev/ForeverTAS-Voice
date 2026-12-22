// Run a module in one instance, including its startup cases, then the
// ordered native request corpus. The unlimited-looking cap is the ABI (32
// MiB), not the regression budget. By default fail at 16 MiB or if the
// warmed instance grows more than 1.5 MiB. Repeat the input corpus in
// one file to verify that retained regex state reaches a steady size.
// Usage: node tests/sustained-memory.js MODULE CAPABILITIES REQUESTS [max-pages] [max-growth]
const fs=require("fs");
const [,,wasm,caps,requests,maxPagesText="256",maxGrowthText="24"]=process.argv;
const maxPages=Number(maxPagesText),maxGrowth=Number(maxGrowthText);
if (!wasm || !caps || !requests || !Number.isInteger(maxPages) || maxPages<=0 ||
    !Number.isInteger(maxGrowth) || maxGrowth<0) throw new Error("invalid arguments");
const moduleInstance=new WebAssembly.Instance(new WebAssembly.Module(fs.readFileSync(wasm)),{});
const e=moduleInstance.exports;
const enc=new TextEncoder(),dec=new TextDecoder();
let peak=0,maxDelta=0,prior=0;
function measure(label) {
  const pages=e.memory.buffer.byteLength/65536;
  if (pages>peak) peak=pages;
  maxDelta=Math.max(maxDelta,pages-prior);
  prior=pages;
  return {label,pages,peak};
}
function result(ptrAndLen) {
  const p=Number(BigInt.asUintN(64,ptrAndLen)>>32n),n=Number(BigInt.asUintN(64,ptrAndLen)&0xffffffffn);
  if (!p || !n) throw new Error("empty module result");
  const s=dec.decode(new Uint8Array(e.memory.buffer,p,n));
  e.fv_free(p,n);return JSON.parse(s);
}
function invoke(f,json) {
  const input=enc.encode(json),p=e.fv_alloc(input.length);
  if(!p)throw new Error("guest input allocation failed");
  new Uint8Array(e.memory.buffer,p,input.length).set(input);
  const x=f(p,input.length);
  e.fv_free(p,input.length);
  return result(x);
}
e._initialize();
console.log(measure("load"));
const catalog=fs.readFileSync(caps,"utf8");
const supported=new Set(JSON.parse(catalog).capabilities.map(c=>c.name));
if(!invoke(e.fv_init,catalog).ok)throw new Error("capabilities");
console.log(measure("init"));
const rows=result(e.fv_selftest()).cases;
console.log(measure("selftest-list"));
let warmed=0,skipped=0,firstRequest,firstAnswer;
for (const row of rows) {
  const expect=row.expect || {};
  const steps=[...(expect.steps || []),...(expect.options || []).flatMap(o=>o.steps || [])];
  if(steps.some(s=>!supported.has(s.capability))) {
    if(row.must)throw new Error("a required startup case uses unavailable capabilities");
    skipped++;continue;
  }
  const input=JSON.stringify(row.request),answer=invoke(e.fv_understand,input);
  if(!warmed) {firstRequest=input;firstAnswer=JSON.stringify(answer);}
  warmed++;
  measure("selftest");
}
if (!warmed || JSON.stringify(invoke(e.fv_understand,firstRequest))!==firstAnswer)
  throw new Error("startup witness changed after the remaining tests");
const warm=measure("warmed: "+warmed+" ("+skipped+" unavailable)");
console.log(warm);
let n=0,faults=0;
for (const line of fs.readFileSync(requests,"utf8").split("\n")) {
  if(!line.trim())continue;
  const id=JSON.parse(line).id;
  ++n;
  try {
    const out=invoke(e.fv_understand,line);
    if(out.id!==id)throw new Error("reply ID mismatch");
    const s=measure(id);
    if(n%512===0)console.log(n,s);
  } catch(error) {
    ++faults;console.log("fault",n,id,error.toString(),measure(id));break;
  }
}
const growth=peak-warm.pages;
console.log("finished",{decisions:n,faults,maxDelta,prior,peak,afterWarmGrowth:growth});
if (faults || peak>maxPages || growth>maxGrowth) process.exitCode=1;
