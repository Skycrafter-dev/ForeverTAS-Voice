#!/usr/bin/env python3
"""make-shims.py: regenerate the shim copies of app files from grammar/ (run after tools/import-grammar.sh).
Fails loudly when an original no longer has the text a shim replaces."""
import os
R = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
def read(p): return open(os.path.join(R, p), encoding="utf-8").read()
def write(p, s): open(os.path.join(R, p), "w", encoding="utf-8").write(s)
def replace_once(s, old, new, what):
    if s.count(old) != 1: raise SystemExit(f"make-shims: {what}: the original changed; update tools/make-shims.py")
    return s.replace(old, new)

# Unchanged copy, so its includes resolve to the shims next to it.
write("shim/input_timeline_time.h", "// Voice module shim: unchanged copy, so its includes resolve to the shims next to it.\n" + read("grammar/src/input_timeline_time.h"))

s = read("grammar/src/searches/option_settings_utils.h")
for kind, ctype, ret in (("ll", "long long", "std::int64_t"), ("ull", "unsigned long long", "std::uint64_t")):
    old = f'''    try {{
        std::size_t consumed = 0u;
        const {ctype} parsed = std::sto{kind}(value, &consumed, 10);
        if (consumed != value.size()) {{
            return std::nullopt;
        }}
        return static_cast<{ret}>(parsed);
    }} catch (...) {{
        return std::nullopt;
    }}'''
    new = f'''    {ctype} parsed = 0;  // digits only: from_chars fails exactly where sto{kind} throws (overflow)
    const auto r = std::from_chars(value.data(), value.data() + value.size(), parsed, 10);
    if (r.ec != std::errc() || r.ptr != value.data() + value.size()) {{
        return std::nullopt;
    }}
    return static_cast<{ret}>(parsed);'''
    s = replace_once(s, old, new, f"option_settings_utils sto{kind}")
s = replace_once(s, "#include <cstdint>\n", "#include <charconv>\n#include <cstdint>\n", "option_settings_utils include")
write("shim/searches/option_settings_utils.h", "// Voice module shim: the app header with the two exception-based number parsers\n// replaced by std::from_chars (same results: digits only, overflow -> nullopt).\n" + s)

s = read("grammar/src/mutations/input_event_formatter.cpp")
s = replace_once(s, '''                throw std::invalid_argument(
                        "analog input state is outside [-65536, 65536]");''',
                 '''                __builtin_trap();  // module build: formatting an invalid event is a fault (the grammar only parses)''', "formatter throw")
write("shim/mutations/input_event_formatter.cpp", "// Voice module shim: the app source with its one throw turned into a trap (no exceptions in the module).\n" + s)
print("shims regenerated")
