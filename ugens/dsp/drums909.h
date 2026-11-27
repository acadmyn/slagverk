// audiogrid: the 909's other analog voices as Drum Machine engines, our own modules like the kick (bd909.h): snare
// (`ag-sd909`, engine `snare-909`), toms (`ag-tom909`, `tom-909`), rim shot (`ag-rim909`, `rim-909`) and hand clap
// (`ag-clap909`, `clap-909`). Second pass (#812, docs/devlog/2026-10-25-feat-909-voices-fit.md): each voice follows the
// TR-909 service notes (native/drumfit/reference/tr909-circuit.md) and its constants are fitted to GoldBaby's Tape909 raw
// (`_orig`) samples at every sampled knob position and accent level (band levels over time, through this very code:
// native/drumfit/voices909).
//
// Common to all: the accent (the 909's 0-5 V level, our velocity input and Drive knob) charges the envelopes, so it sets
// the level and, through the transistor VCAs' saturation and cut-off, the tone and length: the VCA law is
// clip(drive * envelope * signal) with an asymmetric soft clip (bd909.h) and a soft cut-off at the bottom.
// - Snare: two VCOs (f and 1.5 f, f = 112-223 Hz over Tune) reset by the trigger with a pitch fall of ~150 Hz in ~5 ms,
//   (plus a slower ~15 Hz part), the trigger's thump into the body VCA, a 2nd/3rd harmonic; noise through a shelf and the resonant 8.5 kHz low-pass
//   into a saturating VCA whose decay is Tone (32-76 ms) and whose level is Snappy, plus the accent-gated high-passed
//   burst at the start. Params: 0 Tune, 1 Tone, 2 Snappy (909 knobs, 0-1 = positions 1-11), 3 Decay (x0.33-3, 0.5 = as
//   sampled), 4 Sweep (pitch fall x0-2), 5 Transpose (semitones), 6 Drive (accent at full velocity: 0 = v1, 0.5 = v2,
//   1 = v3), 7 Tape.
// - Toms: three VCOs per drum, VCO1 (the fundamental, with the shaped triangle's harmonics), VCO2 at ~0.65 f and VCO3 at
//   ~1.85 f with its fixed ~25 ms envelope; a two-stage pitch fall (~20 ms and ~150 ms); band-passed noise at the start.
//   Low, mid and high tom have their own constants. Params: 0 Tune, 1 Decay (909 knobs), 2 Drum (0 low, 1 mid, 2 high),
//   3 Sweep (x0-2), 4 Attack (noise x0-2), 5 Transpose, 6 Drive, 7 Tape.
// - Rim: three bridged-T resonators (~220, 495, 1050 Hz) pinged by the trigger, summed into the diode clipper (the
//   clipping makes the 700/900/1500 Hz products and the flat first 10 ms), then the VCA gate, which is where the accent
//   acts (the samples' three accents have the same shape); a noise click and the trigger's thump. Params: 0 Decay (x0.33-3), 1 Tone (upper resonators x0.5-2, the lowest the other way), 2 Click (x0-2),
//   3 Transpose, 4 Drive, 5 Tape.
// - Clap: noise through the band-pass (~1 kHz) and a high-pass into the OTA, retriggered by a sawtooth every ~11 ms while
//   the ~32 ms window is open (so Spread changes the burst count), then the tail: a bright part with the same filter and a
//   dark part through a low-pass, both saturating with the accent. Params: 0 Decay (tail x0.33-3), 1 Tone (filters
//   x0.5-2), 2 Spread (burst spacing x0.5-1.5), 3 Transpose (filters), 4 Drive, 5 Tape.
// Each has inputs 0 trigger, 1 velocity (0-10 V; the accent is Drive + velocity - 1), output 0 audio (+-5 V, peak ~4 V at
// the defaults). Tape: GoldBaby's Ampex passes (tape909.h), 0 = off.
//
// The constants are arrays (`kC`) indexed by an enum per voice: native/drumfit/voices909 fits them through the native
// renderer (`render.cc`, `cOverride`) and `gen_consts.py` writes them back here. Define AG909_NO_RACK to compile without
// the Rack SDK.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include "tape909.h"

namespace ag909 {
using agtape909::Biquad;
using agtape909::Tape;

inline float softplus(float x) { return x > 0.f ? x + std::log1p(std::exp(-x)) : std::log1p(std::exp(x)); }

/** A sine table: sine of a phase in cycles. */
struct Sine {
  static constexpr int N = 2048;
  float t[N + 1];
  Sine() { for (int i = 0; i <= N; i++) t[i] = float(std::sin(6.283185307179586 * i / N)); }
  float operator()(double ph) const {
    ph -= std::floor(ph);
    const float p = float(ph) * N;
    const int j = int(p);
    return t[j] + (t[j + 1] - t[j]) * (p - j);
  }
};
inline const Sine& sine() { static const Sine s; return s; }

/** White noise (xorshift32, uniform), unit variance at 44.1 kHz (the fit's rate): the level per Hz stays the same at
 *  other rates. */
struct Noise {
  uint32_t s = 0x909u;
  float gain = 1.7320508f;
  void setRate(float sr) { gain = 1.7320508f * std::sqrt(44100.f / sr); }
  float next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (float(s >> 8) * (2.f / 16777216.f) - 1.f) * gain; }
};

/** A fitted value at a 909 knob (0-1 = positions 1-11) from values at `pos`, linear or geometric between. */
inline float atKnob(float k, const float* pos, const float* v, int n, bool log) {
  const float p = 1.f + 10.f * std::fmin(std::fmax(k, 0.f), 1.f);
  int i = 0;
  while (i < n - 2 && p > pos[i + 1]) i++;
  const float u = std::fmin(std::fmax((p - pos[i]) / (pos[i + 1] - pos[i]), 0.f), 1.f), a = v[i], b = v[i + 1];
  return log ? a * std::pow(b / a, u) : a + (b - a) * u;
}
/** A value at an accent (0 = v1, 0.5 = v2, 1 = v3; geometric between and beyond) from the three fitted ones. */
inline float atAccent(float a, const float* v) {
  a = std::fmax(a, 0.f);
  return a <= 0.5f ? v[0] * std::pow(v[1] / v[0], a / 0.5f) : v[1] * std::pow(v[2] / v[1], (a - 0.5f) / 0.5f);
}
/** The accent level v1/v2/v3 relative to v2 where the samples cannot tell (they are peak-normalised): the snare's
 *  fitted drive ratios (its clipping shows the accent; the toms agree on v1/v2), the same 0-5 V DAC on every voice. */
constexpr float kAccentLevel[3] = {0.8f, 1.f, 1.55f};
/** exp(-dt / tau), the per-sample factor of an exponential decay. */
inline float decayFactor(float tau, float dt) { return std::exp(-dt / std::fmax(tau, 1e-6f)); }
/** One step of an exponential decay, flushed to zero below -240 dB (no denormals while the voice still sounds). */
inline void dk(float& e, float k) { e = e < 1e-12f ? 0.f : e * k; }
inline float semis(float st) { return std::pow(2.f, st / 12.f); }
/** 0.5 -> 1, 0 -> 1/r, 1 -> r (geometric). */
inline float around(float k, float r) { return std::pow(r, 2.f * std::fmin(std::fmax(k, 0.f), 1.f) - 1.f); }
/** A soft cut-off: level `e` through a threshold `c` with knee `k`, 1 at e = 1. */
struct Cutoff {
  float c = 0.f, k = 1.f, norm = 1.f;
  void set(float cc, float kk) { c = cc; k = std::fmax(kk, 1e-4f); norm = 1.f / (k * softplus((1.f - c) / k)); }
  float operator()(float e) const { return k * softplus((e - c) / k) * norm; }
};
/** The transistor VCA's asymmetric soft clip (bd909.h): levels p (positive) and n (negative), knee exponent kn. */
inline float clipAsym(float y, float p, float n, float kn) {
  return y > 0.f ? p * y / std::pow(1.f + std::pow(y / p, kn), 1.f / kn) : n * y / std::pow(1.f + std::pow(-y / n, kn), 1.f / kn);
}
/** A soft limit at 1 (envelopes that saturate). */
inline float sat(float e, float kn) { return e / std::pow(1.f + std::pow(e, kn), 1.f / kn); }
/** A 2-pole resonator pinged by an impulse: a damped sine at f with time constant tau (per-sample recurrence). */
struct Ping {
  float a1 = 0.f, a2 = 0.f, y1 = 0.f, y2 = 0.f, g = 0.f;
  void set(float f, float tau, float sr) {
    const float r = std::exp(-1.f / (std::fmax(tau, 1e-5f) * sr)), w = 6.2831853f * std::fmin(f, 0.45f * sr) / sr;
    a1 = 2.f * r * std::cos(w); a2 = -r * r; g = r * std::sin(w);
    y1 = y2 = 0.f;
  }
  float run(float x) {  // x: the impulse (1 at the trigger, else 0)
    const float y = g * x + a1 * y1 + a2 * y2;
    y2 = y1; y1 = std::fabs(y) < 1e-15f ? 0.f : y;
    return y;
  }
};

/** The common part: the constants (fitted, or the fit's override), the active flag, a length, the noise seed. */
struct Voice909 {
  bool active = false;
  double t = 0.;
  float len = 1.f;
  const float* cOverride = nullptr;
  Noise rng;
  uint32_t seed = 0x909u;
  bool done(float dt) { t += dt; if (t > len) active = false; return !active; }
  void reseed() { rng.s = seed ? seed : 0x909u; }
};

// ── Snare ────────────────────────────────────────────────────────────────────────────────────────────────────────
namespace sd {
constexpr float kPos[5] = {1.f, 3.f, 6.f, 9.f, 11.f};
enum {
  F1, PD = F1 + 5, PT, PD2, PT2, R2, A2, T1, T1S, T1B, T2, H2, H3, DRV, CP = DRV + 3, CN, CK, BC, BK, ATK,
  OFF, OFFT, OFFR, HPF,
  NSF, NSG, NLF, NLQ, NA, NT = NA + 3, NC = NT + 5, NK, NSAT, SN, NBL = SN + 4, NBT = NBL + 3, NBF, NBQ, OUT, N
};
constexpr float kC[N] = {
    111.897f, 128.999f, 168.743f, 207.877f, 226.173f,  // F1: settled pitch of VCO1 per Tune 1/3/6/9/11 (Hz)
    182.916f, 0.00295918f, 23.5755f, 0.0209004f,  // PD, PT: pitch fall (Hz at the trigger) and its time constant; PD2, PT2: its slow part
    1.504f, 0.484872f,  // R2, A2: VCO2's ratio and level
    0.036511f, 0.28166f, 0.103432f, 0.0359052f,  // T1, T1S, T1B: VCO1 envelope (tau, slow share, slow tau); T2: VCO2's tau
    0.130344f, 0.045452f,  // H2, H3: VCO1's static 2nd/3rd harmonic
    0.825157f, 1.07414f, 1.52914f,  // DRV: body drive per accent v1/v2/v3
    1.f, 0.959493f, 10.9699f,  // CP, CN, CK: the body VCA's clip (positive, negative, knee)
    0.000858176f, 0.0421442f, 0.00108715f,  // BC, BK: the body VCA's cut-off; ATK: the VCA's rise
    0.500595f, 0.0328629f, 0.00134159f, 1.17756f,  // OFF, OFFT, OFFR: the trigger's thump (level, decay, rise); HPF: output coupling (Hz)
    1947.93f, 0.0761345f, 8426.28f, 1.45404f,  // NSF, NSG: noise shelf (corner, floor); NLF, NLQ: the resonant low-pass
    2.72872f, 3.79277f, 4.91033f,  // NA: noise envelope height per accent
    0.0421045f, 0.0570765f, 0.088252f, 0.106862f, 0.110979f,  // NT: noise decay per Tone 1/3/6/9/11
    0.179922f, 0.0154498f, 1.58577f,  // NC, NK: noise VCA cut-off; NSAT: its saturation knee
    0.0397233f, 0.138015f, 0.227168f, 0.259652f,  // SN: noise level per Snappy 3/6/9/11 (1 = 0.3 x 3)
    0.867686f, 0.916478f, 0.609359f, 0.000122263f, 6024.99f, 0.4545f,  // NBL: high-passed burst per accent; NBT: its decay; NBF, NBQ: its high-pass
    0.786f};  // OUT
}  // namespace sd

struct Snare : Voice909 {
  const float* c = sd::kC;
  double ph = 0., ph2 = 0.;
  float fe = 167.f, pd = 0.f, kp = 0.f, ep = 0.f, pd2 = 0.f, kp2 = 0.f, ep2 = 0.f;
  float e1 = 0.f, k1 = 0.f, e1b = 0.f, k1b = 0.f, s1 = 0.f, e2 = 0.f, k2 = 0.f, ea = 0.f, ka = 0.f, drive = 1.f;
  float eo = 0.f, ko = 0.f, eor = 0.f, kor = 0.f, off = 0.f, hx = 0.f, hy = 0.f, ah = 0.f;
  float en = 0.f, kn = 0.f, nl = 0.f, eb = 0.f, kb = 0.f, bl = 0.f;
  Cutoff body, gate;
  Biquad shelfHp, lp, burstHp;

  /** p: Tune, Tone, Snappy, Decay, Sweep, Transpose, accent (0 = v1, 0.5 = v2, 1 = v3). */
  void strike(const float* p, float sr) {
    using namespace sd;
    c = cOverride ? cOverride : kC;
    const float dt = 1.f / sr, dm = around(p[3], 3.f), a = p[6];
    fe = atKnob(p[0], kPos, c + F1, 5, false) * semis(p[5]);
    pd = c[PD] * 2.f * p[4]; ep = 1.f; kp = decayFactor(c[PT], dt);
    pd2 = c[PD2] * 2.f * p[4]; ep2 = 1.f; kp2 = decayFactor(c[PT2], dt);
    k1 = decayFactor(c[T1] * dm, dt); k1b = decayFactor(c[T1B] * dm, dt); s1 = std::fmin(std::fmax(c[T1S], 0.f), 0.9f);
    k2 = decayFactor(c[T2] * dm, dt); ka = decayFactor(c[ATK], dt);
    e1 = e1b = e2 = ea = 1.f;
    drive = atAccent(a, c + DRV);
    body.set(c[BC], c[BK]);
    off = c[OFF]; eo = eor = 1.f; ko = decayFactor(c[OFFT], dt); kor = decayFactor(c[OFFR], dt);
    ah = std::exp(-6.2831853f * c[HPF] / sr);
    // Noise: the shelf (a 1-pole high-pass with a floor) and the Sallen-Key low-pass; the Tone envelope's height follows
    // the accent, its decay Tone; Snappy is the amp after the VCA.
    shelfHp.highPass1(c[NSF], sr); shelfHp.reset();
    lp.design(0, c[NLF], c[NLQ], sr); lp.reset();
    burstHp.design(1, c[NBF], c[NBQ], sr); burstHp.reset();
    en = atAccent(a, c + NA); kn = decayFactor(atKnob(p[1], kPos, c + NT, 5, true) * dm, dt);
    gate.set(c[NC], c[NK]);
    const float sn[5] = {0.3f * c[SN], c[SN], c[SN + 1], c[SN + 2], c[SN + 3]};
    nl = atKnob(p[2], kPos, sn, 5, true);
    bl = atAccent(a, c + NBL); eb = 1.f; kb = decayFactor(c[NBT], dt);
    rng.setRate(sr);
    reseed();
    len = std::fmax(10.f * c[T1] * dm, atKnob(p[1], kPos, c + NT, 5, true) * dm * (std::log(std::fmax(en, 1.f)) + 4.f));
    t = 0.;
    ph = ph2 = 0.;
    hx = hy = 0.f;
    active = true;
  }

  float step(float dt) {
    using namespace sd;
    const Sine& S = sine();
    const double f = double((fe + pd * ep + pd2 * ep2) * dt);
    ph += f; ph -= std::floor(ph);
    ph2 += double(c[R2]) * f; ph2 -= std::floor(ph2);
    const float env1 = (1.f - s1) * e1 + s1 * e1b;
    float sig = env1 * (S(ph) + c[H2] * S(2. * ph) + c[H3] * S(3. * ph)) + c[A2] * e2 * S(ph2);
    sig -= off * (eo - eor);
    const float y = clipAsym(drive * (1.f - ea) * sig, c[CP], c[CN], c[CK]) * body(env1);
    // Noise: shelf and low-pass, the saturating VCA with Tone's envelope, Snappy; the accent's high-passed burst.
    const float w = rng.next();
    const float shaped = lp.run(c[NSG] * w + (1.f - c[NSG]) * shelfHp.run(w));
    float n = 0.f;
    if (en > c[NC] - 8.f * c[NK]) n = nl * sat(en, c[NSAT]) * gate(std::fmin(en, 1.f)) * shaped;
    if (eb > 1e-4f) n += bl * eb * burstHp.run(w);
    dk(e1, k1); dk(e1b, k1b); dk(e2, k2); dk(ea, ka); dk(ep, kp); dk(ep2, kp2); dk(eo, ko); dk(eor, kor); dk(en, kn); dk(eb, kb);
    // The output coupling (1-pole high-pass): the thump's recovery.
    const float s = y + n;
    const float o = (1.f + ah) / 2.f * (s - hx) + ah * hy;
    hx = s; hy = o;
    done(dt);
    return o * c[OUT];
  }
};

// ── Toms ─────────────────────────────────────────────────────────────────────────────────────────────────────────
namespace tom {
constexpr float kPos[3] = {1.f, 6.f, 11.f};
enum { F, D1 = F + 3, TP1, D2, TP2, TD, DRV = TD + 3, CP = DRV + 3, CN, CK, BC, BK, ATK, H2, H3, H4, H5, R, AL, KL, R2, A2, T3, NL, NT, NF, NQ, OUT, N };
// Low, mid, high (GoldBaby's lt, mt, ht).
constexpr float kC[3][N] = {
    {63.07f, 90.2106f, 117.754f, 0.355175f, 0.0235878f, 0.0686386f, 0.0916564f, 0.144081f, 0.265461f, 0.315465f, 1.42472f, 1.87244f, 2.46085f, 1.f, 1.24411f, 1.29388f, 0.112748f, 0.0326866f, 0.000699097f, 0.171434f, 0.126352f, 0.00100029f, 0.00100138f, 0.664934f, 0.497895f, 1.002f, 1.83853f, 0.58763f, 0.045f, 0.51655f, 0.0241834f, 752.617f, 1.02987f, 0.3349f},
    {81.9119f, 118.304f, 157.42f, 0.18549f, 0.0423796f, 0.0701951f, 0.0849328f, 0.0927838f, 0.169079f, 0.207098f, 1.49798f, 1.92684f, 2.47849f, 1.f, 0.900716f, 1.36926f, 0.0541107f, 0.0102913f, 0.00308864f, 0.147943f, 0.140275f, 0.00137516f, 0.00258822f, 0.625809f, 0.32258f, 1.00199f, 1.88095f, 0.916713f, 0.045f, 0.319136f, 0.023532f, 727.129f, 0.818464f, 0.5247f},
    {89.6786f, 130.839f, 167.84f, 0.24751f, 0.0483772f, 0.0718634f, 0.0800505f, 0.104561f, 0.184463f, 0.222765f, 1.55198f, 2.13239f, 2.92987f, 1.f, 0.787324f, 1.44257f, 0.098363f, 0.0238559f, 0.00142575f, 0.0577557f, 0.112556f, 0.001f, 0.001f, 0.698507f, 0.407272f, 0.992729f, 1.86273f, 1.43073f, 0.0422242f, 0.179771f, 0.0186736f, 1420.26f, 0.728747f, 0.438f},
};
// F: settled pitch per Tune 1/6/11; D1, TP1, D2, TP2: pitch fall x(1 + d1 e^-t/tp1 + d2 e^-t/tp2); TD: VCO1/2 envelope
// per Decay 1/6/11; DRV: drive per accent; CP, CN, CK: the VCAs' clip; BC, BK: cut-off; ATK: rise; H2-H5: VCO1's
// harmonics; R, AL, KL: VCO2 ratio, level, decay ratio; R2, A2, T3: VCO3 ratio, level, fixed decay; NL, NT, NF, NQ: noise
// level, decay, band-pass; OUT.
}  // namespace tom

struct Tom : Voice909 {
  const float* c = tom::kC[1];
  double ph = 0., phr = 0., phr2 = 0.;
  float fe = 100.f, e = 0.f, k = 0.f, el = 0.f, kl = 0.f, e3 = 0.f, k3 = 0.f, ea = 0.f, ka = 0.f, ep1 = 0.f, kp1 = 0.f, ep2 = 0.f, kp2 = 0.f, en = 0.f, kn = 0.f;
  float d1 = 0.f, d2 = 0.f, nl = 0.f, drive = 1.f;
  Cutoff gate;
  Biquad bp;

  /** p: Tune, Decay, Drum (0-2), Sweep, Attack, Transpose, accent. */
  void strike(const float* p, float sr) {
    using namespace tom;
    const int drum = std::min(std::max(int(p[2] + 0.5f), 0), 2);
    c = cOverride ? cOverride : kC[drum];
    const float dt = 1.f / sr, td = atKnob(p[1], kPos, c + TD, 3, true);
    fe = atKnob(p[0], kPos, c + F, 3, true) * semis(p[5]);
    d1 = c[D1] * 2.f * p[3]; d2 = c[D2] * 2.f * p[3];
    ep1 = ep2 = 1.f; kp1 = decayFactor(c[TP1], dt); kp2 = decayFactor(c[TP2], dt);
    e = el = e3 = ea = en = 1.f;
    k = decayFactor(td, dt); kl = decayFactor(td * c[KL], dt); k3 = decayFactor(c[T3], dt); ka = decayFactor(c[ATK], dt); kn = decayFactor(c[NT], dt);
    drive = atAccent(p[6], c + DRV);
    gate.set(c[BC], c[BK]);
    nl = c[NL] * 2.f * p[4];
    bp.design(2, c[NF] * semis(p[5]), c[NQ], sr); bp.reset();
    rng.setRate(sr);
    reseed();
    len = td * std::fmax(c[KL], 1.f) * (std::log(std::fmax(drive, 1.f)) + 7.f);
    t = 0.;
    ph = phr = phr2 = 0.;
    active = true;
  }

  float step(float dt) {
    using namespace tom;
    const Sine& S = sine();
    const double f = double(fe * (1.f + d1 * ep1 + d2 * ep2) * dt);
    ph += f; ph -= std::floor(ph);
    phr += double(c[R]) * f; phr -= std::floor(phr);
    phr2 += double(c[R2]) * f; phr2 -= std::floor(phr2);
    // Three VCOs, each through its own transistor VCA (the clip and the cut-off), the first two on Decay's envelope.
    const float w1 = S(ph) + c[H2] * S(2. * ph) + c[H3] * S(3. * ph) + c[H4] * S(4. * ph) + c[H5] * S(5. * ph);
    const float g = drive * (1.f - ea);
    float s = clipAsym(g * e * w1, c[CP], c[CN], c[CK]) * gate(e);
    s += clipAsym(g * c[AL] * el * S(phr), c[CP], c[CN], c[CK]) * gate(el);
    s += clipAsym(g * c[A2] * e3 * S(phr2), c[CP], c[CN], c[CK]) * gate(e3);
    if (en > 1e-4f) s += nl * en * bp.run(rng.next());
    dk(e, k); dk(el, kl); dk(e3, k3); dk(ea, ka); dk(ep1, kp1); dk(ep2, kp2); dk(en, kn);
    done(dt);
    return s * c[OUT];
  }
};

// ── Rim shot ─────────────────────────────────────────────────────────────────────────────────────────────────────
namespace rim {
enum { F, A = F + 3, T = A + 3, DRV = T + 3, CP = DRV + 3, CN, CK, GT, GC, GK, CL, CT, CF, CQ, TH, THT, THR, THF, OUT, N };
constexpr float kC[N] = {
    224.398f, 510.671f, 1095.49f,  // F: the bridged-T filters
    0.999426f, 2.17383f, 2.19434f,  // A: their ping levels
    0.0282459f, 0.00718831f, 0.00298435f,  // T: their ring time constants
    1.00114f, 1.00114f, 1.00114f,  // DRV: drive into the clipper (equal per accent: the clipper sits before the VCA)
    0.707495f, 0.653516f, 9.54499f,  // CP, CN, CK: the clipper (positive, negative, knee)
    0.0735805f, 0.545523f, 0.0604752f,  // GT, GC, GK: the VCA gate's decay and cut-off
    0.707055f, 0.00168135f, 3352.03f, 5.98254f,  // CL, CT, CF, CQ: noise click (level, decay, band-pass)
    0.182616f, 0.0124312f, 0.010557f, 44.9116f,  // TH, THT, THR, THF: the trigger's thump (level, decay, rise, Hz)
    0.864f};  // OUT
}  // namespace rim

struct Rim : Voice909 {
  const float* c = rim::kC;
  Ping res[3];
  float a[3] = {}, drive = 1.f, lvl = 1.f, eg = 0.f, kg = 0.f, ec = 0.f, kc = 0.f, click = 0.f, et = 0.f, kt = 0.f, etr = 0.f, ktr = 0.f, impulse = 0.f;
  double pht = 0.;
  float thf = 40.f, tr = 1.f;
  Cutoff gate;
  Biquad bp;

  /** p: Decay, Tone, Click, Transpose, accent. */
  void strike(const float* p, float sr) {
    using namespace rim;
    c = cOverride ? cOverride : kC;
    const float dt = 1.f / sr, dm = around(p[0], 3.f), hi = around(p[1], 2.f);
    tr = semis(p[3]);
    for (int i = 0; i < 3; i++) { res[i].set(c[F + i] * tr, c[T + i] * dm, sr); a[i] = c[A + i] * (i ? hi : 1.f / std::sqrt(hi)); }
    drive = atAccent(p[4], c + DRV);
    lvl = atAccent(p[4], kAccentLevel);  // the VCA's envelope height
    eg = 1.f; kg = decayFactor(c[GT] * dm, dt);
    gate.set(c[GC], c[GK]);
    ec = 1.f; kc = decayFactor(c[CT], dt);
    click = c[CL] * 2.f * p[2];
    bp.design(2, c[CF] * tr, c[CQ], sr); bp.reset();
    et = etr = 1.f; kt = decayFactor(c[THT], dt); ktr = decayFactor(c[THR], dt);
    thf = c[THF] * tr;
    pht = 0.25;
    impulse = sr / 44100.f;  // the ping's level does not follow the sample rate
    rng.setRate(sr);
    reseed();
    len = std::fmax(c[GT] * dm * (std::log(std::fmax(drive, 1.f)) + 5.f), 8.f * c[THT]);
    t = 0.;
    active = true;
  }

  float step(float dt) {
    using namespace rim;
    float s = 0.f;
    if (eg > c[GC] - 6.f * c[GK]) {
      float sum = 0.f;
      for (int i = 0; i < 3; i++) sum += a[i] * res[i].run(impulse);
      s = lvl * eg * gate(eg) * clipAsym(drive * sum, c[CP], c[CN], c[CK]);
    }
    impulse = 0.f;
    if (ec > 1e-4f) s += click * ec * bp.run(rng.next());
    pht += double(thf * dt);
    s += c[TH] * (et - etr) * sine()(pht);
    dk(eg, kg); dk(ec, kc); dk(et, kt); dk(etr, ktr);
    done(dt);
    return s * c[OUT];
  }
};

// ── Hand clap ────────────────────────────────────────────────────────────────────────────────────────────────────
namespace clap {
enum { BF, BQ, HF, HQ, GAP, WIN, LK, BT, TA = BT + 3, TT1 = TA + 3, TR, TB, TT2, LF, SATN, OUT, N };
constexpr float kC[N] = {
    994.286f, 1.7213f, 307.038f, 0.253461f,  // BF, BQ: the band-pass; HF, HQ: the high-pass
    0.0112066f, 0.0309522f, 0.0202174f,  // GAP: the sawtooth's period; WIN: the burst window (the tail starts when it closes); LK: the OTA's leak
    0.00285576f, 0.00268424f, 0.00377769f,  // BT: burst decay per accent v1/v2/v3
    0.976239f, 1.2203f, 1.89146f,  // TA: the bright tail's height per accent (v1/v3 from v2 by kAccentLevel)
    0.015902f, 0.00139786f,  // TT1: its decay; TR: the tail's rise
    0.607889f, 0.122512f, 115.309f,  // TB, TT2, LF: the dark tail's level, decay and low-pass
    1.59516f,  // SATN: the tail VCA's saturation knee
    1.5723f};  // OUT
}  // namespace clap

struct Clap : Voice909 {
  const float* c = clap::kC;
  float gap = 0.0112f, win = 0.0325f, eb = 0.f, kb = 0.f, er = 0.f, kr = 0.f, ea = 0.f, ka = 0.f, e2 = 0.f, k2 = 0.f, ta = 0.f, lvl = 1.f;
  int bursts = 0;
  Biquad bp, hp;
  float lpa = 0.f, lpz = 0.f;

  /** p: Decay, Tone, Spread, Transpose, accent. */
  void strike(const float* p, float sr) {
    using namespace clap;
    c = cOverride ? cOverride : kC;
    const float dt = 1.f / sr, dm = around(p[0], 3.f), fm = around(p[1], 2.f) * semis(p[3]);
    bp.design(2, c[BF] * fm, c[BQ], sr); bp.reset();
    hp.design(1, c[HF] * fm, c[HQ], sr); hp.reset();
    lpa = 1.f - std::exp(-6.2831853f * std::fmin(c[LF] * fm, 0.45f * sr) / sr); lpz = 0.f;
    gap = c[GAP] * (0.5f + p[2]);
    win = c[WIN];
    eb = 0.f; kb = decayFactor(atAccent(p[4], c + BT), dt);
    er = 1.f; kr = decayFactor(c[TR], dt);
    ta = atAccent(p[4], c + TA); ea = 1.f; ka = decayFactor(c[TT1] * dm, dt);
    e2 = 1.f; k2 = decayFactor(c[TT2] * dm, dt);
    lvl = atAccent(p[4], kAccentLevel);  // the bursts' level (the OTA's control current follows the accent)
    bursts = 0;
    rng.setRate(sr);
    reseed();
    len = win + c[TT2] * dm * (std::log(std::fmax(c[TB], 1.f)) + 9.f);
    t = 0.;
    active = true;
  }

  float step(float dt) {
    using namespace clap;
    // The sawtooth retriggers the OTA while the window is open; when it closes, the tail.
    if (t < win && t >= bursts * gap) { eb = 1.f; bursts++; }
    const float n = hp.run(bp.run(rng.next()));
    float s = t < win ? (eb + c[LK]) * n : 0.f;
    if (t >= win) {
      lpz += lpa * (n - lpz);
      s += (1.f - er) * (sat(ta * ea, c[SATN]) * n + c[TB] * e2 * lpz);
      dk(er, kr); dk(ea, ka); dk(e2, k2);
    }
    dk(eb, kb);
    done(dt);
    return s * lvl * c[OUT];
  }
};

}  // namespace ag909

#ifndef AG909_NO_RACK
#include <rack.hpp>

namespace ag909 {

/** The Rack side shared by the four: trigger and velocity inputs, an audio output, the voice stepped while it sounds,
 *  the Tape knob after it. `DRIVE` and `TAPE` are the module's last two params. */
template <class Voice, int NP>
struct Module909 : rack::engine::Module {
  Voice voice;
  Tape tape;
  rack::dsp::SchmittTrigger trigger;
  float p[8] = {};
  Module909() { sine(); }  // the table is built here, not at the first hit in process
  void configCommon() {
    configParam(NP - 2, 0.f, 2.f, 1.f, "Drive");
    configParam(NP - 1, 0.f, 1.f, 0.f, "Tape");
    configInput(0, "Trigger");
    configInput(1, "Velocity");
    configOutput(0, "Audio");
  }
  void process(const ProcessArgs& args) override {
    if (trigger.process(inputs[0].getVoltage(), 0.1f, 1.f)) {
      const float velocity = inputs[1].isConnected() ? rack::math::clamp(inputs[1].getVoltage() / 10.f, 0.f, 1.f) : 1.f;
      for (int i = 0; i < NP - 2; i++) p[i] = params[i].getValue();
      p[NP - 2] = params[NP - 2].getValue() + velocity - 1.f;  // the accent: 0 = v1, 0.5 = v2, 1 = v3
      voice.seed = voice.seed * 1664525u + 1013904223u;       // a new noise seed per hit
      voice.strike(p, args.sampleRate);
    }
    const float s = voice.active ? voice.step(args.sampleTime) : 0.f;
    outputs[0].setVoltage(5.f * tape.process(s, params[NP - 1].getValue(), args.sampleRate));
  }
};

struct Sd909 : Module909<Snare, 8> {
  enum { TUNE, TONE, SNAPPY, DECAY, SWEEP, TRANSPOSE, DRIVE, TAPE, NUM_PARAMS };
  Sd909() {
    config(NUM_PARAMS, 2, 1, 0);
    configParam(TUNE, 0.f, 1.f, 0.5f, "Tune");
    configParam(TONE, 0.f, 1.f, 0.5f, "Tone");
    configParam(SNAPPY, 0.f, 1.f, 0.5f, "Snappy");
    configParam(DECAY, 0.f, 1.f, 0.5f, "Decay");
    configParam(SWEEP, 0.f, 1.f, 0.5f, "Sweep");
    configParam(TRANSPOSE, -24.f, 24.f, 0.f, "Transpose", " st");
    configCommon();
  }
};

struct Tom909 : Module909<Tom, 8> {
  enum { TUNE, DECAY, DRUM, SWEEP, ATTACK, TRANSPOSE, DRIVE, TAPE, NUM_PARAMS };
  Tom909() {
    config(NUM_PARAMS, 2, 1, 0);
    configParam(TUNE, 0.f, 1.f, 0.5f, "Tune");
    configParam(DECAY, 0.f, 1.f, 0.5f, "Decay");
    configSwitch(DRUM, 0.f, 2.f, 1.f, "Drum", {"Low", "Mid", "High"});
    configParam(SWEEP, 0.f, 1.f, 0.5f, "Sweep");
    configParam(ATTACK, 0.f, 1.f, 0.5f, "Attack");
    configParam(TRANSPOSE, -24.f, 24.f, 0.f, "Transpose", " st");
    configCommon();
  }
};

struct Rim909 : Module909<Rim, 6> {
  enum { DECAY, TONE, CLICK, TRANSPOSE, DRIVE, TAPE, NUM_PARAMS };
  Rim909() {
    config(NUM_PARAMS, 2, 1, 0);
    configParam(DECAY, 0.f, 1.f, 0.5f, "Decay");
    configParam(TONE, 0.f, 1.f, 0.5f, "Tone");
    configParam(CLICK, 0.f, 1.f, 0.5f, "Click");
    configParam(TRANSPOSE, -24.f, 24.f, 0.f, "Transpose", " st");
    configCommon();
  }
};

struct Clap909 : Module909<Clap, 6> {
  enum { DECAY, TONE, SPREAD, TRANSPOSE, DRIVE, TAPE, NUM_PARAMS };
  Clap909() {
    config(NUM_PARAMS, 2, 1, 0);
    configParam(DECAY, 0.f, 1.f, 0.5f, "Decay");
    configParam(TONE, 0.f, 1.f, 0.5f, "Tone");
    configParam(SPREAD, 0.f, 1.f, 0.5f, "Spread");
    configParam(TRANSPOSE, -24.f, 24.f, 0.f, "Transpose", " st");
    configCommon();
  }
};

}  // namespace ag909
#endif
