#!/usr/bin/env python3
"""The voice list: one row per UGen. Generates ugens/src/voices.h (the C++ list), ugens/classes/Slagverk.sc and
lib/voices.lua (names and P1-P8 slots for the Lua library).
Run after editing: python3 tools/voices.py

Params are in the Rack module's own order with its defaults (configParam in ugens/dsp). `vel` = the module has a
velocity input (the 909s: accent = drive + velocity - 1). `ref` = (renderer, voice id) for the DSP-direct null test."""
import json, os

K = 0.5
V808 = [
    # name, C++ module, params [(name, default)], ref
    ("SlagBd808", "ag808::BdModule", [("decay", K), ("tone", K), ("click", K), ("sweep", K), ("drive", K), ("transpose", 0)], 0),
    ("SlagSd808", "ag808::SdModule", [("decay", K), ("tone", K), ("snappy", K), ("sweep", K), ("transpose", 0)], 1),
    ("SlagTom808", "ag808::TomModule", [("tuning", K), ("decay", K), ("drum", 1), ("sweep", K), ("attack", K), ("transpose", 0)], 2),
    ("SlagRim808", "ag808::RimModule", [("decay", K), ("tone", K), ("drive", K), ("transpose", 0)], 3),
    ("SlagCl808", "ag808::ClModule", [("decay", K), ("tone", K), ("transpose", 0)], 4),
    ("SlagClap808", "ag808::ClapModule", [("decay", K), ("tone", K), ("spread", K), ("transpose", 0)], 5),
    ("SlagMa808", "ag808::MaModule", [("decay", K), ("tone", K), ("transpose", 0)], 6),
    ("SlagCb808", "ag808::CbModule", [("decay", K), ("tone", K), ("snap", K), ("transpose", 0)], 7),
    ("SlagCy808", "ag808::CyModule", [("decay", K), ("tone", K), ("snap", K), ("transpose", 0)], 8),
    ("SlagOh808", "ag808::OhModule", [("decay", K), ("tone", K), ("snap", K), ("transpose", 0)], 9),
    ("SlagCh808", "ag808::ChModule", [("decay", K), ("tone", K), ("snap", K), ("transpose", 0)], 10),
]
V909 = [
    ("SlagBd909", "agbd909::Bd909", [("tune", K), ("attack", K), ("decay", K), ("drive", 1), ("snap", 0.0005), ("transpose", 0)], None),
    ("SlagSd909", "ag909::Sd909", [("tune", K), ("tone", K), ("snappy", K), ("decay", K), ("sweep", K), ("transpose", 0), ("drive", 1)], None),
    ("SlagTom909", "ag909::Tom909", [("tune", K), ("decay", K), ("drum", 1), ("sweep", K), ("attack", K), ("transpose", 0), ("drive", 1)], None),
    ("SlagRim909", "ag909::Rim909", [("decay", K), ("tone", K), ("click", K), ("transpose", 0), ("drive", 1)], None),
    ("SlagClap909", "ag909::Clap909", [("decay", K), ("tone", K), ("spread", K), ("transpose", 0), ("drive", 1)], None),
    ("SlagCh909", "agcym909::Ch909", [("decay", K), ("transpose", 0), ("drive", 1)], 0),
    ("SlagOh909", "agcym909::Oh909", [("decay", K), ("transpose", 0), ("drive", 1)], 1),
    ("SlagCrash909", "agcym909::Crash909", [("tune", K), ("transpose", 0), ("drive", 1)], 2),
    ("SlagRide909", "agcym909::Ride909", [("tune", K), ("transpose", 0), ("drive", 1)], 3),
]

# Display names and engine knob slots P1-P8 (docs/design.md: 1 Decay, 2 Tone, 3 Snap/Click, 4 Sweep, 5 Drive, 6-8 the
# engine's own; a missing role leaves the slot empty). slot: (module param, label, kind). Kinds: pct (0-1), drive3 and
# drive2 (909 accent at full velocity, 0-2: v1-v3 or v1-v2 as sampled), ms (the 909 BD's Snap, 0-1 ms, module in s),
# drum808 / drum909 (the Drum switch). Transpose (Tune) and Tape are shared controls, not slots.
D, T = ("decay", "Decay", "pct"), ("tone", "Tone", "pct")
SN = ("snap", "Snap", "pct")
DR3, DR2 = ("drive", "Drive", "drive3"), ("drive", "Drive", "drive2")
UI = {
    "SlagBd808": ("808 BD", {1: D, 2: T, 3: ("click", "Click", "pct"), 4: ("sweep", "Sweep", "pct"), 5: ("drive", "Drive", "pct")}),
    "SlagSd808": ("808 SD", {1: D, 2: T, 3: ("snappy", "Snappy", "pct"), 4: ("sweep", "Sweep", "pct")}),
    "SlagTom808": ("808 Tom", {1: D, 3: ("attack", "Attack", "pct"), 4: ("sweep", "Sweep", "pct"), 6: ("tuning", "Tuning", "pct"), 7: ("drum", "Drum", "drum808")}),
    "SlagRim808": ("808 Rim", {1: D, 2: T, 5: ("drive", "Drive", "pct")}),
    "SlagCl808": ("808 Claves", {1: D, 2: T}),
    "SlagClap808": ("808 Clap", {1: D, 2: T, 3: ("spread", "Spread", "pct")}),
    "SlagMa808": ("808 Maracas", {1: D, 2: T}),
    "SlagCb808": ("808 Cowbell", {1: D, 2: T, 3: SN}),
    "SlagCy808": ("808 Cymbal", {1: D, 2: T, 3: SN}),
    "SlagOh808": ("808 OH", {1: D, 2: T, 3: SN}),
    "SlagCh808": ("808 CH", {1: D, 2: T, 3: SN}),
    "SlagBd909": ("909 BD", {1: D, 3: ("attack", "Attack", "pct"), 4: ("tune", "Sweep", "pct"), 5: DR3, 6: ("snap", "Snap", "ms")}),
    "SlagSd909": ("909 SD", {1: D, 2: T, 3: ("snappy", "Snappy", "pct"), 4: ("sweep", "Sweep", "pct"), 5: DR3, 6: ("tune", "Pitch", "pct")}),
    "SlagTom909": ("909 Tom", {1: D, 3: ("attack", "Attack", "pct"), 4: ("sweep", "Sweep", "pct"), 5: DR3, 6: ("tune", "Pitch", "pct"), 7: ("drum", "Drum", "drum909")}),
    "SlagRim909": ("909 Rim", {1: D, 2: T, 3: ("click", "Click", "pct"), 5: DR3}),
    "SlagClap909": ("909 Clap", {1: D, 2: T, 3: ("spread", "Spread", "pct"), 5: DR3}),
    "SlagCh909": ("909 CH", {1: D, 5: DR2}),
    "SlagOh909": ("909 OH", {1: D, 5: DR2}),
    "SlagCrash909": ("909 Crash", {5: DR2, 6: ("tune", "Pitch", "pct")}),
    "SlagRide909": ("909 Ride", {5: DR2, 6: ("tune", "Pitch", "pct")}),
}
# Levels, from Audiogrid's Drum Machine (gain version 2, #1482; used with the author's permission, 2026-11-27): the voice
# gain per unit of Level = trim x make-up, and the default Level that puts the engine's default full-velocity hit at
# its voice type's loudness target (loudest momentary LUFS). AG: (Audiogrid engine id, voice type for the target).
# The 808 toms' engine is tom-808 for Drum 0-2 and conga-808 for 3-5 (gain_conga).
AG = {
    "SlagBd808": ("bd-808", "kick"), "SlagSd808": ("sd-808", "snare"), "SlagTom808": ("tom-808", "ltom"),
    "SlagRim808": ("rs-808", "rim"), "SlagCl808": ("cl-808", "rim"), "SlagClap808": ("cp-808", "clap"),
    "SlagMa808": ("ma-808", "rim"), "SlagCb808": ("cb-808", "rim"), "SlagCy808": ("cy-808", "cymbal"),
    "SlagOh808": ("oh-808", "ohat"), "SlagCh808": ("ch-808", "chat"),
    "SlagBd909": ("kick-909", "kick"), "SlagSd909": ("snare-909", "snare"), "SlagTom909": ("tom-909", "ltom"),
    "SlagRim909": ("rim-909", "rim"), "SlagClap909": ("clap-909", "clap"), "SlagCh909": ("ch-909", "chat"),
    "SlagOh909": ("oh-909", "ohat"), "SlagCrash909": ("crash-909", "cymbal"), "SlagRide909": ("ride-909", "cymbal"),
}
TARGET = {"kick": -16.5, "snare": -17.5, "clap": -18.5, "chat": -26, "ohat": -21, "ltom": -19.5, "rim": -21, "cymbal": -22}
TRIM = {"kick-909": 0.58, "snare-909": 0.63, "tom-909": 0.7, "rim-909": 0.58, "bd-808": 0.72, "sd-808": 1.17,
        "tom-808": 0.74, "conga-808": 0.85, "rs-808": 0.8, "cp-808": 1.34, "cb-808": 0.51, "cy-808": 0.87,
        "oh-808": 0.35, "ch-808": 0.55, "ch-909": 0.65, "oh-909": 0.47, "crash-909": 0.66, "ride-909": 0.79}
MAKEUP = {"snare-909": 1.48, "rim-909": 1.84, "clap-909": 1.22, "bd-808": 1.35, "sd-808": 1.31, "tom-808": 1.12,
          "rs-808": 1.76, "cl-808": 1.23, "cp-808": 1.07, "cb-808": 1.61, "oh-808": 1.26, "oh-909": 1.34}
LOUD = {"kick-909": -15.6, "snare-909": -20.0, "tom-909": -17.8, "rim-909": -25.4, "clap-909": -19.3, "bd-808": -18.2,
        "sd-808": -20.3, "tom-808": -19.6, "conga-808": -17.8, "rs-808": -25.0, "cl-808": -21.9, "cp-808": -20.7,
        "ma-808": -19.6, "cb-808": -24.2, "cy-808": -15.1, "oh-808": -22.1, "ch-808": -23.2, "ch-909": -22.9,
        "oh-909": -22.6, "crash-909": -13.6, "ride-909": -14.9}

def gain(ag): return TRIM.get(ag, 1) * MAKEUP.get(ag, 1)

def default_level(ag, voice):
    """Audiogrid's drumEngineDefaultLevel(voice, engine, 2)."""
    need = 10 ** ((TARGET[voice] - LOUD[ag]) / 20) * min(1, TRIM.get(ag, 1))
    return round(min(1, need / gain(ag)) * 100) / 100

# Short names for the step grid (at most 3 characters).
SHORT = {"SlagBd808": "BD", "SlagSd808": "SD", "SlagTom808": "TOM", "SlagRim808": "RIM", "SlagCl808": "CL",
         "SlagClap808": "CP", "SlagMa808": "MA", "SlagCb808": "CB", "SlagCy808": "CY", "SlagOh808": "OH",
         "SlagCh808": "CH", "SlagBd909": "BD", "SlagSd909": "SD", "SlagTom909": "TOM", "SlagRim909": "RIM",
         "SlagClap909": "CP", "SlagCh909": "CH", "SlagOh909": "OH", "SlagCrash909": "CR", "SlagRide909": "RD"}

KIND = {"pct": (0, 1), "drive3": (0, 2), "drive2": (0, 2), "ms": (0, 1), "drum808": (0, 5), "drum909": (0, 2)}

def lua(r):
    names = [p for p, _ in r["params"]]
    label, slots = UI[r["name"]]
    sl = []
    for n in range(1, 9):
        if n not in slots:
            continue
        key, lab, kind = slots[n]
        d = dict(r["params"])[key] * (1000 if kind == "ms" else 1)
        lo, hi = KIND[kind]
        sl.append(f"[{n}] = {{ key = \"{key}\", p = {names.index(key) + 1}, label = \"{lab}\", kind = \"{kind}\", min = {lo}, max = {hi}, default = {fmt(d)} }}")
    ag, voice = AG[r["name"]]
    lv = f"gain = {round(gain(ag), 4)}, level = {default_level(ag, voice)}"
    if r["name"] == "SlagTom808":
        lv += f", gain_conga = {round(gain('conga-808'), 4)}"
    return (f"  {r['name']} = {{ label = \"{label}\", short = \"{SHORT[r['name']]}\", np = {len(names)}, vel = {'true' if r['vel'] else 'false'}, "
            f"tune = {names.index('transpose') + 1}, tape = {names.index('tape') + 1}, {lv},\n    slots = {{\n      " + ",\n      ".join(sl) + " } }")

def rows():
    for n, cpp, ps, ref in V808:
        yield dict(name=n, cpp=cpp, params=ps + [("tape", 0)], vel=False, ref=["render808", ref])
    for n, cpp, ps, ref in V909:
        yield dict(name=n, cpp=cpp, params=ps + [("tape", 0)], vel=True, ref=["rendercym", ref] if ref is not None else None)

def fmt(v): return repr(float(v)).rstrip("0").rstrip(".") if v else "0"

def main():
    root = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
    R = list(rows())
    h = ["// Generated by tools/voices.py. Do not edit.", "// X(UGen name, Rack module, number of params, has velocity)", "#define SLAG_VOICES(X) \\"]
    h += [f"  X({r['name']}, {r['cpp']}, {len(r['params'])}, {'true' if r['vel'] else 'false'}) \\" for r in R]
    h += ["", ""]
    open(os.path.join(root, "ugens/src/voices.h"), "w").write("\n".join(h))
    sc = ["// Generated by tools/voices.py. Do not edit.",
          "// slagverk's drum voices. trig fires on a rise above 0 (a control-rate trig is converted with T2A).",
          "// Params are read when the trigger fires (tape: every block). Output peaks around 0.8 at the defaults.", ""]
    for r in R:
        args = ["trig = 0"] + (["vel = 1"] if r["vel"] else []) + [f"{p} = {fmt(d)}" for p, d in r["params"]]
        names = ["trig"] + (["vel"] if r["vel"] else []) + [p for p, _ in r["params"]]
        sc += [f"{r['name']} : UGen {{",
               f"\t*ar {{ |{', '.join(args)}|",
               "\t\tif(trig.rate != \\audio) { trig = T2A.ar(trig) };",
               f"\t\t^this.multiNew('audio', {', '.join(names)})",
               "\t}", "}", ""]
    # The voice list for the engine: [UGen name, param defaults (module order, Tape last), has velocity].
    sc += ["SlagVoices {", "\t*list { ^[",
           ",\n".join(f"\t\t[\\{r['name']}, [{', '.join(fmt(d) for _, d in r['params'])}], {'true' if r['vel'] else 'false'}]" for r in R),
           "\t] }", "}", ""]
    open(os.path.join(root, "ugens/classes/Slagverk.sc"), "w").write("\n".join(sc))
    lu = ["-- Generated by tools/voices.py. Do not edit.",
          "-- Per UGen: display label, number of params (module order, Tape last), velocity input, the param numbers of Tune",
          "-- (transpose) and Tape, the voice gain per unit of Level and the default Level (Audiogrid's Drum Machine levels),",
          "-- and the engine knob slots P1-P8: module param key and number, label, kind, range, default.",
          "local V = {}", "", "V.list = { " + ", ".join(f'"{r["name"]}"' for r in R) + " }", "", "V.engines = {",
          ",\n".join(lua(r) for r in R), "}", "", "return V", ""]
    open(os.path.join(root, "lib/voices.lua"), "w").write("\n".join(lu))
    json.dump(R, open(os.path.join(root, "tools/voices.json"), "w"), indent=1)
    print(f"{len(R)} voices")

if __name__ == "__main__":
    main()
