# slagverk

slagverk (Swedish for "percussion") is a drum machine for norns. Its voices are circuit-level models of classic analog drum machines (808 and 909 style), plus a sample player. Play it from its own step sequencer or from any MIDI sequencer or controller, or load it into another script; lagom uses it for its drum tracks.

**Status: early spike.** One voice (808 bass drum) runs as a SuperCollider UGen and is bit-identical to the reference renderer. See issue #1.

## Layout

- `ugens/dsp/`: the voices' DSP (C++, unchanged from upstream, see `SOURCE.md`)
- `ugens/src/`: the SuperCollider plugin wrappers
- `ugens/classes/`: the UGens' sclang classes
- `ugens/build.sh`: builds the plugin on the norns (`sh ugens/build.sh`)
- `tools/`: REPL client (`NORNS_PORT=5556` for sclang), reference renderer, non-realtime render for null tests

## License

GPL-3.0
