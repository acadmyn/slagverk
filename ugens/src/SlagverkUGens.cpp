// slagverk's UGens: the drum voices of ugens/dsp (unchanged) as SuperCollider plugins.
// Each UGen does what the original host does per sample: strike the voice on a trigger (params read at that moment),
// then step it while it sounds, through the Tape stage. Output is the voice's own level (peak ~0.8 at the defaults).
#define AG909_NO_RACK
#include "SC_PlugIn.hpp"
#include "../dsp/drums808.h"

static InterfaceTable* ft;

namespace {

/** One 808 voice: input 0 trigger (audio rate, fires on a rise above 0), inputs 1..NP the voice's params,
 *  input NP+1 Tape (0 = off). */
template <class Voice, int NP>
struct Slag808 : public SCUnit {
  Voice voice;
  agtape909::Tape tape;
  float prev = 0.f;

  Slag808() {
    set_calc_function<Slag808, &Slag808::next>();
    out0(0) = 0.f;  // no state is touched here: the first block handles a trigger on sample 0
  }

  void next(int n) {
    const float* trig = in(0);
    float* o = out(0);
    const float sr = float(sampleRate()), dt = float(sampleDur());
    const float tk = in0(NP + 1);
    for (int i = 0; i < n; i++) {
      const float t = trig[i];
      if (t > 0.f && prev <= 0.f) {
        float p[NP];
        for (int k = 0; k < NP; k++) p[k] = in0(1 + k);
        voice.strike(p, sr);
      }
      prev = t;
      o[i] = voice.active ? tape.process(voice.step(dt), tk, sr) : 0.f;
    }
  }
};

struct SlagBd808 : Slag808<ag808::Bd808, 6> {};

}  // namespace

PluginLoad(Slagverk) {
  ft = inTable;
  ag909::sine();  // build the shared table here, not in the audio thread
  registerUnit<SlagBd808>(ft, "SlagBd808", false);
}
