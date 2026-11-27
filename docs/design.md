# slagverk design

Every product decision, from the voices spike (#1) and the design round with the user (2026-11-27). Read this before changing behavior; don't re-ask what's settled here.

## Goal

A norns drum machine whose synth voices sound exactly like Audiogrid's (its own 808/909 DSP, run unchanged), plus a sampler. It works three ways:

1. **Standalone script**, played by its own x0x step sequencer.
2. **Standalone, from MIDI**: any keyboard, pads or external sequencer.
3. **As a library** in another script (lagom first), the way Timber is used: the host sets `engine.name = "Slagverk"` and `include("slagverk/lib/...")`. A host never ships its own copy of the engine or the classes (duplicate class names break SuperCollider).

## Kits and voices

- A **kit** has 8 voices. Each voice picks an **engine**: one of the 20 synth voices (`SlagBd808` … `SlagRide909`), `sampler`, or `off` (no synth, no CPU).
- **Shared controls per voice**: Level, Tune, Pan, Choke (groups 0–4, 0 = none), Tape. Tune moves the voice's `transpose` (semitones); Tape is the voice's own Tape param (GoldBaby's Ampex passes: 0 = off, 0.5 = tape, 1 = saturated). Voices without Tape (the sampler) leave that control empty.
- **Engine knobs** in slots P1–P8 by convention: 1 Decay, 2 Tone, 3 Snap/Click, 4 Sweep, 5 Drive, 6–8 engine-specific. A voice that lacks a role leaves the slot empty rather than putting something else there. The circuit's own tuning knobs (808 tom `tuning`, 909 `tune`) go in 6–8. The slot table per voice follows Audiogrid's Drum Machine engine table (roles only; the table itself is private, see `CLAUDE.md` › Privacy).
- **Always Extended**: unlike Audiogrid there is no Authentic/Extended switch. Every knob always works; the defaults sit where Audiogrid's Authentic mode plays (Drive 1, Tape off, knobs the original lacks at 50%).
- **Velocity** sets the level linearly. On the 909s it also drives the accent, inside the DSP (accent = drive + velocity − 1).
- **Monophonic voices**: each voice is one persistent synth, retriggered by its trigger input, so retrigger behavior is the original module's. Only voices whose engine isn't `off` exist on the server.
- **Choke**: a hit silences the other voices in the same group of the same kit with a ~15 ms fade (as Audiogrid's VCA).
- **Default kit** (808, GM order): BD, SD, CH, OH, clap, low tom, cymbal, cowbell. A 909 kit preset (BD, SD, CH, OH, clap, low tom, crash, ride) ships too.
- **Kit presets** are named files in `dust/data/slagverk/kits/`, shared by the standalone script and every host.
- **Kit level**: each kit has a master level on top of the voice levels.
- **Several kits at once**: the engine runs any number of kits (each host drum track on the internal output gets its own). A busy 808/909 kit costs about 10–20% of one core; the 909 snare alone is 6.2% per sounding voice.

## Sampler

- Built from SuperCollider's own UGens (BufRd/PlayBuf, filters, envelopes). The sample is the authentic part; the playback just has to be clean.
- One sample per voice (mono or stereo), chosen with the norns file browser from `dust/audio`. No velocity layers.
- Knobs: P1 Decay, P2 Tone (LP ↔ HP tilt), P3 Start (offset into the sample), P4 Sweep (pitch envelope), P5 Drive, P6 Reverse, P7 Bits/rate (lo-fi), P8 empty. Level, Tune, Pan and Choke as for every voice; no Tape.

## Standalone sequencer

- **Classic x0x**: 8 voice rows × up to 64 steps (16 per page). A step is **on or off**.
- **Accent row**: one shared row per pattern. Normal steps play velocity = 1 − accent amount (kit param, default 0.3 → 0.7); accented steps play 1.0. Like the 909's global ACCENT knob.
- **Patterns**: 16 per set, each with its own length (1–64), scale (1/16, 1/32, 1/8T, 1/16T) and swing (50–75%). All voices share the length. Patterns can be chained.
- **Clock**: the norns system clock (internal, MIDI, Link or crow, as set under PARAMS › CLOCK). No clock code of its own.
- **Storage**: patterns and the kit are saved in files paired with psets (as lagom's sets), with an autosave on exit restored at boot.
- **Controllers**:
  - norns keys and encoders (always): step editing on screen.
  - monome grid (optional): 16 × 8 = 8 voices × 16 steps, pages for longer patterns.
  - MIDImix (optional, PARAMS › midimix picks the port): faders = voice levels, master fader = kit level, MUTE = sequencer mute per voice, REC ARM = select the voice, top and middle knobs = voice editing (below), bottom knobs unused, BANK LEFT/RIGHT = previous/next pattern, SOLO + BANK RIGHT = play/stop. Knobs pick up (a knob moves its value only once it meets it, after every voice, engine or kit change); faders jump.
  - MIDI keyboard/pads: play voices live, and record into the pattern.

## MIDI input

- Note map per voice, **GM by default**: voices 1–8 = notes 36 38 42 46 39 45 49 51 (the same as lagom's lane defaults). Each voice's note is part of the kit (kit state, kit presets, a `note` param per voice) and can be learned. Velocity passes through.
- Channel param 1–16 or omni, **default 10**; device = any or a chosen port.

## Voice editing (in slagverk's library)

slagverk owns voice editing, so the standalone script and every host share one implementation:

- the kit and voice params;
- a **voice page** that draws into a 128 × 64 buffer the host passes in (lagom's framebuffer style: drawn in Lua, sent with one `screen.poke`);
- an **edit API**: select a voice, set shared control n / engine knob n from a 0–1 value, read names and formatted values (for pop-ups).

The page (`lib/voicepage.lua`, `S.Page`) is laid out in the MIDImix's 16 px columns: voice tabs, engine and note, P1–P8, then Level/Tune/Pan/Choke/Tape, then the focused control big. `page:knob(row, col, t)` takes an absolute knob with pickup; `page:popup(fb)` draws a lagom-style pop-up for the control touched last, for when the page isn't shown. The host maps its controller onto the API. With a MIDImix (Elektron-style): top knob row = P1–P8, middle row = Level, Tune, Pan, Choke, Tape for the selected voice; faders and the bottom row unchanged (in lagom they keep their track functions).

## Timing

- sclang plays each hit as a **timestamped bundle** with a small fixed delay, which removes the Lua → OSC → sclang jitter and makes hits sample-accurate.
- An **offset param** (ms, ±) lines the internal drums up with external MIDI gear. In a host, whichever path is earlier is the one delayed. Defaults are set after measuring latency and jitter on the norns (loopback against a MIDI synth).

## Output

- Stereo out through the norns engine output. slagverk **never touches** the system reverb, compressor or levels (SYSTEM › AUDIO).
- No separate outs, no slagverk-own reverb.

## Installing the plugin

scsynth on norns loads plugins only from its own folders, not from `~/dust`. The library (so any host too) checks at init whether `~/.local/share/SuperCollider/Extensions/slagverk/SlagverkUGens.so` is missing or differs from the one in the script folder; if so it copies it and asks for SYSTEM › RESTART. Only the `.so` is copied; the classes stay in the script folder. No system services or config, so it works on any norns.

## lagom integration (lagom#37)

- A drum track's port can be `norns` when slagverk is installed; lagom stays MIDI-only otherwise.
- **Lane note = voice note** (user, 2026-11-27; replaced "lane n = voice n"): every kit voice has a MIDI note (the same note map as MIDI input, GM by default by position: 36 38 42 46 39 45 49 51), stored in the kit. A lane plays the voice(s) whose note is the lane's note, as with a MIDI drum machine, so lane notes pick the voice. Several voices on one note layer.
- **One kit per drum track, stored in the lagom set** (slots switch patterns, not sounds). Kit presets load from the shared kit folder.
- Two or more drum tracks can each use the internal output, each with its own kit.
- lagom draws slagverk's voice page and forwards MIDImix knobs to the edit API (above).
