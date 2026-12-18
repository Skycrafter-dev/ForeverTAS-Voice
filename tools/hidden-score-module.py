#!/usr/bin/env python3
"""hidden-score-module.py MODULE.wasm CAPABILITIES.json HIDDEN_DIR [MODE]: score a held-out set through the module
(tools/run-module.js, the host-like runner) and print ONLY counts as JSON; rows never leave the machine they are on.
Rows: {"id": family.action | "refuse" | "clarify" | "compound", "text", "canonical" | "canonicals" | "program"}.
A single is exact when the module's program equals its answer to the canonical text, abstain when the module does not
answer with a program, else wrong. A refuse/clarify row is wrong when the module answers with a program.
A compound row's expectation is built from its program (setup steps in the codec's form, commands from canonicals);
rows with steps given only in an older form are counted as skipped. MODE: typed (default) or speech (final, stable)."""
import re, json, sys, os, glob, subprocess, collections
mod, caps, hdir = sys.argv[1:4]; mode = sys.argv[4] if len(sys.argv) > 4 else "typed"
runner = os.path.join(os.path.dirname(os.path.abspath(__file__)), "run-module.js")
rows = [json.loads(l) for f in sorted(glob.glob(os.path.join(hdir, "*.jsonl"))) for l in open(f) if l.strip()]
def req(i, t):
    r = {"confidence": None, "context": {}, "context_revision": 0, "final": True, "id": f"h{i}", "interface": 1, "mode": mode,
         "native_final": mode == "speech", "preview_staged": False, "stable": mode == "speech", "transcript": t}
    return json.dumps(r, ensure_ascii=False)
def run(texts):
    p = subprocess.run(["node", runner, mod, caps], input="".join(req(i, t) + "\n" for i, t in enumerate(texts)),
                       capture_output=True, text=True, check=True)
    out = [json.loads(x) for x in p.stdout.splitlines()[1:]]
    assert len(out) == len(texts), (len(out), len(texts))
    return out
def num(v):
    return round(float(v), 6) if isinstance(v, (int, float)) and not isinstance(v, bool) else v
def _script_ms(tok):
    # the app's ParseScriptTime: [[h:]m:]s[.fff] -> milliseconds
    m = re.fullmatch(r"(\d+(?::\d+){0,2})(?:\.(\d{1,3}))?", tok)
    if not m: return None
    secs = 0
    for part in m.group(1).split(":"): secs = secs * 60 + int(part)
    return secs * 1000 + int((m.group(2) or "").ljust(3, "0") or 0)
def _script_arg(v):
    # an input-script line compared as the app parses it: "1.20 press left" == "1.2 press left"
    if not isinstance(v, str): return v
    m = re.fullmatch(r"\s*(\S+?)(?:-(\S+))?\s+(.+?)\s*", v)
    if not m: return v
    a = _script_ms(m.group(1)); b = _script_ms(m.group(2)) if m.group(2) else None
    if a is None or (m.group(2) and b is None): return v
    return f"{a}{'-' + str(b) if b is not None else ''} " + " ".join(m.group(3).lower().split())
def norm_step(s):
    a = {k: num(v) for k, v in s.get("args", {}).items()}
    if s["capability"] == "setup.condition":
        x = " ".join(str(a.get("expr", "")).lower().replace("&&", " and ").replace("||", " or ").split())
        # a condition of only ANDs (or only ORs) is the same whatever its order: compare its terms as a set
        for op in (" and ", " or "):
            other = " or " if op == " and " else " and "
            if op in x and other not in x: x = op.join(sorted(t.strip() for t in x.split(op)))
        a["expr"] = x
    if s["capability"].startswith("tas.") and "argument" in a: a["argument"] = _script_arg(a["argument"])
    return {"capability": s["capability"], "args": a}
def canon(steps):
    n = [norm_step(s) for s in steps]
    return json.dumps([x for x in n if x["capability"] != "setup.condition"] +
                      sorted({json.dumps(x, sort_keys=True) for x in n if x["capability"] == "setup.condition"}), sort_keys=True)  # the same condition twice is one
SETUP = {"target": "setup.box_target", "box_place": "setup.box_place", "box_size": "setup.box_size",
         "window": "setup.input_window", "condition": "setup.condition"}
canonical_texts = sorted({c for r in rows for c in ([r["canonical"]] if "canonical" in r else r.get("canonicals", []))} |
                         {s["canonical"] for r in rows for s in r.get("program", []) if s.get("step") == "command" and "canonical" in s})
canon_answer = dict(zip(canonical_texts, run(canonical_texts)))
def canon_steps(c):
    a = canon_answer[c]
    if a.get("kind") != "program": raise KeyError(c)
    return a["steps"]
def expect(r):
    if "program" in r:
        out = []
        for s in r["program"]:
            k = s.get("step")
            if k == "command":
                if "canonical" not in s or "route" in s: raise KeyError("old form")
                out += canon_steps(s["canonical"])
            elif k == "target": out.append({"capability": SETUP[k], "args": {}})
            elif k == "box_size":
                out.append({"capability": SETUP[k], "args": {x: s[x] for x in ("length_m", "width_m", "height_m") if s.get(x) is not None}})
            elif k == "window":
                out.append({"capability": SETUP[k], "args": {"from_ms": round(s["from_s"] * 1000), "to_ms": round(s["to_s"] * 1000)}})
            elif k in SETUP:
                out.append({"capability": SETUP[k], "args": {x: v for x, v in s.items() if x not in ("step", "kind")}})
            else: raise KeyError("unknown step")
        return out
    if "canonicals" in r: return [st for c in r["canonicals"] for st in canon_steps(c)]
    return canon_steps(r["canonical"])
# Why a single is wrong, as counts only: "label" when the row's own label disagrees with its text (a value or name
# of the label is not said, while the module's differing value is), "correction" when the text corrects itself
# (the label may hold either value), else "other". Only "other" is certainly the module's fault.
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
try:
    from numcheck import numbers_ok
except ImportError:
    numbers_ok = None
import re as _re
def _words(x): return set(_re.findall(r"[a-z0-9]+", str(x).lower()))
def wrong_kind(r, g, e):
    text = r["text"]; tw = _words(text)
    if numbers_ok and r.get("canonical") and not numbers_ok(text, r["canonical"]): return "label"
    ga = [st.get("args", {}).get("argument", "") for st in g.get("steps", [])]
    ea = [st.get("args", {}).get("argument", "") for st in e]
    for x, y in zip(ga, ea):
        if x != y and x and y and _words(x) <= tw and not _words(y) <= tw: return "label"
    cue = _re.search(r"[\u2014\u2013]\s*(?:no|sorry|actually|i mean|make that|or rather|wait)?\b|[,;.]\s*(?:no|sorry|actually|i mean|make that|or rather|wait)\b", text.lower())
    if cue:
        # The label kept the value said before the correction, the module the one after it.
        before, after = text.lower()[:cue.start()], text.lower()[cue.end():]
        from numcheck import text_values
        ev = set(); gv = set()
        for st in e: ev |= {float(v) for k, v in st.get("args", {}).items() if isinstance(v, (int, float)) and not isinstance(v, bool) and v}
        for st in g.get("steps", []): gv |= {float(v) for k, v in st.get("args", {}).items() if isinstance(v, (int, float)) and not isinstance(v, bool) and v}
        tb, ta = text_values(before), text_values(after)
        scaled = lambda vals, said: any(v in said or v / 1000 in said for v in vals)
        names_e = [st.get("args", {}).get("argument", "") for st in e]; names_g = [st.get("args", {}).get("argument", "") for st in g.get("steps", [])]
        name_first = any(x and y and x != y and _words(y) <= _words(before) and _words(x) <= _words(after) for x, y in zip(names_g, names_e))
        num_first = (ev - gv) and (gv - ev) and scaled(ev - gv, tb) and scaled(gv - ev, ta) and not scaled(ev - gv, ta)
        return "correction-label-first" if (name_first or num_first) else "correction"
    return "other"
S = collections.defaultdict(collections.Counter)
for r, g in zip(rows, run([r["text"] for r in rows])):
    single = r["id"] != "compound" and "canonicals" not in r and "program" not in r
    fam = r["id"].split(".")[0] if single else "PROGRAM"
    if r["id"] in ("refuse", "clarify"):
        S[r["id"]]["wrong" if g.get("kind") == "program" else "ok"] += 1; continue
    try: e = expect(r)
    except KeyError: S[fam]["skipped"] += 1; continue
    if r.get("expect") == "clarify_option":
        # said to someone else: exact = one confirm option carrying the labelled command; acting at once is wrong
        opts = g.get("options", []) if g.get("kind") == "clarify" else []
        res = ("exact" if len(opts) == 1 and canon(opts[0].get("steps", [])) == canon(e) else "wrong" if opts or g.get("kind") == "program" else "abstain")
    else:
        res = "abstain" if g.get("kind") != "program" else ("exact" if canon(g["steps"]) == canon(e) else "wrong")
    S[fam][res] += 1
    if single: S["ALL"][res] += 1
    if single and res == "wrong": S["WRONG_KIND"][wrong_kind(r, g, e)] += 1
print(json.dumps({k: dict(v) for k, v in S.items()}, sort_keys=True))
