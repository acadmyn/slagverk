# slagverk: notes for agents

slagverk is a norns drum machine: faithful 808/909 voices (SuperCollider UGens) plus, later, a sampler. It is played by its own step sequencer, by MIDI, or loaded by another script as a library, the way Timber is. lagom (`../lagom`, acadmyn/lagom) is the first host, see lagom#37.

**Authenticity is the point** (the user's words: "authenticity is key, just like in Audiogrid"). The voices are the author's own DSP from Audiogrid, run unchanged. Never re-create a voice from stock UGens, and never edit `ugens/dsp/` here.

## Status (2026-11-27)

- **Every product decision is in `docs/design.md`** (design round done 2026-11-27). Read it before changing behavior; don't re-ask settled questions.
- Done: all 20 voices as UGens (`SlagBd808` … `SlagRide909`, list in `README.md`), null-tested (slagverk#1 has the tables and CPU figures). The plugin is installed on the user's norns.
- **Build plan**: issues #2–#8, one step each (engine, library, standalone sequencer, voice page + MIDImix, MIDI in, grid, sampler). The lagom side is lagom#37. LXR later.
- Step 1 (#2, engine + plugin check) done: 808 kit passed the ear test 2026-11-27.
- Step 2 (#3, Lua library) done, ear-tested 2026-11-27. Levels use Audiogrid's Drum Machine level tables (gain version 2: gain = trim × make-up, default Level from the loudness targets); the user approved publishing them 2026-11-27.
- Step 3 (#4, standalone sequencer) done, ear-tested 2026-11-27. Known issue #9 (808 OH + cymbal phase: per-voice metal banks; upstream fix, tretiotre/audiogrid#1801).
- lagom playback (lagom#37, lagom's `lib/drums.lua`) done and ear-tested 2026-11-27, before #5 at the user's request. Each kit voice has a MIDI note (GM by position, in the kit state); a lagom drum lane on port `17: norns` plays the voice(s) with the lane's note (`kit:trig_note`), as with a MIDI drum machine (the user rejected "lane n = voice n"). Library API version `S.API` (lib/slagverk.lua) = 2; bump it when a change breaks hosts, and lagom's `Drums.API` with it. Also added in lagom at the user's request: per-lane velocity (`track` or fixed) and euclid `ghost vel` (velocity of hits drift added).
- #5 (voice page + MIDImix), slagverk side written 2026-11-27, waiting for the ear/eye test: `lib/fb.lua` (lagom's framebuffer drawing + 3x5 font, on a host's buffer), `lib/voicepage.lua` (`S.Page`, API 3), standalone VOICE page and `lib/midimix.lua`, `Seq.muted`. lagom side written 2026-11-28 (lagom eac96ce: VOICE page after TRACK, MIDImix top/middle knobs on that page), also waiting for the test. Still open after that: timing offset between slagverk hits (+10 ms bundle delay) and lagom's MIDI out; #6 MIDI in, #7 grid, #8 sampler; #9 808 metal phasing (upstream).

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
- `lib/Engine_Slagverk.sc`: kits (`SlagKit`, a Group in `context.xg` + one 2-channel audio bus per voice) of 8 persistent voice synths (`slag_<UGen>`, controls `p1`…`pn` in module order with Tape last, `vel`, `level`, `pan`, `klevel`). A hit = a `slag_trig` synth at the head of the kit group writing one impulse with OffsetOut (bus ch 0 = hit, height = velocity; ch 1 = choke), sent as a bundle `delay` (10 ms) ahead. The voice list comes from `SlagVoices.list` (generated into `Slagverk.sc` by `tools/voices.py`).
- `lib/slagverk.lua` is what hosts include (`S.check()`, `S.problem()`, `S.ready()`, `S.Kit`); include only it, since `lib/kit.lua` keeps the list of engine kit ids in use. `lib/kit.lua`: a kit owns its state (`kit:state()` / `load_state`, engine knobs in real units keyed by module param) and mirrors it to the engine; params are optional (`kit:add_params()`, P1–P8 params hold 0–1 slot positions and are renamed/hidden per engine; `from_param` stops write-back so a rounding switch like Drum can still be moved by encoder). Changing a voice's engine resets its knobs and Level to that engine's defaults (other shared controls stay). Engine knobs are set with `kit:set_k(v, key)`, shared controls with `kit:set(v, key)`: keep them apart, since the 909 BD/SD/crash/ride have a module param named `tune` (that collision was the "Sweep/Pitch do nothing" bug). The engine gets Level × the engine's gain (`voices.lua` `gain`, `gain_conga` for the 808 toms on Drum 3–5); params and the API show the plain Level. The slot table lives in `tools/voices.py` (`UI`), generated into `lib/voices.lua`; it follows Audiogrid's roles, except the 909 toms, whose Drive and Tape follow the convention (P5, shared Tape) instead of Audiogrid's P2/P5. The toms have no Auto drum (it followed Audiogrid's key); Drum is a plain switch.
- Voice page: `lib/voicepage.lua` draws rows 8-63 of a host's 128×64 level buffer (`lib/fb.lua`); the host keeps rows 0-7 for its header and pokes the region. Controls 1 engine, 2 note, 3-10 P1-P8, 11-15 shared. Pickup state resets whenever `kit.rev` (bumped by `set_engine`, so also by `load_state`) or the selected voice changes. `kit.hit_at[v]` is the hit flash.
- Standalone only (hosts don't include these): `lib/midimix.lua`, `lib/seq.lua` (16 patterns × 9 rows incl. accent × 64 steps, length/scale/swing/`next` chaining; one loop at 96 PPQN on `clock.sync`, lagom's jump detection; a step is due at its grid tick + swing on odd steps; a pattern chosen while playing waits for the end; `clock.transport.start/stop` followed), `lib/store.lua` (`.set` next to each `.pset`; `autosave.set` = patterns + params, restored in param order so engines come before knobs), `lib/ui.lua` (pages STEPS / PATTERN / VOICE). `include` runs a file anew, so modules get shared state passed in (`Store.init(Seq, …)`), never by including each other.
- Screenshots for checking the UI: `screen.export_screenshot("x")` writes `dust/data/<script>/x.png`.
- `lib/plugin.lua`: `P.check()` at a script's top level copies the `.so` when missing/changed and reports whether the engine can load (`P.problem` = "restart" / "no plugin"). The built `ugens/bin/SlagverkUGens.so` is committed (users install from git); `tools/deploy.sh` fetches it back after building.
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
- **Engine timing** (measured, `tools/probe.scd`, 100 hits at 125 ms on `clock.sync`): without a timestamp hits snap to JACK's 128-sample period (2.67 ms), std ~1.1 ms, worst ±3 ms. Bundles below ~8 ms ahead arrive late (scsynth logs `late`) and snap the same way; at 10 ms none are late, std ~0.5 ms, worst ±1.3 ms (what's left is the Lua clock and transport).
- **Engine CPU** (scsynth avgCPU): no kit 4.7%, an idle 8-voice kit +2.2%, all 8 voices hit at 8 Hz: 808 kit +10%, 909 kit +12%.
- UGen quirks: `FreeSelf.kr(1)` never fires (it starts from its input); `Impulse.ar(0)` is one sample of 1.
- **After a norns restart, wait for sclang before loading a script.** A load sent too early is lost and leaves `engine.is_loading` stuck at true, so every later load silently skips init. Fix: `rawset(engine, "is_loading", false)`, then load again.
- scsynth flushes denormals to zero; `tools/ref.cc` does too (`flushDenormals`).
- CPU per sounding voice (% of one Pi 4 core, Tape off): most 0.3–1.5, 909 BD 2.4, 909 toms 3.6, 909 SD 6.2.
- In Audiogrid the 909 BD is a Rack module only (`bd909.h`, no `AG909_NO_RACK`), which is why everything runs through the Rack stand-in.

## Privacy

Audiogrid (tretiotre/audiogrid) is **private**; slagverk and lagom are public. Publishing the 808/909 DSP was approved. Ask before publishing any other Audiogrid code (LXR, the Drum Machine's TS engine table, kits). Don't paste private paths or internals into public issues beyond what's needed.
