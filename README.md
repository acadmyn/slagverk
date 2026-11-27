# slagverk

slagverk (Swedish for "percussion") is a drum machine for norns. Its voices are circuit-level models of classic analog drum machines (808 and 909 style), plus a sample player. Play it from its own step sequencer or from any MIDI sequencer or controller, or load it into another script; lagom uses it for its drum tracks.

**Status: voices, engine, Lua library and the step sequencer done** (voice page, MIDImix, MIDI input, grid and sampler to come). All 20 voices (11 × 808, 9 × 909) run as SuperCollider UGens. They are Audiogrid's own DSP code, unchanged, and the null test shows them bit-identical to Audiogrid's own build in 41 of 60 test renders, with the rest at -100 dB or lower (inaudible math-library rounding), except Tape's sub-bass, which differs by up to -62 dB. See issue #1.

| 808 | 909 |
|---|---|
| `SlagBd808` bass drum, `SlagSd808` snare, `SlagTom808` toms/congas, `SlagRim808` rim shot, `SlagCl808` claves, `SlagClap808` hand clap, `SlagMa808` maracas, `SlagCb808` cowbell, `SlagCy808` cymbal, `SlagOh808` / `SlagCh808` open/closed hat | `SlagBd909` bass drum, `SlagSd909` snare, `SlagTom909` toms, `SlagRim909` rim shot, `SlagClap909` hand clap, `SlagCh909` / `SlagOh909` closed/open hat, `SlagCrash909`, `SlagRide909` |

Every UGen takes a trigger first, then (909s) velocity, then its knobs in order, with Tape last; see `ugens/classes/Slagverk.sc`.

## Using it from another script

```lua
local Slagverk = include("slagverk/lib/slagverk")
if Slagverk.check() then engine.name = "Slagverk" end  -- top level: installs the plugin when needed

function init()
  if Slagverk.problem() then return end                -- "restart" (SYSTEM > RESTART) or "no plugin"
  kit = Slagverk.Kit.new{ prefix = "drums_", name = "drums", preset = "909" }
  kit:add_params()                                     -- optional: a PARAMS group for the kit
  kit:trig(1, 0.8)                                     -- voice 1-8, velocity 0-1
  kit:trig_note(42, 0.8)                               -- the voice(s) whose note is 42 (GM by default)
end
```

Never ship a copy of the engine or the classes in your own script (SuperCollider fails on duplicate class names). A kit's sound is `kit:state()` / `kit:load_state(t)`, so a host can store it in its own files; named kits live in `dust/data/slagverk/kits/` (`kit:save_preset(name)`, `kit:load_preset(name)`, built-ins `808` and `909`). The edit API works on the selected voice with 0–1 values: `kit:select(v)`, `kit:knob_label(n)` / `knob_text(n)` / `get_knob(n)` / `set_knob(n, x)` / `delta_knob(n, d)` for P1–P8, and the same `shared_*` calls for Level, Tune, Pan, Choke and Tape (n = 1–5). See `lib/kit.lua`.

## Installing the UGens by hand

scsynth on norns only loads plugins from its own folders, not from `~/dust`. Build on the norns, copy the plugin, then restart (SYSTEM › RESTART):

```
sh ugens/build.sh
mkdir -p ~/.local/share/SuperCollider/Extensions/slagverk
cp ugens/bin/SlagverkUGens.so ~/.local/share/SuperCollider/Extensions/slagverk/
```

The script (and any host, through `Slagverk.check()`) does this itself. Copy only the `.so`: the classes stay in `ugens/classes` (a second copy would be a duplicate class).

## Layout

- `ugens/dsp/`: the voices' DSP (C++, unchanged from upstream, see `SOURCE.md`)
- `ugens/rack/rack.hpp`: a stand-in for the bits of the VCV Rack SDK the voices' modules use
- `ugens/src/`: the SuperCollider plugin (`driver.h` runs a module per sample; `voices.h` is generated)
- `ugens/classes/Slagverk.sc`: the UGens' sclang classes (generated)
- `ugens/build.sh`: builds the plugin and the test tools on the norns
- `lib/Engine_Slagverk.sc`: the norns engine (kits, timestamped hits, choke)
- `lib/slagverk.lua`: the library hosts include; `lib/kit.lua` (kits, params, presets, edit API), `lib/plugin.lua` (plugin install check), `lib/voices.lua` (names and P1–P8 slots, generated)
- `slagverk.lua`, `lib/seq.lua`, `lib/store.lua`, `lib/ui.lua`: the standalone script (x0x sequencer, files, screen)
- `tools/voices.py`: the voice list and slot table; regenerates `voices.h`, `Slagverk.sc`, `lib/voices.lua` and `voices.json`
- `tools/nulltest.py`: renders every voice through the UGen (non-realtime, on the norns) and compares it with the native reference, Audiogrid's fitting renderers and Audiogrid's WebAssembly build (`tools/wasmref.mjs`)
- `tools/repl.py`: REPL client for matron (default) or sclang (`NORNS_PORT=5556`)
- `tools/deploy.sh`: sync + build on the norns (`--install` also installs the plugin and restarts)

## License

GPL-3.0. The 909 hat and cymbal ROMs contain third-party recordings (MIT and CC BY 4.0); see `ugens/dsp/SOURCE.md`.
