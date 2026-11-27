# slagverk: notes for agents

slagverk is a norns drum machine: faithful 808/909 voices (SuperCollider UGens) plus, later, a sampler. It is played by its own step sequencer, by MIDI, or loaded by another script as a library, the way Timber is. lagom (`../lagom`, acadmyn/lagom) is the first host, see lagom#37.

**Authenticity is the point** (the user's words: "authenticity is key, just like in Audiogrid"). The voices are the author's own DSP from Audiogrid, run unchanged. Never re-create a voice from stock UGens, and never edit `ugens/dsp/` here.

## Status (2026-11-27)

- **Every product decision is in `docs/design.md`** (design round done 2026-11-27). Read it before changing behavior; don't re-ask settled questions.
- Done: all 20 voices as UGens (`SlagBd808` … `SlagRide909`, list in `README.md`), null-tested (slagverk#1 has the tables and CPU figures). The plugin is installed on the user's norns.
- **Build plan**: issues #2–#8, one step each (engine, library, standalone sequencer, voice page + MIDImix, MIDI in, grid, sampler). The lagom side is lagom#37. Not started: everything after the voices; LXR later.

## Decided (user, 2026-11-27; summary, details in `docs/design.md`)

- Separate repo/script. Hosts set `engine.name = "Slagverk"` and `include("slagverk/lib/...")`. A host must never ship its own copy of the engine or classes (SuperCollider fails on duplicate class names). lagom shows a `norns` port for drum tracks only when slagverk is installed, and stays MIDI-only otherwise.
- Standalone: **both** its own step sequencer and MIDI input.
- Voice model (from Audiogrid's Drum Machine): up to 8 voices per kit; each picks an engine (synth voice or sampler); shared Level, Tune, Pan, Choke (groups 0–4), Tape; engine knobs in slots P1–P8 by convention: 1 Decay, 2 Tone, 3 Snap/Click, 4 Sweep, 5 Drive, 6–8 engine-specific, with an empty slot rather than a different role. Velocity sets the level (and the accent on 909s: accent = drive + velocity − 1).
- Kits: one per drum track **in the host's set** (slots switch patterns, not sounds), plus named kit presets.
- v1 = the 808 and 909 sets + a sampler. LXR later (GPL firmware C at 44 140 Hz in 64-sample blocks, so it needs a resampler; ask before publishing it, see Privacy).
- Voice editing lives in slagverk's library (voice page into a host-supplied buffer + edit API), shared by the script and hosts. MIDImix, Elektron-style: top knob row = P1–P8, middle row = Level, Tune, Pan, Choke, Tape for the selected voice; faders and bottom row unchanged.
- Always Extended (no Authentic switch); x0x sequencer with an accent row; GM note map on channel 10; sampler from SC built-ins; timestamped hits + offset param; never touch system FX.
- The plugin is installed in `~/.local/share/SuperCollider/Extensions/slagverk/` (the user agreed). The script must later do this copy itself on first run and whenever the `.so` changes, then ask for SYSTEM › RESTART.
- License GPL-3.0. Third-party recordings in `cym909_rom.h` are attributed in `ugens/dsp/SOURCE.md`; keep that.

## How it works

- `ugens/dsp/`: Audiogrid's files, unchanged (`native/rack-host` at 87e83b55). Their Rack modules compile against `ugens/rack/rack.hpp` (a minimal Rack SDK stand-in: Module, params/inputs/outputs as fixed arrays, SchmittTrigger with Rack 2's UNINITIALIZED state, math::clamp).
- `ugens/src/driver.h` runs one module per sample: trigger → input 0 as 10 V, velocity → input 1 (909s), `process()`, output `/ 5.f` (exactly as Audiogrid's audio-out; `* 0.2f` rounds differently). The trigger is seeded LOW so a hit on sample 0 fires. Used by the UGens and by `tools/ref.cc`.
- `tools/voices.py` is the voice list (params in module order, defaults); it generates `ugens/src/voices.h`, `ugens/classes/Slagverk.sc` and `tools/voices.json`. UGen inputs: trig, (vel), params…, tape. A control-rate trig becomes `T2A.ar`.
- Build flags: `-O2 -ffp-contract=off -mcpu=cortex-a53 -mfpu=neon-fp-armv8 -mfloat-abi=hard`. No FMA, because WebAssembly (Audiogrid) never fuses, and fusing differed between the plugin and the tools.
- Nothing in a UGen constructor may allocate (SC builds units in the audio thread); shared tables are built in `PluginLoad` (`slag::warm()`).

## Workflow

1. `tools/deploy.sh` (rsync + build on the norns, ~25 s); `tools/deploy.sh --install` also installs the plugin and restarts the norns software. **A restart does not bring back the running script**: reload lagom afterwards (`python3 ../lagom/tools/repl.py -t 6 'norns.script.load("/home/we/dust/code/lagom/lagom.lua")'`, look for `lagom: init ok`). Changes to `.sc` classes also need a restart (sclang compiles at boot).
2. `python3 tools/nulltest.py [voice …]`: renders through the UGen (non-realtime scsynth, plugin loaded from the script folder via `ugenPluginsPath`, so no install is needed) and compares with `tools/bin/ref` on the norns (must be identical), `ref_mac` here, Audiogrid's fitting renderers, and **Audiogrid's WebAssembly build** (`tools/wasmref.mjs`, needs `../../tretiotre/audiogrid` or `$AUDIOGRID`). Build `tools/bin/ref_mac` first: `cd ugens && c++ -O2 -std=c++17 -ffp-contract=off -isysroot $SDK -isystem $SDK/usr/include/c++/v1 -Irack -o ../tools/bin/ref_mac ../tools/ref.cc` with `SDK=/Library/Developer/CommandLineTools/SDKs/MacOSX14.5.sdk` (the default CLT include path is broken; run through `bash -c`, since zsh doesn't word-split `$F`).
3. Commit and push after each step; the user approved pushing slagverk. End commit messages with the attribution lines from the system reminder. Give the user a "test by ear" checklist and wait for feedback, as in lagom.

## Facts (verified on the norns)

- Hardware, MIDI ports, USB quirks and the restart command: see `../lagom/CLAUDE.md` (never restart `norns-matron` alone; use `sudo systemctl stop "norns-*"; sudo systemctl start norns.target`).
- norns: armv7l, g++/cmake, scsynth 3.13, plugin headers in `/usr/local/include/SuperCollider/{plugin_interface,common}`.
- **scsynth does not load plugins from `~/dust`** (it runs without `-U`), but sclang does compile classes from `~/dust`.
- sclang REPL: `NORNS_PORT=5556 python3 tools/repl.py '…'` (maiden's `sclang -i maiden`; code must end with ESC, which repl.py adds). `s.sync` fails outside a Routine; use `fork { … }`. Matron REPL is the default port 5555.
- scsynth flushes denormals to zero; `tools/ref.cc` does too (`flushDenormals`).
- CPU per sounding voice (% of one Pi 4 core, Tape off): most 0.3–1.5, 909 BD 2.4, 909 toms 3.6, 909 SD 6.2.
- In Audiogrid the 909 BD is a Rack module only (`bd909.h`, no `AG909_NO_RACK`), which is why everything runs through the Rack stand-in.

## Privacy

Audiogrid (tretiotre/audiogrid) is **private**; slagverk and lagom are public. Publishing the 808/909 DSP was approved. Ask before publishing any other Audiogrid code (LXR, the Drum Machine's TS engine table, kits). Don't paste private paths or internals into public issues beyond what's needed.
