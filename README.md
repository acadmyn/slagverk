# slagverk

slagverk (Swedish for "percussion") is a drum machine for norns. Its voices are circuit-level models of classic analog drum machines (808 and 909 style), plus a sample player. Play it from its own step sequencer or from any MIDI sequencer or controller, or load it into another script; lagom uses it for its drum tracks.

**Status: voices done, no script yet.** All 20 voices (11 × 808, 9 × 909) run as SuperCollider UGens. They are Audiogrid's own DSP code, unchanged, and the null test shows them bit-identical to Audiogrid's own build in 41 of 60 test renders, with the rest at -100 dB or lower (inaudible math-library rounding), except Tape's sub-bass, which differs by up to -62 dB. See issue #1.

| 808 | 909 |
|---|---|
| `SlagBd808` bass drum, `SlagSd808` snare, `SlagTom808` toms/congas, `SlagRim808` rim shot, `SlagCl808` claves, `SlagClap808` hand clap, `SlagMa808` maracas, `SlagCb808` cowbell, `SlagCy808` cymbal, `SlagOh808` / `SlagCh808` open/closed hat | `SlagBd909` bass drum, `SlagSd909` snare, `SlagTom909` toms, `SlagRim909` rim shot, `SlagClap909` hand clap, `SlagCh909` / `SlagOh909` closed/open hat, `SlagCrash909`, `SlagRide909` |

Every UGen takes a trigger first, then (909s) velocity, then its knobs in order, with Tape last; see `ugens/classes/Slagverk.sc`.

## Installing the UGens

scsynth on norns only loads plugins from its own folders, not from `~/dust`. Build on the norns, copy the plugin, then restart (SYSTEM › RESTART):

```
sh ugens/build.sh
mkdir -p ~/.local/share/SuperCollider/Extensions/slagverk
cp ugens/bin/SlagverkUGens.so ~/.local/share/SuperCollider/Extensions/slagverk/
```

The script will do this itself once it exists. Copy only the `.so`: the classes stay in `ugens/classes` (a second copy would be a duplicate class).

## Layout

- `ugens/dsp/`: the voices' DSP (C++, unchanged from upstream, see `SOURCE.md`)
- `ugens/rack/rack.hpp`: a stand-in for the bits of the VCV Rack SDK the voices' modules use
- `ugens/src/`: the SuperCollider plugin (`driver.h` runs a module per sample; `voices.h` is generated)
- `ugens/classes/Slagverk.sc`: the UGens' sclang classes (generated)
- `ugens/build.sh`: builds the plugin and the test tools on the norns
- `tools/voices.py`: the voice list; regenerates `voices.h`, `Slagverk.sc` and `voices.json`
- `tools/nulltest.py`: renders every voice through the UGen (non-realtime, on the norns) and compares it with the native reference, Audiogrid's fitting renderers and Audiogrid's WebAssembly build (`tools/wasmref.mjs`)
- `tools/repl.py`: REPL client for matron (default) or sclang (`NORNS_PORT=5556`)
- `tools/deploy.sh`: sync + build on the norns (`--install` also installs the plugin and restarts)

## License

GPL-3.0. The 909 hat and cymbal ROMs contain third-party recordings (MIT and CC BY 4.0); see `ugens/dsp/SOURCE.md`.
