// audiogrid: the Tape knob shared by the 909 voices (bd909.h, drums909.h): GoldBaby's Ampex 351 passes on the Tape909
// pack, fitted on the kick's 125 raw/tape/tapesat sets (native/drumfit/tape909, docs/devlog/2026-10-24-feat-kick-909-tape.md).
// The linear part is the measured raw->tape transfer function as six biquads; around it a soft saturator x/(1+|x|) with a
// bias, and for tapesat a high-shelf emphasis before it and the inverse after. Knob 0 = off (no cost), 0.5 = `_tape`,
// 1 = `_tapesat`: 0-0.5 brings in the EQ and the light saturation, 0.5-1 raises the drive and the emphasis.
// The saturator's input scale assumes the voice's peak is ~1 (the 909 voices peak at 0.8-0.85 at their defaults).
#pragma once
#include <cmath>

namespace agtape909 {

/** A biquad (RBJ cookbook), transposed direct form II. */
struct Biquad {
  float b0 = 1.f, b1 = 0.f, b2 = 0.f, a1 = 0.f, a2 = 0.f, z1 = 0.f, z2 = 0.f;
  float run(float x) {
    const float y = b0 * x + z1;
    z1 = b1 * x - a1 * y + z2;
    z2 = b2 * x - a2 * y;
    return y;
  }
  void reset() { z1 = z2 = 0.f; }
  void set(float c0, float c1, float c2, float d0, float d1, float d2) { b0 = c0 / d0; b1 = c1 / d0; b2 = c2 / d0; a1 = d1 / d0; a2 = d2 / d0; }
  /** kind 0 low-pass, 1 high-pass, 2 band-pass (peak gain 1). */
  void design(int kind, float f, float q, float sr) {
    const float w = 6.2831853f * std::fmin(f, 0.45f * sr) / sr, al = std::sin(w) / (2.f * q), c = std::cos(w);
    if (kind == 0) set((1.f - c) / 2.f, 1.f - c, (1.f - c) / 2.f, 1.f + al, -2.f * c, 1.f - al);
    else if (kind == 1) set((1.f + c) / 2.f, -(1.f + c), (1.f + c) / 2.f, 1.f + al, -2.f * c, 1.f - al);
    else set(al, 0.f, -al, 1.f + al, -2.f * c, 1.f - al);
  }
  void highPass(float f, float q, float sr) { design(1, f, q, sr); }
  void highPass1(float f, float sr) {
    const float k = std::exp(-6.2831853f * f / sr);
    set((1.f + k) / 2.f, -(1.f + k) / 2.f, 0.f, 1.f, -k, 0.f);
  }
  void peak(float f, float db, float q, float sr) {
    const float A = std::pow(10.f, db / 40.f), w = 6.2831853f * f / sr, al = std::sin(w) / (2.f * q), c = std::cos(w);
    set(1.f + al * A, -2.f * c, 1.f - al * A, 1.f + al / A, -2.f * c, 1.f - al / A);
  }
  void highShelf(float f, float db, float q, float sr) {
    const float A = std::pow(10.f, db / 40.f), w = 6.2831853f * std::fmin(f, 0.45f * sr) / sr, al = std::sin(w) / (2.f * q), c = std::cos(w),
                s = 2.f * std::sqrt(A) * al;
    set(A * ((A + 1.f) + (A - 1.f) * c + s), -2.f * A * ((A - 1.f) + (A + 1.f) * c), A * ((A + 1.f) + (A - 1.f) * c - s),
        (A + 1.f) - (A - 1.f) * c + s, 2.f * ((A - 1.f) - (A + 1.f) * c), (A + 1.f) - (A - 1.f) * c - s);
  }
};

// Tape EQ (at the `_tape` point): 2-pole high-pass (Hz, Q), 1-pole high-pass (Hz), three peaks and a high shelf (Hz, dB, Q).
// The low end (high-passes, the head bump) is fitted to the transfer function, the peaks and shelf to the band levels.
constexpr float kTapeHp2[2] = {13.368f, 4.f}, kTapeHp1 = 80.f;
constexpr float kTapeEq[4][3] = {{23.17f, 10.773f, 0.54f}, {1093.97f, -3.171f, 4.f}, {3052.78f, -3.925f, 0.626f}, {15314.9f, 4.606f, 0.499f}};
// Saturation: drive and bias at `_tape` and `_tapesat` (input peak ~1); tapesat's emphasis (dB, Hz).
constexpr float kTapeDrive = 0.5628f, kTapeBias = 0.1258f, kSatDrive = 12.391f, kSatBias = -0.3682f, kSatEmph = 6.775f, kSatEmphF = 7516.f;

/** The Tape knob's processing: call `process(x, knob, sr)` per sample; off (knob 0) costs nothing. */
struct Tape {
  float at = -1.f, rate = 0.f, drive = 0.f, bias = 0.f, sat0 = 0.f, makeup = 1.f;
  bool emph = false;
  Biquad eq[6], pre, de;

  /** The filters and saturator for knob `k` (0-0.5: EQ and light drive in; 0.5-1: drive and emphasis up). */
  void set(float k, float sr) {
    const float amt = std::fmin(2.f * k, 1.f), u = std::fmax(2.f * k - 1.f, 0.f);
    eq[0].highPass(kTapeHp2[0] * amt + 0.01f, 0.7071f + (kTapeHp2[1] - 0.7071f) * amt, sr);
    eq[1].highPass1(kTapeHp1 * amt + 0.01f, sr);
    for (int i = 0; i < 3; i++) eq[2 + i].peak(kTapeEq[i][0], kTapeEq[i][1] * amt, kTapeEq[i][2], sr);
    eq[5].highShelf(kTapeEq[3][0], kTapeEq[3][1] * amt, kTapeEq[3][2], sr);
    drive = k <= 0.5f ? kTapeDrive * amt : kTapeDrive * std::pow(kSatDrive / kTapeDrive, u);
    bias = k <= 0.5f ? kTapeBias * amt : kTapeBias + (kSatBias - kTapeBias) * u;
    sat0 = bias / (1.f + std::fabs(bias));
    // A peak of 1 (the raw voice's) stays 1: the knob saturates and compresses without a jump in peak level.
    const float top = drive + bias;
    makeup = drive > 1e-6f ? 1.f / (top / (1.f + std::fabs(top)) - sat0) : 1.f;
    emph = u > 0.f;
    if (emph) { pre.highShelf(kSatEmphF, kSatEmph * u, 0.6f, sr); de.highShelf(kSatEmphF, -kSatEmph * u, 0.6f, sr); }
    at = k;
    rate = sr;
  }

  float run(float x) {
    if (emph) x = pre.run(x);
    const float v = drive * x + bias;
    float y = (v / (1.f + std::fabs(v)) - sat0) * makeup;
    if (emph) y = de.run(y);
    for (Biquad& q : eq) y = q.run(y);
    return y;
  }

  /** `x` through the tape at knob `k` (re-designed on a change of 0.001 or more: automation would otherwise redo it
   *  every sample); at 0 the filters are cleared and `x` passes. */
  float process(float x, float k, float sr) {
    if (k > 0.f) {
      if (at < 0.f || std::fabs(k - at) >= 0.001f || sr != rate) set(k, sr);
      return run(x);
    }
    if (at >= 0.f) {
      for (Biquad& q : eq) q.reset();
      pre.reset();
      de.reset();
      at = -1.f;
    }
    return x;
  }
};

}  // namespace agtape909
