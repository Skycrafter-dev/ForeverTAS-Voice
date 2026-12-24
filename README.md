# ForeverTAS Voice: voice control for the TrackMania Forever TAS tool

<img src=".github/readme/banner.jpg" alt="ForeverTAS Voice: say 'set a box target 5 m in front of the car, 5 m by 2 m, oh and the car must be travelling upwards' and ForeverTAS sets up the search" width="100%">

[![License: MIT](https://img.shields.io/badge/license-MIT-141a22?style=flat-square)](LICENSE)
[![Website](https://img.shields.io/badge/website-forevertas--voice-141a22?style=flat-square)](https://skycrafter-dev.github.io/ForeverTAS-Voice/)
[![ForeverTAS](https://img.shields.io/badge/for-ForeverTAS-141a22?style=flat-square)](https://github.com/Skycrafter-dev/ForeverTAS)

ForeverTAS Voice is the voice control of [ForeverTAS](https://github.com/Skycrafter-dev/ForeverTAS),
the free TAS (tool-assisted speedrun) tool for TrackMania Nations Forever (TMNF)
and TrackMania United Forever (TMUF). Talk to ForeverTAS in your own words: jump in
the replay, set up a search target, change passes, compare runs. Speech recognition
and understanding run offline on your own PC, on Windows and Linux.

**Status:** in development. It arrives as a preview with ForeverTAS 0.5.0 and then
improves through its own updates, without waiting for new ForeverTAS versions.

## What it understands

- **Natural phrasing.** "go back two seconds", "rewind a bit" and "could you take me
  back to the start" all work; hesitations, fillers, restarts and corrections
  ("5 m, no, 6 m") are handled.
- **Several things in one sentence.** "set a box target 5 m in front of the car,
  5 m by 2 m, and set the timeframe to 6.3 s to 7 s, oh and the car must be
  travelling upwards" sets up the whole search, applied together as one Undo step.
- **Conditions in plain words.** "only if the car's y is higher than 87" becomes
  `car.position.y > 87`.
- **No guessing.** Unclear requests get a short question instead of an action;
  misheard numbers show the likely values to pick from; deleting always asks first.

## How it works

1. ForeverTAS turns speech into text on your processor, with the Moonshine Small
   model (downloaded once, about 142 MB, after you agree) and a small deterministic
   speech engine built for ForeverTAS. The same audio gives the same text on every PC.
2. This repository's module turns the text into a program of ForeverTAS actions, a
   question, or a refusal. It is a WebAssembly module: sandboxed, with no access to
   files or the network, and it can only propose actions.
3. ForeverTAS checks every step against what it can do (types, ranges,
   confirmations) before applying anything.

Commands are recipes over the actions ForeverTAS exposes, so a new module version can
understand new requests without a new ForeverTAS release. Every version is signed,
ForeverTAS runs the module's own test sentences before switching to it, and keeps the
previous version if anything fails. By default ForeverTAS uses the latest compatible
version; a picker lets you choose another one or roll back.

## Building

The module is built with clang 21 (wasm32-wasi target) and has no runtime dependencies:

```sh
tools/build-wasm.sh              # build/wasm/forevertas-voice.wasm (reproducible: the same sources give the same bytes)
tools/build-native-qtlite.sh     # the same code as a native command-line program, for tests
tools/build-native-qt.sh         # the same code against real Qt 6 (QT=<prefix>), the reference for the Qt-free layer
```

The understanding code is ForeverTAS's own voice grammar (`grammar/`), compiled without Qt on a small Qt-compatible
layer (`qtlite/`, over PCRE2 10.44). The interface between ForeverTAS and the module is in [INTERFACE.md](INTERFACE.md);
`selftest/cases.jsonl` holds the requests ForeverTAS checks before it uses a module. One that fails makes that ForeverTAS
refuse the module: `python3 tests/selftest_hosts.py build/wasm/forevertas-voice.wasm` checks them with the capabilities of
the published version.

## Links

- Website: https://skycrafter-dev.github.io/ForeverTAS-Voice/
- ForeverTAS: https://github.com/Skycrafter-dev/ForeverTAS
- ForeverValidator, the physics engine ForeverTAS runs on: https://github.com/Skycrafter-dev/ForeverValidator
- Discord: https://discord.gg/P6bhcpW6YB

Not affiliated with Nadeo or Ubisoft. MIT license.
