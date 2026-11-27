// audiogrid: the 909 kick (Drum Machine engine `kick-909`, "909 BD"), our own module. Fitted to GoldBaby's Tape909 samples
// (the raw "orig" set: Tune, Attack, Decay at 909 knob positions 1/3/6/9/11, three accent levels) and laid out like the
// TR-909 bass drum circuit (service notes, voicing board): a VCO reset by the trigger whose pitch falls from ~260 Hz to
// 53 Hz with Tune setting the fall time (ENV3), its triangle shaped by the diode pair (stored here as the measured
// single cycle, 48 harmonics), the trigger's decaying offset and a little noise into the transistor VCA (ENV1: a hold,
// an exponential decay and the VCA's cut-off, which the accent level moves), the VCA's asymmetric limiting, the attack
// pulse summed after it, and the output coupling (1.1 Hz high-pass). docs/devlog/2026-10-23-feat-kick-909.md.
//
// Params: 0 Tune (909, 0-1), 1 Attack (0-1), 2 Decay (0-1), 3 Drive (0 = accent v1, 0.5 = v2, 1 = v3, up to 2 beyond),
// 4 Snap (seconds skipped at the start: GoldBaby's trim is 0.5 ms), 5 Transpose (semitones), 6 Tape (0 = raw, 0.5 =
// GoldBaby's `_tape` pass, 1 = `_tapesat`). Inputs: 0 trigger, 1 velocity (0-10 V; the accent is Drive + velocity - 1, so
// full velocity plays Drive). Output 0: audio (+-5 V).
//
// Tape: fitted to GoldBaby's 125 raw/tape/tapesat sets (Ampex 351), shared with the other 909 voices (tape909.h,
// docs/devlog/2026-10-24-feat-kick-909-tape.md).
#pragma once
#include <rack.hpp>
#include <cmath>
#include <cstdint>
#include "tape909.h"

namespace agbd909 {

constexpr int kPositions = 5;
constexpr float kPos[kPositions] = {1.f, 3.f, 6.f, 9.f, 11.f};
// Per Tune position: end pitch (Hz), start pitch (Hz), fall time constant (s).
constexpr float kPitch[kPositions][3] = {
    {52.960927f, 251.588296f, 0.00726160476f},
    {52.9220633f, 261.755652f, 0.00917544593f},
    {52.9556413f, 268.070254f, 0.0132224492f},
    {53.0187328f, 271.689697f, 0.0248677485f},
    {52.9604962f, 271.91681f, 0.0301829095f}};
// Per Decay position: hold (s), decay time constant (s), corner softness (s).
constexpr float kEnv[kPositions][3] = {
    {0.0600298744f, 0.0104079944f, 0.00222445969f},
    {0.0586165187f, 0.0238518106f, 0.00570540242f},
    {0.0409503941f, 0.060487031f, 8.31383141e-05f},
    {0.0217928024f, 0.115011607f, 0.00307150073f},
    {0.00455142831f, 0.139122647f, 0.000401776403f}};
// Per Attack position: attack pulse level.
constexpr float kClick[kPositions] = {0.043032118f, 0.0476218065f, 0.0579192174f, 0.0804524167f, 0.0887125767f};
// Per accent level v1, v2, v3: drive into the VCA and envelope voltage against its cut-off.
constexpr float kDrive[3] = {0.568448993f, 0.88248121f, 1.18372376f};
constexpr float kAccent[3] = {0.5f, 1.f, 1.6f};
constexpr float kPhase0 = -0.136540984f, kPulseWidth = 0.00198754195f, kPulseCorner = 11800.6528f;
constexpr float kShapePos = 1.01845827f, kShapeNeg = 0.884042147f, kKneePos = 4.7001915f, kKneeNeg = 22.6195311f;
constexpr float kHighPass = 1.11657614f, kOffset = 0.293993867f, kOffsetTime = 0.0999603862f;
constexpr float kCutoff = 0.02f, kCutoffKnee = 0.00133333333f;
constexpr float kNoise = 0.000599972888f, kNoiseCorner = 11108.1571f;
// The shaped triangle's harmonics 1-48 (real, imaginary), fundamental = 1 with phase 0 = -sin.
constexpr float kWaveRe[48] = {6.18868348e-17f, 0.0582133876f, 0.00888110985f, 0.018140759f, 0.00216809938f, 0.00766688828f, -0.00234375165f, 4.67217736e-05f, 0.0024552321f, -0.00132751404f, -0.00029339647f, 0.000160489055f, 0.000950959023f, 0.000166493715f, -0.000535976124f, 0.000653260848f, 0.000568600246f, -0.000237192071f, -0.000248766312f, 0.000269680239f, 0.000251942599f, -0.000270445318f, -0.000159893734f, 0.000219216047f, 9.14614201e-05f, -0.000189476543f, -6.62032457e-05f, 0.000135647935f, 2.94924911e-06f, -0.000136924853f, -2.20598701e-05f, 5.46360161e-05f, -4.19645926e-05f, -7.6893834e-05f, -4.55363184e-06f, -9.47879471e-06f, -6.15335695e-05f, -3.76216405e-05f, -1.04614939e-05f, -5.15783676e-05f, -5.70619664e-05f, -3.99895151e-06f, -1.6625713e-05f, -7.47011801e-05f, -3.76295555e-05f, 1.32087171e-05f, -3.34770944e-05f, -8.3718545e-05f};
constexpr float kWaveIm[48] = {1.f, -0.00926806804f, 0.0454852386f, -0.000471059719f, -0.0108012868f, -0.00295892501f, -0.0100339806f, 0.00053328919f, 0.00113254065f, -0.000785952677f, 1.46319744e-06f, 0.000284578744f, 0.000247485127f, -0.000694328645f, -0.00034591339f, -4.02484547e-05f, -0.000278590906f, -0.0002988073f, -0.000132073312f, -9.20535305e-05f, -0.000265109188f, -0.000132412474f, 1.98143012e-05f, -0.000165207986f, -0.000208592003f, -6.31204547e-06f, 2.4391498e-05f, -0.000179612914f, -0.000167869962f, 4.85311367e-05f, 1.00569426e-05f, -0.000181784455f, -0.000110004234f, 7.11170811e-05f, -1.39316682e-05f, -0.000160036672f, -5.89971799e-05f, 7.2709983e-05f, -2.6519423e-05f, -0.000120711324f, -1.52335989e-05f, 5.92004135e-05f, -3.55771287e-05f, -8.15877735e-05f, 6.58587612e-07f, 3.89770346e-05f, -3.30440692e-05f, -4.82552943e-05f};

inline float softplus(float x) { return x > 0.f ? x + std::log1p(std::exp(-x)) : std::log1p(std::exp(x)); }
/** A fitted value at a 909 knob position (knob 0-1 = positions 1-11), linear or (times) logarithmic. */
inline float atKnob(float k, const float* v, int stride, bool log) {
  const float p = 1.f + 10.f * std::fmin(std::fmax(k, 0.f), 1.f);
  int i = 0;
  while (i < kPositions - 2 && p > kPos[i + 1]) i++;
  const float u = (p - kPos[i]) / (kPos[i + 1] - kPos[i]), a = v[i * stride], b = v[(i + 1) * stride];
  return log ? a * std::pow(b / a, u) : a + (b - a) * u;
}
/** Drive or envelope voltage at an accent (0 = v1, 0.5 = v2, 1 = v3; geometric between and beyond). */
inline float atAccent(float a, const float* v) {
  a = std::fmax(a, 0.f);
  return a <= 0.5f ? v[0] * std::pow(v[1] / v[0], a / 0.5f) : v[1] * std::pow(v[2] / v[1], (a - 0.5f) / 0.5f);
}

struct Bd909 : rack::engine::Module {
  enum { TUNE, ATTACK, DECAY, DRIVE, SNAP, TRANSPOSE, TAPE, NUM_PARAMS };
  static constexpr int kTable = 4096;
  /** One period of the wave, the same for every instance: built once (it took ~4.6 ms per kick added, #833). */
  static const float* waveTable() {
    static float w[kTable + 1];
    static bool built = false;
    if (!built) {
      for (int i = 0; i <= kTable; i++) {
        const double ph = double(i) / kTable;
        double s = 0.;
        for (int h = 1; h <= 48; h++) s += kWaveRe[h - 1] * std::cos(6.283185307179586 * h * ph) - kWaveIm[h - 1] * std::sin(6.283185307179586 * h * ph);
        w[i] = float(s);
      }
      built = true;
    }
    return w;
  }
  const float* table = waveTable();
  rack::dsp::SchmittTrigger trigger;
  bool active = false;
  double t = 0., phase = 0.;
  float x1 = 0.f, x2 = 0.f, y1 = 0.f, y2 = 0.f, noise = 0.f, hx = 0.f, hy = 0.f;
  uint32_t seed = 0x9091u;
  // The hit's constants, set at the trigger.
  float fe = 53.f, f0 = 260.f, tp = 0.013f, hold = 0.04f, tau = 0.06f, soft = 0.001f, hold0 = 0.f, click = 0.05f, drive = 1.f,
        accent = 1.f, norm = 1.f;
  // Per sample rate: the attack pulse's low-pass (RBJ, Q 0.707), the noise's one-pole low-pass, the output high-pass.
  float rate = 0.f, b0 = 0.f, b1 = 0.f, a1 = 0.f, a2 = 0.f, an = 0.f, ah = 0.f;
  agtape909::Tape tape;

  Bd909() {
    config(NUM_PARAMS, 2, 1, 0);
    configParam(TUNE, 0.f, 1.f, 0.5f, "Tune");
    configParam(ATTACK, 0.f, 1.f, 0.5f, "Attack");
    configParam(DECAY, 0.f, 1.f, 0.5f, "Decay");
    configParam(DRIVE, 0.f, 2.f, 1.f, "Drive");
    configParam(SNAP, 0.f, 0.001f, 0.0005f, "Snap", " ms", 0.f, 1000.f);
    configParam(TRANSPOSE, -24.f, 24.f, 0.f, "Transpose", " st");
    configParam(TAPE, 0.f, 1.f, 0.f, "Tape");
    configInput(0, "Trigger");
    configInput(1, "Velocity");
    configOutput(0, "Audio");
  }

  float gauss() {
    // Two uniforms (xorshift32) into a normal sample (Box-Muller): the noise in the VCA.
    auto u = [this] { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return (seed >> 8) * (1.f / 16777216.f) + 1e-7f; };
    const float a = u(), b = u();
    return std::sqrt(-2.f * std::log(a)) * std::cos(6.2831853f * b);
  }

  void strike(float velocity) {
    const float tune = params[TUNE].getValue(), decay = params[DECAY].getValue();
    const float tr = std::pow(2.f, params[TRANSPOSE].getValue() / 12.f);
    fe = atKnob(tune, &kPitch[0][0], 3, false) * tr;
    f0 = atKnob(tune, &kPitch[0][1], 3, false) * tr;
    tp = atKnob(tune, &kPitch[0][2], 3, true);
    hold = atKnob(decay, &kEnv[0][0], 3, false);
    tau = atKnob(decay, &kEnv[0][1], 3, true);
    soft = std::fmax(atKnob(decay, &kEnv[0][2], 3, false), 1e-5f);
    hold0 = soft * std::log1p(std::exp(-hold / soft));
    click = atKnob(params[ATTACK].getValue(), kClick, 1, false);
    const float a = params[DRIVE].getValue() + velocity - 1.f;
    drive = atAccent(a, kDrive);
    accent = atAccent(a, kAccent);
    norm = kCutoffKnee * softplus((accent - kCutoff) / kCutoffKnee);
    t = 0.;
    phase = kPhase0;
    x1 = x2 = y1 = y2 = 0.f;
    active = true;
  }

  void setRate(float sr) {
    rate = sr;
    const float w = 6.2831853f * kPulseCorner / sr, al = std::sin(w) / (2.f * 0.707f), c = std::cos(w);
    b0 = (1.f - c) / 2.f / (1.f + al); b1 = (1.f - c) / (1.f + al); a1 = -2.f * c / (1.f + al); a2 = (1.f - al) / (1.f + al);
    an = std::exp(-6.2831853f * kNoiseCorner / sr);
    ah = std::exp(-6.2831853f * kHighPass / sr);
  }

  float step(float dt) {
    const float tf = float(t);
    const float f = fe + (f0 - fe) * std::exp(-tf / tp);
    phase += f * dt;
    phase -= std::floor(phase);
    const float p = float(phase) * kTable;
    const int j = int(p);
    const float wave = table[j] + (table[j + 1] - table[j]) * (p - j);
    const float xin = tf < kPulseWidth ? 1.f : 0.f;
    const float pulse = b0 * xin + b1 * x1 + b0 * x2 - a1 * y1 - a2 * y2;
    x2 = x1; x1 = xin; y2 = y1; y1 = pulse;
    noise = (1.f - an) * gauss() + an * noise;
    const float sig = wave - kOffset * std::exp(-tf / kOffsetTime) + kNoise * noise;
    const float env = std::exp(-(soft * softplus((tf - hold) / soft) - hold0) / tau) * accent;
    const float gain = kCutoffKnee * softplus((env - kCutoff) / kCutoffKnee) / norm;
    const float y = drive * gain * sig;
    float s = y > 0.f ? kShapePos * y / std::pow(1.f + std::pow(y / kShapePos, kKneePos), 1.f / kKneePos)
                      : kShapeNeg * y / std::pow(1.f + std::pow(-y / kShapeNeg, kKneeNeg), 1.f / kKneeNeg);
    s -= click * pulse * drive;
    t += dt;
    if (tf > 4.f) active = false;
    return s;
  }

  void process(const ProcessArgs& args) override {
    if (args.sampleRate != rate) setRate(args.sampleRate);
    if (trigger.process(inputs[0].getVoltage(), 0.1f, 1.f)) {
      strike(inputs[1].isConnected() ? rack::math::clamp(inputs[1].getVoltage() / 10.f, 0.f, 1.f) : 1.f);
      // Snap: skip the first part of the hit (the samples start ~0.5 ms in).
      const int skip = int(params[SNAP].getValue() * args.sampleRate + 0.5f);
      for (int i = 0; i < skip; i++) step(args.sampleTime);
    }
    float s = active ? step(args.sampleTime) : 0.f;
    // The output coupling (1-pole high-pass).
    const float o = (1.f + ah) / 2.f * (s - hx) + ah * hy;
    hx = s; hy = o;
    // Tape after the output coupling (GoldBaby recorded the 909's output onto the Ampex). Off at 0: no cost.
    outputs[0].setVoltage(5.f * tape.process(o, params[TAPE].getValue(), args.sampleRate));
  }
};

}  // namespace agbd909
