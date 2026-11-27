// audiogrid: the 909's digital voices as Drum Machine engines (#1069): closed hat (`ag-ch909`, engine `ch-909`), open hat
// (`ag-oh909`, `oh-909`), crash (`ag-crash909`, `crash-909`) and ride (`ag-ride909`, `ride-909`).
//
// The 909 plays these from 6-bit PCM ROMs (service notes p. 5, native/drumfit/reference/tr909-circuit.md): an address
// counter clocked at ~30 kHz reads the ROM into a latch and a resistor D/A, with no interpolation, then a VCA. The
// crash's and ride's Tune move the clock, so pitch and length change together and the steps and their images move with
// it. The ROM data was compressed before it was stored, so the D/A's output has a flat envelope; the VCA gives it one:
// - hats: the decay capacitor (CH/OH Decay, the 909's knobs), the gain max(exp(-t / tau) - cut, 0) / (1 - cut) + leak
//   (the transistor's cut-off and a floor that never shuts), over the ROM's own envelope table;
// - crash and ride: the ROM address itself (anti-log tapered), an envelope table over the address, so it stretches with
//   Tune.
// The ROMs (cym909_rom.h) are built from real 909 recordings and spectrally corrected against GoldBaby's Tape909 raw
// samples; the clock ratios, tables, decays and accents are fitted to them (native/drumfit/cym909). Open hat, crash and
// ride: the TNN1T1S Ghost recordings (MIT; the author's own 909). The closed hat, a separate ROM on the 909 that Ghost did
// not record: 909 hi-hat recordings by Janne G:son Berg (CC BY 4.0, via freesound.org/people/altemark; #1072).
//
// The D/A's hold is rendered 4x oversampled and averaged per output sample (the steps stay, their images above the
// host's Nyquist fold back less). Params: hats 0 Decay (909 knob, 0-1 = positions 1-11), crash/ride 0 Tune (909 knob);
// then 1 Transpose (semitones, the clock), 2 Drive (accent at full velocity: 0 = v1, 1 = v2), 3 Tape. Inputs 0 trigger,
// 1 velocity (0-10 V); output 0 audio (+-5 V). Define AG909_NO_RACK to compile without the Rack SDK.
#pragma once
#include <cmath>
#include <cstdint>
#include "drums909.h"
#include "cym909_rom.h"

namespace agcym909 {
using ag909::atKnob;
using ag909::semis;

struct Rom {
  const int8_t* data;
  int len;
  const float* envDb;
  float accentDb;
};
inline const Rom& romOf(int which) {
  static const Rom roms[4] = {{kChRom, kChLen, kChEnv, kChAccentDb},
                              {kOhRom, kOhLen, kOhEnv, kOhAccentDb},
                              {kCrashRom, kCrashLen, kCrashEnv, kCrashAccentDb},
                              {kRideRom, kRideLen, kRideEnv, kRideAccentDb}};
  return roms[which];
}

constexpr float kPos5[5] = {1.f, 3.f, 6.f, 9.f, 11.f}, kPos3[3] = {1.f, 6.f, 11.f};
constexpr float kOut = 0.8f;  // peak ~4 V at the defaults, like the other 909 voices

/** One digital voice. `which`: 0 closed hat, 1 open hat, 2 crash, 3 ride. */
struct Digital {
  int which = 0;
  bool active = false;
  uint32_t seed = 0;  // unused (no noise), for Module909
  const Rom* rom = nullptr;
  double pos = 0., inc = 0.;  // ROM address, per quarter output sample
  float envGain[kEnvPoints] = {};
  float vca = 1.f, vcaK = 1.f, cut = 0.f, leak = 0.f, lvl = 1.f;
  bool hat = false;

  /** p: Decay (hats) or Tune (cymbals), Transpose, accent. */
  void strike(const float* p, float sr) {
    rom = &romOf(which);
    hat = which < 2;
    for (int i = 0; i < kEnvPoints; i++) envGain[i] = std::pow(10.f, rom->envDb[i] / 20.f);
    float ratio = 1.f;
    if (hat) {
      const float tau = atKnob(p[0], kPos5, which == 0 ? kChTau : kOhTau, 5, true);
      vca = 1.f;
      vcaK = std::exp(-1.f / (tau * sr));
      cut = which == 0 ? kChCut : kOhCut;
      leak = std::pow(10.f, (which == 0 ? kChLeakDb : kOhLeakDb) / 20.f);
    } else {
      ratio = atKnob(p[0], kPos3, which == 2 ? kCrashRatio : kRideRatio, 3, true);
    }
    inc = double(kRomRate * ratio * semis(p[1])) / (4. * sr);
    // the accent: 0 = v1, 1 = v2 (the samples' two), geometric beyond
    lvl = kOut * std::pow(10.f, rom->accentDb * (std::fmax(p[2], 0.f) - 1.f) / 20.f);
    pos = 0.;
    active = true;
  }

  /** The envelope table at the current address (points at (i / (N - 1))^2 of the length). */
  float table() const {
    const float u = std::sqrt(float(pos) / rom->len) * (kEnvPoints - 1);
    const int i = std::min(int(u), kEnvPoints - 2);
    return envGain[i] + (envGain[i + 1] - envGain[i]) * (u - i);
  }

  float step(float) {
    float sum = 0.f;
    for (int k = 0; k < 4; k++) {
      const int a = int(pos);
      if (a >= rom->len) { active = false; break; }
      sum += float(rom->data[a]) + 0.5f;
      pos += inc;
    }
    float g = table();
    if (hat) {
      g *= std::fmax(vca - cut, 0.f) / (1.f - cut) + leak;
      vca *= vcaK;
    }
    return sum * (1.f / (4.f * 31.5f)) * g * lvl;
  }
};

}  // namespace agcym909

#ifndef AG909_NO_RACK
namespace agcym909 {

template <int W>
struct DigitalModule : ag909::Module909<Digital, 4> {
  enum { KNOB, TRANSPOSE, DRIVE, TAPE, NUM_PARAMS };
  DigitalModule() {
    voice.which = W;
    config(NUM_PARAMS, 2, 1, 0);
    configParam(KNOB, 0.f, 1.f, 0.5f, W < 2 ? "Decay" : "Tune");
    configParam(TRANSPOSE, -24.f, 24.f, 0.f, "Transpose", " st");
    configCommon();
  }
};
using Ch909 = DigitalModule<0>;
using Oh909 = DigitalModule<1>;
using Crash909 = DigitalModule<2>;
using Ride909 = DigitalModule<3>;

}  // namespace agcym909
#endif
