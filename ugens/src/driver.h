// Runs one of the voices' Rack modules (ugens/dsp, compiled unchanged against ugens/rack/rack.hpp) one sample at a
// time, the way Rack would: a trigger voltage on input 0, velocity on input 1 (909s), the params, process(), and the
// output voltage scaled back from the module's +-5 V to +-1 exactly as Audiogrid does. Shared by the SuperCollider UGens and tools/ref.cc, so the
// null test compares exactly this path.
#pragma once
#include <rack.hpp>
#include "../dsp/drums808.h"
#include "../dsp/bd909.h"
#include "../dsp/cym909.h"
#include "voices.h"

namespace slag {

template <class M, int NP, bool VEL>
struct Driver {
  M m;
  rack::engine::Module::ProcessArgs args;
  Driver() {
    // Rack's trigger starts UNINITIALIZED and would ignore a hit on the very first sample; seed it LOW so it fires.
    m.trigger.process(0.f, 0.1f, 1.f);
    if (VEL) m.inputs[1].connected = true;
  }
  void setRate(float sr) {
    args.sampleRate = sr;
    args.sampleTime = 1.f / sr;
  }
  /** params: NP values in the module's order. vel: 0-1 (909s only). */
  void setParams(const float* p, float vel) {
    for (int k = 0; k < NP; k++) m.params[k].setValue(p[k]);
    if (VEL) m.inputs[1].setVoltage(10.f * vel);
  }
  float tick(float trig) {
    m.inputs[0].setVoltage(trig > 0.f ? 10.f : 0.f);
    m.process(args);
    return m.outputs[0].getVoltage() / 5.f;  // as Audiogrid's audio-out (kAudioVolts), not * 0.2f: rounds differently
  }
};

/** Builds the shared tables (909 sine, 909 kick wave) outside the audio thread. */
inline void warm() {
  ag909::sine();
  agbd909::Bd909::waveTable();
}

}  // namespace slag
