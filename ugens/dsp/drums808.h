// audiogrid: the TR-808's analog voices as Drum Machine engines (`bd-808` … `ch-808`, shared/drumEngines.ts), our own
// modules like the 909 voices (drums909.h): bass drum (`ag-bd808`), snare (`ag-sd808`), toms and congas (`ag-tom808`, one module, Drum 0-5), rim
// shot (`ag-rim808`), claves (`ag-cl808`), hand clap (`ag-clap808`), maracas (`ag-ma808`), cowbell (`ag-cb808`), cymbal
// (`ag-cy808`), open and closed hat (`ag-oh808`, `ag-ch808`). A first pass (docs/devlog/2026-10-24-feat-808-voices.md)
// laid each voice out like the TR-808 circuit sketch and fitted its constants to GoldBaby's Tape808 raw (`_Orig`)
// samples (native/drumfit/tr808, band levels over time). The refinement (#814, 2026-10-25) modelled the circuits where
// the fit had hit its bounds, from the schematic transcription in native/drumfit/reference/tr808-circuit.md: the
// bridged-T resonators as state-space (BD, toms) with the real trigger pulse, the BD's pitch step and whole-voice Tone,
// the toms' diode-bridged shunt (pitch follows the level), the cymbal's two paths, the rim's envelope-driven clipper.
//
// - BD: the trigger pulse into a bridged-T resonator that sits near 130 Hz for ~5 ms (Q43) and then steps to 49.5 Hz,
//   a diode across the T-node (pitch follows the level), the regenerating inverter for the decay (808 Decay), the
//   pulse's edges as the click, a soft clip, the Tone one-pole on the whole voice (808 Tone). Params: 0 Decay, 1 Tone
//   (808 knobs, 0-1 = positions 1-11), 2 Click (x0-2), 3 Sweep (the pitch step and the diode x0-2), 4 Drive (clip
//   x0-2), 5 Transpose (semitones).
// - SD: two linear resonators (~175 and ~335 Hz); the upper one gets the pulse (on and off edge) and passes it through
//   as the click; high-passed noise with its own envelope. Params: 0 Decay (length x0.33-3), 1 Tone (808: the balance
//   of the two, 0-1 over the four sampled positions), 2 Snappy (808: the noise level, 0-1 over A-D), 3 Sweep (the
//   click x0-2), 4 Transpose.
// - Toms/congas: the pulse into a bridged-T resonator whose shunt is bridged by diodes (the pitch follows the level);
//   the toms add low-passed noise through its own envelope and band; the mixer's 1.9 kHz pole. Six fitted drums (low,
//   mid, high tom; low, mid, high conga). Params: 0 Tuning (808, 0-1 over the three sampled positions), 1 Decay
//   (x0.33-3), 2 Drum (0-5), 3 Sweep (the diode x0-2), 4 Attack (noise, `boost`), 5 Transpose.
// - Rim: two resonators (~455 Hz, ~1.8 kHz) through a biased soft clip whose drive follows a ~5 ms envelope, then a
//   resonant high-pass. Params: 0 Decay (x0.33-3), 1 Tone (upper resonator x0.5-2), 2 Drive (clip x0.25-4), 3 Transpose.
// - Claves: a resonator (~2.5 kHz) with a weak overtone. Params: 0 Decay, 1 Tone (overtone, `boost`), 2 Transpose.
// - Clap: noise into two band-passes; three sawtooth bursts at their own gaps, then the "reverb" tail (fast + slow
//   decay). Params: 0 Decay (tail x0.33-3), 1 Tone (filters x0.5-2), 2 Spread (burst spacing x0.5-1.5), 3 Transpose.
// - Maracas: high-passed noise through a gated envelope. Params: 0 Decay (x0.33-3), 1 Tone (filters x0.5-2), 2 Transpose.
// - Cowbell: two pulse oscillators (two of the six metal ones) into a band-pass, a fast and a slow decay. Params:
//   0 Decay (x0.33-3), 1 Tone (band-pass x0.5-2), 2 Snap (fast part x0-2), 3 Transpose.
// - Cymbal: six square oscillators (the metal) into a low band whose decay the 808 Decay sets and a high band with
//   fixed envelopes and a resonant high-pass; Tone balances them. Params: 0 Decay (808, 0-1 = the short to the long
//   sampled setting), 1 Tone (808, the bands' balance over the four sampled positions), 2 Snap (attack burst x0-2),
//   3 Transpose.
// - Hats: the metal through a band-pass and a high-pass, a gated decay. Open: 0 Decay (808, 0-1 over the three sampled
//   positions); closed: 0 Decay (x0.33-3). Both: 1 Tone (filters x0.5-2), 2 Snap (attack burst, `boost`), 3 Transpose.
// Each has input 0 trigger, output 0 audio (+-5 V, peak ~4 V at the defaults).
//
// Every module's own last param (beyond the list above) is Tape: GoldBaby recorded the 808 onto the same Ampex as the
// 909 (tape909.h), applied in `Module808::process` after the voice, not in `strike`. Authentic/Extended (shared/drumEngines.ts,
// #814 parity): the knobs above marked "ours" there (Click, Sweep, Drive, Snap, Spread, the Decays/Tones without a
// "(808, ...)" note) and Tape are gated to their as-sampled default in Authentic — a TS-side concern, nothing here changes.
//
// The constants are arrays (`kC`) indexed by an enum per voice: native/drumfit/tr808 fits them through the native
// renderer (`render.cc`, `cOverride`) and `gen_consts.py` writes them back here. Define AG909_NO_RACK to compile without
// the Rack SDK.
#pragma once
#include <algorithm>
#include "drums909.h"

namespace ag808 {
using ag909::Biquad;
using ag909::Cutoff;
using ag909::decayFactor;
using ag909::Noise;
using ag909::sine;

inline float clamp01(float k) { return std::fmin(std::fmax(k, 0.f), 1.f); }
/** A value at a knob (0-1) from n sampled positions spread evenly over it, linear or geometric between. */
inline float atPos(float k, const float* v, int n, bool log) {
  const float p = clamp01(k) * float(n - 1);
  const int i = std::min(int(p), n - 2);
  const float u = p - float(i), a = v[i], b = v[i + 1];
  return log ? a * std::pow(b / a, u) : a + (b - a) * u;
}
/** 0.5 -> 1, 0 -> 1/r, 1 -> r (geometric). */
inline float around(float k, float r) { return std::pow(r, 2.f * clamp01(k) - 1.f); }
/** One step of an exponential decay, flushed to zero below -240 dB (no denormals while the voice still sounds). */
inline void dk(float& e, float k) { e = e < 1e-12f ? 0.f : e * k; }
inline float semis(float st) { return std::pow(2.f, st / 12.f); }
/** A level knob around a fitted level `c` (x0-2), plus `extra` above 50 %: the knob still works where the fit left
 *  that part near zero. */
inline float boost(float c, float k, float extra) { return std::fmax(c, 0.f) * 2.f * clamp01(k) + extra * std::fmax(2.f * clamp01(k) - 1.f, 0.f); }

/** One-pole low-pass. */
struct OnePole {
  float a = 1.f, z = 0.f;
  void set(float f, float sr) { a = 1.f - std::exp(-6.2831853f * std::fmin(f, 0.45f * sr) / sr); z = 0.f; }
  float run(float x) { z += a * (x - z); if (std::fabs(z) < 1e-15f) z = 0.f; return z; }
};

inline float blep(double t, double dt) {
  if (t < dt) { t /= dt; return float(t + t - t * t - 1.); }
  if (t > 1. - dt) { t = (t - 1.) / dt; return float(t * t + t + t + 1.); }
  return 0.f;
}
/** A band-limited pulse (polyBLEP), width `w` (0.5 = square). */
struct Pulse {
  double ph = 0.;
  float run(double inc, double w = 0.5) {
    ph += inc;
    ph -= std::floor(ph);
    double q = ph - w;
    q -= std::floor(q);
    return (ph < w ? 1.f : -1.f) + blep(ph, inc) - blep(q, inc);
  }
};

/** The six metal oscillators (cymbal, hats), squares at the frequencies measured from GoldBaby's 808 (tr808/metal.py;
 *  the service notes give 205-800 Hz, this unit sits higher). */
constexpr float kMetal[6] = {325.2f, 417.8f, 546.9f, 564.8f, 793.f, 849.6f};
struct Metal {
  Pulse o[6];
  void reset() { for (int i = 0; i < 6; i++) o[i].ph = 0.13 * i; }
  float run(float tr, float dt) {
    float s = 0.f;
    for (int i = 0; i < 6; i++) s += o[i].run(double(kMetal[i] * tr * dt));
    return s * (1.f / 6.f);
  }
};

/** The 808's trigger pulse as a voice sees it: the TRIG bus pulse (1 for `pw`) through a series capacitor paralleled
 *  by a resistor into a resistor to ground (BD: C40 || R163, R162): the edges pass as spikes with time constant `te`,
 *  the plateau is the divider `pl`; a diode clamps the negative edge at `-clp`. `cl` scales the edges (the Click knob). */
struct TrigPulse {
  float pw = 0.0005f, pl = 0.045f, clp = 1.f, cl = 1.f, z = 0.f, a = 1.f;
  void set(float width, float edge, float plateau, float clamp, float click, float dt) {
    pw = width; pl = clamp01(plateau); clp = std::fmax(clamp, 0.f); cl = click;
    z = 0.f; a = 1.f - std::exp(-dt / std::fmax(edge, 1e-5f));
  }
  float run(float t) {
    const float pulse = t < pw ? 1.f : 0.f;
    z += a * (pulse - z);
    return std::fmax(pl * pulse + cl * (pulse - z), -clp);
  }
};

/** An op-amp with a bridged-T in its feedback (BD, SD, toms, RS/CL): C1 from the inverting input to the T-node, C2
 *  from the T-node to the output, Rb across, the shunt Rg (and a regenerating inverter through Rf) at the T-node; the
 *  pulse drives the + input and reaches the output at unity. States: the two capacitor voltages, so a change of the
 *  shunt (the BD's pitch step, the diode-bridged shunt of the toms) keeps them. With a1 = 1/(Rb C1), a2 = 1/(Rb C2):
 *    v1' = -a1 (v1 + v2)
 *    v2' = -a2 (v1 + v2) - W vt - kappa vo + kick,   vt = vin - v1 (T-node), vo = vin - v1 - v2 (output)
 *  W = G/C2 sets the pitch (w0^2 = a1 W), kappa = g/(Rf C2) the regeneration: 1/tau = (a1 + a2 - kappa)/2. The shunt
 *  grows with the T-node swing like a diode across it: W (1 + d (cosh(vt / vd) - 1)), so the pitch follows the level.
 *  One trapezoidal step per sample. */
struct BridgedT {
  float a1 = 66.7f, a2 = 66.7f, W = 0.f, kap = 0.f, d = 0.f, ivd = 1.f, v1 = 0.f, v2 = 0.f, env = 0.f, aenv = 1.f, Wl = 0.f;
  bool amp = false;
  void setRC(float rbc1, float rbc2) { a1 = 1.f / rbc1; a2 = 1.f / rbc2; }
  /** Pitch (small signal) and amplitude decay time constant; kappa is capped so it always decays. */
  void set(float w0, float tau) {
    W = w0 * w0 / a1;
    kap = std::fmin(a1 + a2 - 2.f / std::fmax(tau, 0.001f), 0.99f * (a1 + a2));
  }
  /** The diode shunt: W grows as 1 + depth (swing / knee)^2 (the samples' pitch shift falls with the square of the
   *  level), capped at x9 (pitch x3, about the pot alone). Toms: the swing is followed with a 0.3 ms one-pole.
   *  amplitude (BD, #1104): the same follower on the ring's amplitude, from the state (vt and v1' / w at the last
   *  pitch), not on |vt|: W then follows the level, not each half-cycle. A W modulated at twice the ring frequency
   *  (late against it by the follower) fed energy in, and above an edge the ring latched at the cap. */
  void setDiode(float depth, float knee, float dt, bool amplitude = false) {
    d = std::fmax(depth, 0.f); ivd = 1.f / std::fmax(knee, 1e-3f);
    aenv = 1.f - std::exp(-dt / 0.0003f);
    amp = amplitude;
  }
  void reset() { v1 = v2 = 0.f; env = 0.f; Wl = W; }
  float step(float vin, float kick, float dt) {
    float We = W;
    if (d > 0.f) {
      const float vt = vin - v1, q = a1 * (v1 + v2);
      env += aenv * ((amp ? std::sqrt(vt * vt + q * q / (a1 * Wl)) : std::fabs(vt)) - env);
      const float x = env * ivd;
      We = Wl = W * std::fmin(1.f + d * x * x, 9.f);
    }
    const float h = 0.5f * dt;
    const float b21 = -a2 + We + kap, b22 = -a2 + kap;
    const float r1 = v1 - h * a1 * (v1 + v2), r2 = v2 + h * (b21 * v1 + b22 * v2) + dt * (kick - (We + kap) * vin);
    const float m11 = 1.f + h * a1, m12 = h * a1, m21 = -h * b21, m22 = 1.f - h * b22;
    const float det = m11 * m22 - m12 * m21;
    v1 = (m22 * r1 - m12 * r2) / det;
    v2 = (m11 * r2 - m21 * r1) / det;
    if (std::fabs(v1) < 1e-15f) v1 = 0.f;
    if (std::fabs(v2) < 1e-15f) v2 = 0.f;
    return vin - v1 - v2;
  }
};

/** The common part: the constants (fitted, or the fit's override), the active flag, a length. */
struct Voice808 {
  bool active = false;
  double t = 0.;
  float len = 1.f;
  const float* cOverride = nullptr;
  bool done(float dt) { t += dt; if (t > len) active = false; return !active; }
};

// ── Bass drum ────────────────────────────────────────────────────────────────────────────────────────────────────
// The circuit (native/drumfit/reference/tr808-circuit.md, BD): the trigger pulse (Q40, ~0.47 ms) through C40 || R163 and
// R162 (edge spikes of ~70 us plus a 4.5 % plateau; D53 clamps the negative edge) into the + input of IC12a, whose
// feedback is a bridged-T (C41, C42 15 nF, R167 1 M, shunt R166 + R165 at the T-node). While Q43 shorts R165 (the pulse
// plus the ~4 ms C38 recharge) the resonator sits near 130 Hz, then it steps to 49.5 Hz with its state (the two
// capacitor voltages) kept. IC12b feeds back through R170 for the decay (VR6); Q42's switching kicks the T-node through
// C39/R161 (33 ms). The pulse reaches the output at unity (the click); the whole output goes through the Tone one-pole
// (R171 + VR5 || R172, C45: 7.2 kHz down to 305 Hz).
namespace bd {
enum { F0, FS, TS, TD, PW = TD + 6, TE, PL, CLP, CL, KK, TK, D2, VD, CF, DRV = CF + 6, CLN, OUT, N };
constexpr float kC[N] = {
    48.1924f, 125.572f, 0.00529026f,                                              // settled pitch, pitch while Q43 conducts, for how long
    0.0137836f, 0.0366112f, 0.0930916f, 0.152182f, 0.256213f, 0.334809f,     // decay per 808 Decay 1/3/5/7/9/11
    0.00176638f, 7.66779e-05f, 0.0755851f, 0.220963f, 2.00717f,                                  // pulse: width, edge time constant, plateau, clamp of the negative edge, click scale
    330.739f, 0.29999f,                                                           // the C39/R161 kick into the T-node: level, time constant
    1.f, 0.737155f,                                                             // the T-node diode (D52): depth (1, Sweep scales it) and knee of the shunt's growth with the swing
    328.415f, 483.473f, 1033.49f, 5413.83f, 5892.47f, 8225.f,                           // tone low-pass per 808 Tone 1/3/5/7/9/11
    0.520063f, 20.0928f, 0.4906f};                                                  // clip (Drive), the negative side's own soft clip level, output
constexpr float kRbC = 1e6f * 15e-9f;  // R167 * C41 (= C42)
}  // namespace bd

struct Bd808 : Voice808 {
  const float* c = bd::kC;
  TrigPulse pulse;
  BridgedT res;
  float w0 = 0.f, ws = 0.f, td = 0.1f, ts = 0.f, kick = 0.f, kk = 0.f, kt = 0.f, g = 0.f, gn = 1.f, cln = 20.f;
  float ring = 1.f, pk = 0.f, lvl = 0.f, lrel = 0.f;
  bool stepped = false;
  OnePole lp;

  /** p: Decay, Tone, Click, Sweep, Drive, Transpose. */
  void strike(const float* p, float sr) {
    using namespace bd;
    c = cOverride ? cOverride : kC;
    const float dt = 1.f / sr;
    stepped = false;
    td = atPos(p[0], c + TD, 6, true);
    w0 = 6.2831853f * c[F0] * semis(p[5]);
    // Sweep scales the step's pitch ratio and the diode's depth (50 % = the circuit's).
    ws = w0 * (1.f + (std::fmax(c[FS], c[F0]) / c[F0] - 1.f) * 2.f * p[3]);
    ts = c[TS];
    res.setRC(kRbC, kRbC);
    res.set(ws, td);
    res.setDiode(c[D2] * 2.f * p[3], c[VD], dt, true);
    res.reset();
    pulse.set(c[PW], c[TE], c[PL], c[CLP], c[CL] * 2.f * p[2], dt);
    kick = c[KK]; kk = 0.f; kt = decayFactor(std::fmax(c[TK], 0.001f), dt);
    lp.set(atPos(p[1], c + CF, 6, true), sr);
    cln = std::fmax(c[CLN], 0.05f);
    g = c[DRV] * 2.f * p[4];
    gn = g > 1e-3f ? 1.f / std::tanh(g) : 1.f;
    ring = 9.3f * td + 0.02f;
    len = 9.3f * std::fmax(td, c[TK]) + 0.02f;
    pk = lvl = 0.f; lrel = decayFactor(0.03f, dt);
    t = 0.;
    active = true;
  }
  float step(float dt) {
    using namespace bd;
    if (!stepped && t >= ts) { stepped = true; res.set(w0, td); kk = kick; }  // Q43 off: R165 back in, Q42 kicks
    float y = res.step(pulse.run(float(t)), kk, dt);
    if (y < 0.f) y = -cln * std::tanh(-y / cln);  // the flat-topped negative lobe of the samples' attack
    if (g > 1e-3f) y = std::tanh(g * y) * gn;
    y = lp.run(y);
    kk = std::fabs(kk) < 1e-12f ? 0.f : kk * kt;
    // The end: after the ring's own length, once the level (a 30 ms peak follower) is 60 dB under the voice's peak;
    // the C39 kick can outlast the ring (Tune down, short Decay, #1104). len caps it.
    const float a = std::fabs(y);
    pk = std::fmax(pk, a);
    lvl = std::fmax(a, lvl * lrel);
    if (t > ring && lvl < 1e-3f * pk) active = false;
    done(dt);
    return y * c[OUT];
  }
};

// ── Snare ────────────────────────────────────────────────────────────────────────────────────────────────────────
// The circuit (tr808-circuit.md, Snare): two linear bridged-T resonators (173 and 336 Hz). The low one gets a spike
// (an impulse), the high one the pulse itself (its on and off edges, 0.5 ms apart) and passes it to the output (the
// click); no pitch drop. Snappy: white noise through a collector VCA and a Sallen-Key high-pass.
namespace sd {
enum { F1, F2, T1, T2, A1, A2 = A1 + 4, NS = A2 + 4, NT = NS + 4, NA, NH, NQ, NL, PW, CK, OUT, N };
constexpr float kC[N] = {
    176.46f, 337.865f, 0.0276161f, 0.00870615f,      // resonators: pitch, decay
    1.f, 0.65192f, 0.21563f, 0.189265f,            // lower resonator per 808 Tone (four sampled positions)
    0.247165f, 0.493536f, 0.924077f, 1.53767f,           // upper resonator per Tone
    0.000860701f, 0.440729f, 1.06406f, 2.34407f,             // noise per 808 Snappy A-D
    0.0302023f, 0.00159075f, 2062.37f, 0.809974f, 5895.42f,  // noise: decay, attack, high-pass (f, q), low-pass
    0.000558037f, 0.299769f, 0.6661f};              // the pulse into the upper resonator: width, level of its feedthrough (the click); output
}  // namespace sd

struct Sd808 : Voice808 {
  const float* c = sd::kC;
  double ph1 = 0., ph2 = 0.;
  float f1 = 0.f, f2 = 0.f, a1 = 0.f, a2 = 0.f, nl = 0.f, pw = 0.f, ck = 0.f, e2b = 0.f;
  float e1 = 0.f, k1 = 0.f, e2 = 0.f, k2 = 0.f, en = 0.f, kn = 0.f, ea = 0.f, ka = 0.f;
  bool off = false;
  Biquad hp, lp;
  Noise rng;

  /** p: Decay, Tone, Snappy, Sweep (the click: the pulse's feedthrough), Transpose. */
  void strike(const float* p, float sr) {
    using namespace sd;
    c = cOverride ? cOverride : kC;
    const float dt = 1.f / sr, dm = around(p[0], 3.f), tr = semis(p[4]);
    f1 = c[F1] * tr; f2 = c[F2] * tr;
    a1 = atPos(p[1], c + A1, 4, false); a2 = atPos(p[1], c + A2, 4, false);
    nl = std::fmax(atPos(p[2], c + NS, 4, false), 0.f);
    pw = c[PW]; ck = c[CK] * 2.f * p[3] * a2; off = false; e2b = 0.f;
    e1 = e2 = en = ea = 1.f;
    k1 = decayFactor(c[T1] * dm, dt); k2 = decayFactor(c[T2] * dm, dt); kn = decayFactor(c[NT] * dm, dt);
    ka = decayFactor(c[NA], dt);
    hp.design(1, c[NH], c[NQ], sr); hp.z1 = hp.z2 = 0.f;
    lp.design(0, c[NL], 0.7071f, sr); lp.z1 = lp.z2 = 0.f;
    rng.setRate(sr);
    len = 9.3f * std::fmax(std::fmax(c[T1], c[T2]), c[NT]) * dm;
    ph1 = ph2 = 0.;
    t = 0.;
    active = true;
  }
  float step(float dt) {
    using namespace sd;
    ph1 += double(f1 * dt); ph1 -= std::floor(ph1);
    ph2 += double(f2 * dt); ph2 -= std::floor(ph2);
    // The pulse's off edge rings the upper resonator in antiphase, from where the on edge's ringing has got by then.
    if (!off && t >= pw) { off = true; e2b = e2; }
    const float pulse = t < pw ? 1.f : 0.f;
    float y = a1 * e1 * sine()(ph1) + a2 * (e2 * sine()(ph2) - e2b * sine()(ph2 - double(f2 * pw))) + ck * pulse;
    const float n = lp.run(hp.run(rng.next()));
    y += nl * (1.f - ea) * en * n;
    dk(e1, k1); dk(e2, k2); dk(e2b, k2); dk(en, kn); dk(ea, ka);
    done(dt);
    return y * c[OUT];
  }
};

// ── Toms and congas ──────────────────────────────────────────────────────────────────────────────────────────────
// The circuit (tr808-circuit.md, Toms and congas): the pulse through a capacitor and a divider into a bridged-T op-amp
// resonator (Rb 820 k, C1/C2 per drum and switch position) whose shunt leg is the tuning pot plus 1 k bridged by
// antiparallel germanium diodes: the pitch follows the swing (and so the level). An inverter regenerates through 820 k.
// The toms add "P.N." (white noise through a 273 Hz Sallen-Key low-pass) through a transistor VCA with its own envelope
// (C72 R218 ~86 ms) and an RC high-pass and low-pass (LT 154-402 Hz, MT 219-482, HT 268-723); the congas' noise is
// grounded. The output mixer's feedback capacitor adds a pole near 1.93 kHz.
namespace tom {
enum { F, TD = 3, PW, TE, PL, CLP, D, VD, NL, NT, NF1, NF2, LPO, OUT, N };
// Low, mid, high tom; low, mid, high conga (GoldBaby's LT, MT, HT, LC, MC, HC).
constexpr float kC[6][N] = {
    {81.3016f, 87.3298f, 102.018f, 0.0869338f, 0.000585376f, 0.000483052f, 0.0999314f, 0.889687f, 1.f, 13.3244f, 7.85212f, 0.128687f, 619.394f, 124.872f, 1024.44f, 0.1764f},
    {118.92f, 126.804f, 146.116f, 0.0514323f, 0.000402392f, 0.000990928f, 0.105074f, 0.340063f, 1.f, 1.82018f, 5.23104f, 0.100832f, 332.6f, 331.911f, 2364.15f, 0.1217f},
    {168.2f, 180.076f, 210.219f, 0.0391038f, 0.000321479f, 0.000552194f, 0.161182f, 0.476322f, 1.f, 0.953549f, 8.78406f, 0.120911f, 637.034f, 632.38f, 858.077f, 0.1207f},
    {177.083f, 189.175f, 218.672f, 0.0715577f, 0.000793645f, 0.00015554f, 0.0158747f, 0.296306f, 1.f, 1.41898f, 0.0542534f, 0.106456f, 372.18f, 382.238f, 2189.83f, 0.0986f},
    {247.996f, 265.106f, 304.078f, 0.0368913f, 0.000436652f, 0.000413016f, 0.209305f, 0.494816f, 1.f, 19.9947f, 3.13341f, 0.00745307f, 40.0058f, 104.126f, 6078.39f, 0.043f},
    {371.042f, 393.101f, 459.425f, 0.0327071f, 0.000281851f, 2.1468e-05f, 0.00889258f, 0.348195f, 1.f, 0.658092f, 0.0125557f, 0.00950181f, 1461.59f, 472.411f, 365.243f, 1.0389f},
};
// Rb * C1, Rb * C2 per drum (Rb 820 k; tom position: C76 .056 / C78 .012 + C77 .047; C90 .027 + C89 .0082 / C92 .012 +
// C91 .027; C103 .027 / C105 .0056 + C104 .022; conga: without the added capacitors).
constexpr float kRC[6][2] = {{820e3f * 56e-9f, 820e3f * 59e-9f}, {820e3f * 35.2e-9f, 820e3f * 39e-9f}, {820e3f * 27e-9f, 820e3f * 27.6e-9f},
                             {820e3f * 56e-9f, 820e3f * 12e-9f}, {820e3f * 27e-9f, 820e3f * 12e-9f}, {820e3f * 27e-9f, 820e3f * 5.6e-9f}};
}  // namespace tom

struct Tom808 : Voice808 {
  const float* c = tom::kC[0];
  TrigPulse pulse;
  BridgedT res;
  float nl = 0.f, en = 0.f, kn = 0.f, ar = 0.f, pw = 0.f;
  Biquad pn;
  OnePole nhp, nlp, out;
  Noise rng;

  /** p: Tuning, Decay, Drum (0-5), Sweep, Attack, Transpose. */
  void strike(const float* p, float sr) {
    using namespace tom;
    const int drum = std::min(std::max(int(p[2] + 0.5f), 0), 5);
    c = cOverride ? cOverride : kC[drum];
    const float dt = 1.f / sr, td = c[TD] * around(p[1], 3.f), tr = semis(p[5]);
    res.setRC(kRC[drum][0], kRC[drum][1]);
    res.set(6.2831853f * atPos(p[0], c + F, 3, true) * tr, td);
    res.setDiode(c[D] * 2.f * p[3], c[VD], dt);
    res.reset();
    pulse.set(c[PW], c[TE], c[PL], c[CLP], 1.f, dt);
    pw = c[PW];
    nl = boost(c[NL], p[4], 0.12f / std::fmax(c[OUT], 1e-3f));  // the extra in the voice's own scale (the congas' fit has no noise)
    en = 0.f; kn = decayFactor(c[NT], dt); ar = 1.f - std::exp(-dt / 0.0002f);  // the VCA's envelope: charged during the pulse
    pn.design(0, 273.f, 0.74f, sr); pn.z1 = pn.z2 = 0.f;
    nhp.set(c[NF1] * tr, sr); nlp.set(c[NF2] * tr, sr); out.set(c[LPO], sr);
    rng.setRate(sr);
    len = 9.3f * std::fmax(td, c[NT]);
    t = 0.;
    active = true;
  }
  float step(float dt) {
    using namespace tom;
    float y = res.step(pulse.run(float(t)), 0.f, dt);
    if (nl > 0.f) {
      if (t < pw) en += ar * (1.f - en); else dk(en, kn);
      const float n = pn.run(rng.next());
      y += nl * en * nlp.run(n - nhp.run(n));
    }
    y = out.run(y);
    done(dt);
    return y * c[OUT];
  }
};

// ── Rim shot ─────────────────────────────────────────────────────────────────────────────────────────────────────
// The circuit (tr808-circuit.md, Rim shot): two bridged-T resonators (451 Hz, 1785 Hz) summed into Q62, whose base
// carries a ~4.7 ms envelope: a swing VCA/clipper whose drive falls with the envelope, then a resonant Sallen-Key
// high-pass (589 Hz, Q ~2.9).
namespace rim {
enum { F1, F2, T1, T2, A2, G, B, HP, HQ, ET, OUT, N };
constexpr float kC[N] = {466.066f, 1817.32f, 0.00527552f, 0.00252265f, 1.3474f, 20.f, 0.211696f, 594.035f, 1.22877f, 0.00499201f, 0.4483f};
}  // namespace rim

struct Rim808 : Voice808 {
  const float* c = rim::kC;
  double ph1 = 0., ph2 = 0.;
  float f1 = 0.f, f2 = 0.f, a2 = 0.f, g = 1.f, gn = 1.f, e1 = 0.f, k1 = 0.f, e2 = 0.f, k2 = 0.f, ee = 0.f, ke = 0.f;
  Biquad hp;

  /** p: Decay, Tone, Drive, Transpose. */
  void strike(const float* p, float sr) {
    using namespace rim;
    c = cOverride ? cOverride : kC;
    const float dt = 1.f / sr, dm = around(p[0], 3.f), tr = semis(p[3]);
    f1 = c[F1] * tr; f2 = c[F2] * tr;
    a2 = c[A2] * around(p[1], 2.f);
    g = std::fmax(c[G] * around(p[2], 4.f), 1e-3f);
    gn = 1.f / std::tanh(g);
    e1 = e2 = ee = 1.f; k1 = decayFactor(c[T1] * dm, dt); k2 = decayFactor(c[T2] * dm, dt); ke = decayFactor(c[ET] * dm, dt);
    hp.design(1, c[HP] * tr, std::fmax(c[HQ], 0.3f), sr); hp.z1 = hp.z2 = 0.f;
    len = 9.3f * std::fmax(c[T1], c[T2]) * dm + 0.01f;
    ph1 = ph2 = 0.;
    t = 0.;
    active = true;
  }
  float step(float dt) {
    using namespace rim;
    ph1 += double(f1 * dt); ph1 -= std::floor(ph1);
    ph2 += double(f2 * dt); ph2 -= std::floor(ph2);
    const float x = e1 * sine()(ph1) + a2 * e2 * sine()(ph2), ge = g * ee;
    const float y = hp.run((std::tanh(ge * (x + c[B])) - std::tanh(ge * c[B])) * gn);
    e1 *= k1; e2 *= k2; ee *= ke;
    done(dt);
    return y * c[OUT];
  }
};

// ── Claves ───────────────────────────────────────────────────────────────────────────────────────────────────────
namespace cl {
enum { F, T, R2, A2, T2, TA, OUT, N };
constexpr float kC[N] = {2577.7f, 0.00502854f, 2.8057f, 0.000984446f, 0.00461133f, 3.99515e-05f, 0.9006f};
}  // namespace cl

struct Cl808 : Voice808 {
  const float* c = cl::kC;
  double ph = 0., ph2 = 0.;
  float f = 0.f, a2 = 0.f, e = 0.f, k = 0.f, e2 = 0.f, k2 = 0.f, ea = 0.f, ka = 0.f;

  /** p: Decay, Tone, Transpose. */
  void strike(const float* p, float sr) {
    using namespace cl;
    c = cOverride ? cOverride : kC;
    const float dt = 1.f / sr, dm = around(p[0], 3.f);
    f = c[F] * semis(p[2]);
    a2 = boost(c[A2], p[1], 0.3f);
    e = e2 = ea = 1.f;
    k = decayFactor(c[T] * dm, dt); k2 = decayFactor(c[T2] * dm, dt); ka = decayFactor(c[TA], dt);
    len = 9.3f * std::fmax(c[T], c[T2]) * dm + 0.005f;
    ph = 0.;
    t = 0.;
    active = true;
  }
  float step(float dt) {
    using namespace cl;
    ph += double(f * dt);
    ph -= std::floor(ph);
    ph2 += double(f * c[R2] * dt);
    ph2 -= std::floor(ph2);
    const float y = (1.f - ea) * (e * sine()(ph) + a2 * e2 * sine()(ph2));
    dk(e, k); dk(e2, k2); dk(ea, ka);
    done(dt);
    return y * c[OUT];
  }
};

// ── Hand clap ────────────────────────────────────────────────────────────────────────────────────────────────────
// The bursts come from a comparator relaxation generator (AN6912) whose period follows a decaying envelope, so the gaps
// are not even (GoldBaby: bursts at ~0, 9 and 21 ms, the tail from ~31 ms): one constant per gap.
namespace cp {
enum { G1, G2, G3, BT, BA, BF, BQ, TF, TQ, TA1, TT1, TA2, TT2, TR, MIX, OUT, N };
constexpr float kC[N] = {0.00896683f, 0.011856f, 0.0101331f, 0.00359899f, 0.238364f, 2230.11f, 1.64488f, 1049.81f, 3.31589f, 0.853743f, 0.0258278f, 0.0763873f, 0.229833f, 0.00030972f, 1.86759f, 2.2728f};
}  // namespace cp

struct Clap808 : Voice808 {
  const float* c = cp::kC;
  float at[4] = {0.f, 0.01f, 0.02f, 0.03f}, eb = 0.f, kb = 0.f, er = 0.f, kr = 0.f, e1 = 0.f, k1 = 0.f, e2 = 0.f, k2 = 0.f;
  int bursts = 0;
  Biquad wide, narrow;
  Noise rng;

  /** p: Decay, Tone, Spread, Transpose. */
  void strike(const float* p, float sr) {
    using namespace cp;
    c = cOverride ? cOverride : kC;
    const float dt = 1.f / sr, dm = around(p[0], 3.f), fm = around(p[1], 2.f) * semis(p[3]);
    wide.design(2, c[BF] * fm, c[BQ], sr); wide.z1 = wide.z2 = 0.f;
    narrow.design(2, c[TF] * fm, c[TQ], sr); narrow.z1 = narrow.z2 = 0.f;
    rng.setRate(sr);
    const float spread = 0.5f + clamp01(p[2]);
    at[0] = 0.f;
    for (int i = 1; i < 4; i++) at[i] = at[i - 1] + c[G1 + i - 1] * spread;  // the bursts, then the tail
    eb = 0.f; kb = decayFactor(c[BT], dt);
    er = 1.f; kr = decayFactor(c[TR], dt);
    e1 = c[TA1]; k1 = decayFactor(c[TT1] * dm, dt);
    e2 = c[TA2]; k2 = decayFactor(c[TT2] * dm, dt);
    bursts = 0;
    len = at[3] + 9.3f * std::fmax(c[TT1], c[TT2]) * dm;
    t = 0.;
    active = true;
  }
  float step(float dt) {
    using namespace cp;
    if (bursts < 3 && t >= at[bursts]) { eb += 1.f; bursts++; }
    float tail = 0.f;
    if (t >= at[3]) { tail = (1.f - er) * (e1 + e2); dk(er, kr); dk(e1, k1); dk(e2, k2); }
    const float w = rng.next(), nb = wide.run(w), nt = narrow.run(w);
    const float y = c[BA] * eb * (nb + c[MIX] * nt) + tail * nt;
    dk(eb, kb);
    done(dt);
    return y * c[OUT];
  }
};

// ── Maracas ──────────────────────────────────────────────────────────────────────────────────────────────────────
namespace ma {
enum { HP, HQ, LP, TA, TD, CUT, KNEE, OUT, N };
constexpr float kC[N] = {7869.77f, 0.642687f, 20000.f, 0.0299999f, 0.136974f, 0.809993f, 0.00356456f, 2.2905f};
}  // namespace ma

struct Ma808 : Voice808 {
  const float* c = ma::kC;
  float e = 0.f, k = 0.f, ea = 0.f, ka = 0.f, cut = 0.f;
  Cutoff gate;
  Biquad hp, lp;
  Noise rng;

  /** p: Decay, Tone, Transpose. */
  void strike(const float* p, float sr) {
    using namespace ma;
    c = cOverride ? cOverride : kC;
    const float dt = 1.f / sr, dm = around(p[0], 3.f), fm = around(p[1], 2.f) * semis(p[2]);
    // The high-pass stays an octave below the low-pass when Tone and Transpose push both against Nyquist.
    const float lpf = std::fmin(c[LP] * fm, 0.45f * sr);
    hp.design(1, std::fmin(c[HP] * fm, 0.5f * lpf), c[HQ], sr); hp.z1 = hp.z2 = 0.f;
    lp.design(0, lpf, 0.7071f, sr); lp.z1 = lp.z2 = 0.f;
    rng.setRate(sr);
    e = ea = 1.f; k = decayFactor(c[TD] * dm, dt); ka = decayFactor(c[TA], dt);
    cut = c[CUT];
    gate.set(cut, std::fmax(c[KNEE], 1e-3f));
    len = 9.3f * c[TD] * dm + 0.01f;
    t = 0.;
    active = true;
  }
  float step(float dt) {
    using namespace ma;
    const float y = (1.f - ea) * gate(e) * lp.run(hp.run(rng.next()));
    e *= k; ea *= ka;
    done(dt);
    return y * c[OUT];
  }
};

// ── Cowbell ──────────────────────────────────────────────────────────────────────────────────────────────────────
namespace cb {
enum { F1, F2, MIX, PW, BF, BQ, AF, TF, TS, HP, OUT, N };
constexpr float kC[N] = {557.704f, 859.015f, 1.f, 0.455564f, 791.454f, 3.14977f, 0.755983f, 0.0095852f, 0.0895207f, 1155.27f, 1.6671f};
}  // namespace cb

struct Cb808 : Voice808 {
  const float* c = cb::kC;
  Pulse o1, o2;
  float f1 = 0.f, f2 = 0.f, af = 0.f, ef = 0.f, kf = 0.f, es = 0.f, ks = 0.f;
  Biquad bp, hp;

  /** p: Decay, Tone, Snap, Transpose. */
  void strike(const float* p, float sr) {
    using namespace cb;
    c = cOverride ? cOverride : kC;
    const float dt = 1.f / sr, dm = around(p[0], 3.f), tr = semis(p[3]);
    f1 = c[F1] * tr; f2 = c[F2] * tr;
    bp.design(2, c[BF] * around(p[1], 2.f) * tr, c[BQ], sr); bp.z1 = bp.z2 = 0.f;
    hp.design(1, c[HP] * tr, 0.7071f, sr); hp.z1 = hp.z2 = 0.f;
    af = std::fmin(std::fmax(c[AF], 0.f), 1.f);
    ef = af * 2.f * p[2]; kf = decayFactor(c[TF], dt);
    es = 1.f - af; ks = decayFactor(c[TS] * dm, dt);
    o1.ph = 0.; o2.ph = 0.;
    len = 9.3f * std::fmax(c[TS] * dm, c[TF]);
    t = 0.;
    active = true;
  }
  float step(float dt) {
    using namespace cb;
    const double w = std::fmin(std::fmax(c[PW], 0.05f), 0.95f);
    const float x = o1.run(double(f1 * dt), w) + c[MIX] * o2.run(double(f2 * dt), w);
    const float y = hp.run(bp.run(x)) * (ef + es);
    dk(ef, kf); dk(es, ks);
    done(dt);
    return y * c[OUT];
  }
};

// ── Cymbal ───────────────────────────────────────────────────────────────────────────────────────────────────────
namespace cy {
enum { LF, LQ, HF, HQ, HH, TL, TH = TL + 2, GL = TH + 2, GH = GL + 4, AB = GH + 4, AT, LA, HA, OUT, N };
constexpr float kC[N] = {
    3572.92f, 4.2572f, 7212.29f, 1.79188f, 9092.78f,   // low band-pass (f, q), high band-pass (f, q), the high band's high-pass
    0.314797f, 1.59615f, 0.167872f, 0.46628f,             // low and high band decay at the short and the long sampled 808 Decay
    0.0928372f, 0.153171f, 0.255689f, 0.0345785f,               // low band level per 808 Tone (four sampled positions)
    0.5f, 1.00008f, 1.72208f, 0.431348f,               // high band level per Tone
    1.60932f, 0.0685054f,                          // attack burst (level, time constant)
    0.00224295f, 0.00200577f, 2.9205f};              // low and high band attack (rise time constants); output
}  // namespace cy

struct Cy808 : Voice808 {
  const float* c = cy::kC;
  Metal metal;
  float tr = 1.f, gl = 0.f, gh = 0.f, ab = 0.f, el = 0.f, kl = 0.f, eh = 0.f, kh = 0.f, ea = 0.f, ka = 0.f;
  float rl = 0.f, krl = 0.f, rh = 0.f, krh = 0.f;
  Biquad bl, bh, hh;

  /** p: Decay, Tone, Snap, Transpose. */
  void strike(const float* p, float sr) {
    using namespace cy;
    c = cOverride ? cOverride : kC;
    const float dt = 1.f / sr;
    tr = semis(p[3]);
    bl.design(2, c[LF] * tr, c[LQ], sr); bl.z1 = bl.z2 = 0.f;
    bh.design(2, c[HF] * tr, c[HQ], sr); bh.z1 = bh.z2 = 0.f;
    hh.design(1, c[HH] * tr, 0.7071f, sr); hh.z1 = hh.z2 = 0.f;
    const float tl = atPos(p[0], c + TL, 2, true), th = atPos(p[0], c + TH, 2, true);
    gl = std::fmax(atPos(p[1], c + GL, 4, false), 0.f); gh = std::fmax(atPos(p[1], c + GH, 4, false), 0.f);
    ab = std::fmax(c[AB], 0.f) * 2.f * p[2];
    el = eh = ea = rl = rh = 1.f;
    kl = decayFactor(tl, dt); kh = decayFactor(th, dt); ka = decayFactor(c[AT], dt);
    krl = decayFactor(c[LA], dt); krh = decayFactor(c[HA], dt);
    metal.reset();
    len = 7.f * std::fmax(tl, th);  // -61 dB
    t = 0.;
    active = true;
  }
  float step(float dt) {
    const float m = metal.run(tr, dt);
    const float y = gl * el * (1.f - rl) * bl.run(m) + gh * (eh * (1.f - rh) + ab * ea) * hh.run(bh.run(m));
    dk(el, kl); dk(eh, kh); dk(ea, ka); dk(rl, krl); dk(rh, krh);
    done(dt);
    return y * c[cy::OUT];
  }
};

// ── Hats ─────────────────────────────────────────────────────────────────────────────────────────────────────────
namespace hh {
enum { BF, BQ, HF, HQ, TD, AB = TD + 3, AT, CUT, KNEE, TS, OUT, N };
// band-pass (f, q), high-pass (f, q); the gate's decay (open: per 808 Decay, three sampled positions; closed: the first,
// scaled by our Decay); attack burst (level, time constant); the gate's cut-off and knee; the level's slower decay; output.
constexpr float kOpen[N] = {6727.29f, 3.28589f, 11437.4f, 0.657056f, 0.0914927f, 0.35977f, 0.617866f, 4.0041e-07f, 0.000402268f, 0.32094f, 0.0020429f, 0.931065f, 22.0865f};
constexpr float kClosed[N] = {6551.88f, 3.62983f, 12391.3f, 3.f, 0.0459454f, 0.02f, 0.02f, 1.57898e-07f, 0.0294188f, 0.285208f, 0.0630458f, 0.026629f, 29.1951f};
}  // namespace hh

struct Hat808 : Voice808 {
  bool open = false;
  const float* c = hh::kClosed;
  Metal metal;
  float tr = 1.f, ab = 0.f, e = 0.f, k = 0.f, ea = 0.f, ka = 0.f, es = 0.f, ks = 0.f;
  Cutoff gate;
  Biquad bp, hp;

  /** p: Decay, Tone, Snap, Transpose. */
  void strike(const float* p, float sr) {
    using namespace hh;
    c = cOverride ? cOverride : open ? kOpen : kClosed;
    const float dt = 1.f / sr, fm = around(p[1], 2.f);
    tr = semis(p[3]);
    bp.design(2, c[BF] * fm * tr, c[BQ], sr); bp.z1 = bp.z2 = 0.f;
    hp.design(1, c[HF] * fm * tr, c[HQ], sr); hp.z1 = hp.z2 = 0.f;
    const float td = open ? atPos(p[0], c + TD, 3, true) : c[TD] * around(p[0], 3.f);
    ab = boost(c[AB], p[2], 0.5f);
    e = ea = es = 1.f;
    k = decayFactor(td, dt); ka = decayFactor(std::fmax(c[AT], 0.003f), dt); ks = decayFactor(c[TS] * td / c[TD + 1], dt);
    gate.set(c[CUT], std::fmax(c[KNEE], 1e-3f));
    metal.reset();
    len = td * std::log(1.f / std::fmax(c[CUT] - 6.f * c[KNEE], 1e-4f)) + 0.01f;
    t = 0.;
    active = true;
  }
  float step(float dt) {
    const float m = metal.run(tr, dt);
    const float y = (es * gate(e) + ab * ea) * hp.run(bp.run(m));
    dk(e, k); dk(ea, ka); dk(es, ks);
    done(dt);
    return y * c[hh::OUT];
  }
};

}  // namespace ag808

#ifndef AG909_NO_RACK
namespace ag808 {

/** The Rack side shared by all: params in the voice's order, a trigger input, an audio output, and a Tape knob
 *  (GoldBaby recorded the 808 onto the same Ampex as the 909, tape909.h, #814) as the module's own last param (NP,
 *  right after the voice's own NP params incl. Transpose), applied after the voice: off and while silent, no cost. */
template <class Voice, int NP>
struct Module808 : rack::engine::Module {
  Voice voice;
  rack::dsp::SchmittTrigger trigger;
  agtape909::Tape tape;
  Module808() { sine(); }
  void configIo() {
    configInput(0, "Trigger");
    configOutput(0, "Audio");
  }
  void process(const ProcessArgs& args) override {
    if (trigger.process(inputs[0].getVoltage(), 0.1f, 1.f)) {
      float p[NP];
      for (int i = 0; i < NP; i++) p[i] = params[i].getValue();
      voice.strike(p, args.sampleRate);
    }
    outputs[0].setVoltage(voice.active ? 5.f * tape.process(voice.step(args.sampleTime), params[NP].getValue(), args.sampleRate) : 0.f);
  }
};

#define AG808_KNOB(i, name) configParam(i, 0.f, 1.f, 0.5f, name)
#define AG808_TRANSPOSE(i) configParam(i, -24.f, 24.f, 0.f, "Transpose", " st")
#define AG808_TAPE(i) configParam(i, 0.f, 1.f, 0.f, "Tape")

struct BdModule : Module808<Bd808, 6> {
  BdModule() {
    config(7, 1, 1, 0);
    AG808_KNOB(0, "Decay"); AG808_KNOB(1, "Tone"); AG808_KNOB(2, "Click"); AG808_KNOB(3, "Sweep"); AG808_KNOB(4, "Drive"); AG808_TRANSPOSE(5); AG808_TAPE(6);
    configIo();
  }
};
struct SdModule : Module808<Sd808, 5> {
  SdModule() {
    config(6, 1, 1, 0);
    AG808_KNOB(0, "Decay"); AG808_KNOB(1, "Tone"); AG808_KNOB(2, "Snappy"); AG808_KNOB(3, "Sweep"); AG808_TRANSPOSE(4); AG808_TAPE(5);
    configIo();
  }
};
struct TomModule : Module808<Tom808, 6> {
  TomModule() {
    config(7, 1, 1, 0);
    AG808_KNOB(0, "Tuning"); AG808_KNOB(1, "Decay");
    configSwitch(2, 0.f, 5.f, 1.f, "Drum", {"Low tom", "Mid tom", "High tom", "Low conga", "Mid conga", "High conga"});
    AG808_KNOB(3, "Sweep"); AG808_KNOB(4, "Attack"); AG808_TRANSPOSE(5); AG808_TAPE(6);
    configIo();
  }
};
struct RimModule : Module808<Rim808, 4> {
  RimModule() {
    config(5, 1, 1, 0);
    AG808_KNOB(0, "Decay"); AG808_KNOB(1, "Tone"); AG808_KNOB(2, "Drive"); AG808_TRANSPOSE(3); AG808_TAPE(4);
    configIo();
  }
};
struct ClModule : Module808<Cl808, 3> {
  ClModule() {
    config(4, 1, 1, 0);
    AG808_KNOB(0, "Decay"); AG808_KNOB(1, "Tone"); AG808_TRANSPOSE(2); AG808_TAPE(3);
    configIo();
  }
};
struct ClapModule : Module808<Clap808, 4> {
  ClapModule() {
    config(5, 1, 1, 0);
    AG808_KNOB(0, "Decay"); AG808_KNOB(1, "Tone"); AG808_KNOB(2, "Spread"); AG808_TRANSPOSE(3); AG808_TAPE(4);
    configIo();
  }
};
struct MaModule : Module808<Ma808, 3> {
  MaModule() {
    config(4, 1, 1, 0);
    AG808_KNOB(0, "Decay"); AG808_KNOB(1, "Tone"); AG808_TRANSPOSE(2); AG808_TAPE(3);
    configIo();
  }
};
struct CbModule : Module808<Cb808, 4> {
  CbModule() {
    config(5, 1, 1, 0);
    AG808_KNOB(0, "Decay"); AG808_KNOB(1, "Tone"); AG808_KNOB(2, "Snap"); AG808_TRANSPOSE(3); AG808_TAPE(4);
    configIo();
  }
};
struct CyModule : Module808<Cy808, 4> {
  CyModule() {
    config(5, 1, 1, 0);
    AG808_KNOB(0, "Decay"); AG808_KNOB(1, "Tone"); AG808_KNOB(2, "Snap"); AG808_TRANSPOSE(3); AG808_TAPE(4);
    configIo();
  }
};
struct OhModule : Module808<Hat808, 4> {
  OhModule() {
    voice.open = true;
    config(5, 1, 1, 0);
    AG808_KNOB(0, "Decay"); AG808_KNOB(1, "Tone"); AG808_KNOB(2, "Snap"); AG808_TRANSPOSE(3); AG808_TAPE(4);
    configIo();
  }
};
struct ChModule : Module808<Hat808, 4> {
  ChModule() {
    config(5, 1, 1, 0);
    AG808_KNOB(0, "Decay"); AG808_KNOB(1, "Tone"); AG808_KNOB(2, "Snap"); AG808_TRANSPOSE(3); AG808_TAPE(4);
    configIo();
  }
};
#undef AG808_KNOB
#undef AG808_TRANSPOSE
#undef AG808_TAPE

}  // namespace ag808
#endif
