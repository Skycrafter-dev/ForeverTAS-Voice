#!/usr/bin/env python3
"""index-entry.py MODULE.wasm --url URL --min-app VERSION [--changelog TEXT] : the voice-index.json entry for a built
module (INTERFACE.md section 7): version, interface, requires and optional from the module's fv_info; sha256 and size of
the file; the self-test case count; built_from = this repository's commit (refused when the tree has local changes).
Prints the entry as JSON. Signing the index is a separate step (cc-release's voice-sign.py, Mikael's key)."""
import argparse, hashlib, json, os, subprocess, sys

R = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ap = argparse.ArgumentParser()
ap.add_argument("module")
ap.add_argument("--url", required=True)
ap.add_argument("--min-app", required=True)
ap.add_argument("--changelog")
a = ap.parse_args()

data = open(a.module, "rb").read()
run = lambda *args: subprocess.run(["node", os.path.join(R, "tools", "run-module.js"), a.module, *args],
                                   capture_output=True, text=True, check=True).stdout.strip()
info = json.loads(run("info"))
selftest = json.loads(run("selftest"))
dirty = subprocess.run(["git", "-C", R, "status", "--porcelain", "--", "grammar", "module", "qtlite", "shim", "wasm",
                        "selftest", "third_party"], capture_output=True, text=True, check=True).stdout.strip()
if dirty:
    sys.exit("index-entry: the module sources have local changes; commit them so built_from names the exact source")
commit = subprocess.run(["git", "-C", R, "rev-parse", "HEAD"], capture_output=True, text=True, check=True).stdout.strip()
entry = {
    "version": info["version"],
    "interface": info["interface"],
    "requires": info.get("requires", []),
    "optional": info.get("optional", []),
    "min_app": a.min_app,
    "sha256": hashlib.sha256(data).hexdigest(),
    "size": len(data),
    "url": a.url,
    "changelog": a.changelog or info.get("changelog", ""),
    "selftest": {"cases": len(selftest.get("cases", []))},
    "built_from": commit,
}
print(json.dumps(entry, indent=1, ensure_ascii=False))
