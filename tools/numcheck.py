#!/usr/bin/env python3
"""numcheck.py: numbers_ok(text, canonical) -> False when a number of the canonical is not said in the text
(digits or spoken words), a sign the label copied another example's values. Used to drop such rows."""
import re
UNITS = {w: i for i, w in enumerate("zero one two three four five six seven eight nine ten eleven twelve thirteen fourteen fifteen sixteen seventeen eighteen nineteen".split())}
UNITS.update({"too": 2, "nought": 0, "oh": 0})
TENS = {w: 10 * (i + 2) for i, w in enumerate("twenty thirty forty fifty sixty seventy eighty ninety".split())}
ORD = {"first": 1, "second": 2, "third": 3, "fourth": 4, "fifth": 5, "sixth": 6, "seventh": 7, "eighth": 8, "ninth": 9, "tenth": 10,
       "eleventh": 11, "twelfth": 12, "thirteenth": 13, "fourteenth": 14, "fifteenth": 15, "twentieth": 20}
def text_values(t):
    t = t.lower().replace("-", " ")
    vals = {float(x) for x in re.findall(r"\d+(?:\.\d+)?", t.replace(",", ""))}
    w = re.findall(r"[a-z]+", t)
    i = 0
    if "half" in w: vals |= {0.5}
    if "double" in w or "twice" in w: vals |= {2.0}
    if "triple" in w or "thrice" in w: vals |= {3.0}
    for m in re.finditer(r"(?:^|\s)(?:point|\.)\s*(\d+|[a-z]+)", t):
        x = m.group(1)
        if x.isdigit(): vals.add(float("0." + x))
        elif x in UNITS and UNITS[x] < 10: vals.add(UNITS[x] / 10)
    for m in re.finditer(r"(\d+(?:\.\d+)?)\s*(?:percent|%)", t): vals.add(float(m.group(1)) / 100)
    if "percent" in w:
        for x in list(vals): vals.add(x / 100)
    if "quarter" in w: vals |= {0.25}
    if "tenth" in w or "tenths" in w: vals |= {0.1}
    while i < len(w):
        if w[i] in ("hundred", "thousand") and (i == 0 or w[i - 1] in ("a", "one")):
            vals.add(100.0 if w[i] == "hundred" else 1000.0)
        if w[i] in ("tenths", "tenth") and i > 0 and w[i - 1] in UNITS: vals.add(UNITS[w[i - 1]] / 10)
        if w[i] == "half" and i >= 2 and w[i - 1] == "a" and w[i - 2] == "and":
            k = i - 3
            while k >= 0 and w[k] in ("second", "seconds", "minute", "minutes", "tick", "ticks", "meter", "meters", "metre", "metres", "m", "s"): k -= 1
            if k >= 0 and w[k] in ("a", "one"): vals.add(1.5)
            elif k >= 0 and w[k] in UNITS: vals.add(UNITS[w[k]] + 0.5)
        if w[i] in UNITS or w[i] in TENS or w[i] in ORD:
            v = 0; j = i
            while j < len(w) and (w[j] in UNITS or w[j] in TENS or w[j] in ("hundred", "thousand") or (w[j] == "and" and j > i and w[j - 1] in ("hundred", "thousand") and j + 1 < len(w) and (w[j + 1] in UNITS or w[j + 1] in TENS)) or (j == i and w[j] in ORD)):
                if w[j] in UNITS: v += UNITS[w[j]]
                elif w[j] in TENS: v += TENS[w[j]]
                elif w[j] in ORD: v += ORD[w[j]]
                elif w[j] == "hundred": v = max(v, 1) * 100
                elif w[j] == "thousand": v = max(v, 1) * 1000
                j += 1
            vals.add(float(v))
            if j + 1 < len(w) and w[j] == "point" and w[j + 1] in UNITS:
                frac = "".join(str(UNITS[x]) for x in w[j + 1:j + 4] if x in UNITS)
                vals.add(float(f"{v}.{frac}"))
            if j < len(w) and w[j] == "and" and j + 2 < len(w) and w[j + 1] == "a" and w[j + 2] == "half": vals.add(v + 0.5)
            i = j
        else:
            i += 1
    return vals
def numbers_ok(text, canonical):
    have = text_values(text)
    for x in re.findall(r"\d+(?:\.\d+)?", canonical):
        v = float(x)
        if v in (0.0, 1.0): continue  # "the start", "the top", "a second": often implied
        if not any(abs(v - h) < 1e-9 or abs(v - h * 1000) < 1e-6 or abs(v * 1000 - h) < 1e-6 for h in have): return False
    return True
if __name__ == "__main__":
    for t, c in [("delete inputs after 3 seconds", "delete all inputs after 5 seconds"), ("after half a second delete all inputs", "delete all inputs after 0.5 seconds"),
                 ("shift inputs after two point five seconds by one second", "shift inputs after 2.5 seconds by 1 seconds"), ("go to the third tab", "switch to tab 3"), ("press right at 0.80", "press right at 0.8")]:
        print(numbers_ok(t, c), t, "|", c)
