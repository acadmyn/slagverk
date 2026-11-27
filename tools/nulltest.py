#!/usr/bin/env python3
"""Null test for every voice: renders one hit through the UGen (non-realtime scsynth on the norns) and compares it with
  - ref (tools/ref.cc: the same Rack module through the same driver, natively) on the norns: must be identical;
  - ref on this computer (another compiler and libm): differences at rounding level;
  - Audiogrid's DSP-direct renderers (render808, rendercym) on the norns where they exist (no Tape).
Needs: the plugin and tools built on the norns (sh ugens/build.sh), tools/bin/ref_mac here, numpy.
Usage: python3 tools/nulltest.py [voice ...]"""
import json, os, struct, subprocess, sys, time
import numpy as np

HOST = os.environ.get("NORNS_SSH", "we@norns.tretiotre.local")
D = os.path.dirname(os.path.abspath(__file__))
REMOTE = "/home/we/dust/code/slagverk"
TMP = "/tmp/slagnull"
SR, SECS = 48000, 3

def varied(r):
    out = []
    for i, (p, d) in enumerate(r["params"]):
        if p == "transpose": v = -3
        elif p == "drum": v = 2
        elif p == "drive": v = 1.4 if r["vel"] else 0.7
        elif p == "snap": v = 0.0008
        elif p == "tape": v = 0
        else: v = [0.8, 0.2, 0.7, 0.3, 0.9, 0.1][i % 6]
        out.append(v)
    return out

def cases(r):
    dflt = [d for _, d in r["params"]]
    b = varied(r)
    c = b[:-1] + [0.6]
    vel = 1.0
    return [("default", 1.0, dflt), ("varied", 0.7 if r["vel"] else 1.0, b), ("tape", 0.7 if r["vel"] else 1.0, c)]

def direct_cmd(r, vel, p):
    """Audiogrid's own renderer for this voice, or None. Only without Tape (it isn't part of those renderers)."""
    if not r["ref"] or p[-1] != 0: return None
    tool, vid = r["ref"]
    if tool == "render808":
        return f"{REMOTE}/tools/bin/render808 {vid} {SR} {SECS} " + " ".join(map(str, p[:-1]))
    if tool == "rendercym":
        knob, tr, drive = p[0], p[1], p[2]
        return f"{REMOTE}/tools/bin/rendercym {vid} {SR} {SECS} {knob} {tr} {drive + vel - 1}"

def sh(cmd): return subprocess.run(["ssh", HOST, cmd], check=True, capture_output=True, text=True).stdout

def wav(path):
    d = open(path, "rb").read()
    i = d.find(b"data"); n = struct.unpack("<I", d[i + 4:i + 8])[0]
    return np.frombuffer(d[i + 8:i + 8 + n], dtype="<f4")

def aligned(u, w, lo=60, hi=72):
    """w shifted by the offset (lo..hi samples) where it best matches u."""
    n = len(u)
    best = min(range(lo, hi), key=lambda s: np.max(np.abs(u[:n - 200] - w[s:s + n - 200])))
    return w[best:best + n], best

def cmp(a, b):
    n = min(len(a), len(b)); a = a[:n].astype(np.float64); b = b[:n].astype(np.float64)
    pk = np.max(np.abs(b)); diff = np.max(np.abs(a - b))
    if diff == 0: return "identical", pk
    return f"{20 * np.log10(diff / pk):.0f} dB" if pk > 0 else f"diff {diff:.2g}", pk

def main():
    voices = json.load(open(os.path.join(D, "voices.json")))
    if len(sys.argv) > 1: voices = [v for v in voices if v["name"] in sys.argv[1:]]
    jobs = []
    for r in voices:
        for tag, vel, p in cases(r):
            args = ([vel] if r["vel"] else []) + p
            jobs.append((r, tag, vel, p, args, f"{r['name']}_{tag}"))
    # 1. all UGen renders in one sclang routine
    lines = [f'"{REMOTE}/tools/nrt.scd".load;', "fork {", "  var c = Condition.new;"]
    for r, tag, vel, p, args, key in jobs:
        a = ", ".join(map(str, args))
        lines.append(f'  c.test = false; ~nrt.("{TMP}/{key}.wav", {SECS}, \\{r["name"]}, [{a}], 1, 0, {{ c.test = true; c.signal }}); c.wait;')
    lines += ['  "ALL DONE".postln;', "};"]
    sh(f"mkdir -p {TMP}")
    code = " ".join(lines)
    env = dict(os.environ, NORNS_PORT="5556")
    out = subprocess.run([sys.executable, os.path.join(D, "repl.py"), "-t", str(10 + 2 * len(jobs)), code], env=env,
                         capture_output=True, text=True).stdout
    if "ALL DONE" not in out: sys.exit("NRT renders did not finish:\n" + out[-2000:])
    # 2. references on the norns
    cmds = []
    for r, tag, vel, p, args, key in jobs:
        cmds.append(f"{REMOTE}/tools/bin/ref {r['name']} {SR} {SECS} {vel} {' '.join(map(str, p))} > {TMP}/{key}.ref")
        dc = direct_cmd(r, vel, p)
        if dc: cmds.append(f"{dc} > {TMP}/{key}.dir")
    sh(" && ".join(cmds))
    local = os.path.join(D, "bin", "null"); os.makedirs(local, exist_ok=True)
    subprocess.run(["rsync", "-a", f"{HOST}:{TMP}/", local + "/"], check=True)
    # 2b. Audiogrid's WebAssembly build (what Audiogrid plays), if the repo is at hand
    ag = os.environ.get("AUDIOGRID", os.path.join(D, "../../../tretiotre/audiogrid"))
    have_wasm = os.path.exists(os.path.join(ag, "client/public/worklets/rackhost/rackhost.wasm"))
    if have_wasm:
        cj = os.path.join(local, "cases.json")
        json.dump([dict(key=key, kind="ag-" + r["name"][4:].lower(), vel=vel if r["vel"] else None, params=p)
                   for r, tag, vel, p, args, key in jobs], open(cj, "w"))
        subprocess.run(["node", os.path.join(D, "wasmref.mjs"), ag, cj, local], check=True, capture_output=True)
    # 3. compare
    print(f"{'voice':<15}{'case':<9}{'peak':>7}  {'vs ref (norns)':<16}{'vs ref (Mac)':<14}{'vs fit renderer':<17}{'vs Audiogrid (wasm)'}")
    bad = 0
    for r, tag, vel, p, args, key in jobs:
        u = wav(f"{local}/{key}.wav")
        ref = np.fromfile(f"{local}/{key}.ref", "<f4")
        mac = np.frombuffer(subprocess.run([os.path.join(D, "bin", "ref_mac"), r["name"], str(SR), str(SECS), str(vel)] + list(map(str, p)),
                                           capture_output=True, check=True).stdout, "<f4")
        c1, pk = cmp(u, ref); c2, _ = cmp(u, mac)
        dfile = f"{local}/{key}.dir"
        c3 = cmp(u, np.fromfile(dfile, "<f4"))[0] if os.path.exists(dfile) and tag != "tape" else "-"
        c4 = "-"
        if have_wasm and os.path.exists(f"{local}/{key}.wasm"):
            w, off = aligned(u[:len(ref)].astype(np.float64), np.fromfile(f"{local}/{key}.wasm", "<f4").astype(np.float64))
            c4 = cmp(u[:len(w)], w)[0]
        if c1 != "identical" or pk == 0: bad += 1
        print(f"{r['name']:<15}{tag:<9}{pk:7.3f}  {c1:<16}{c2:<14}{c3:<17}{c4}")
    print(f"\n{len(jobs)} renders, {bad} not identical to the norns reference (or silent)")
    sys.exit(1 if bad else 0)

if __name__ == "__main__":
    main()
