// slagverk's UGens: every voice in voices.h as a SuperCollider plugin. Inputs: 0 trigger (audio rate, fires on a rise
// above 0), then velocity (909s, 0-1), then the module's params in its own order. Params and velocity are read once per
// block; the voices only read them when a trigger fires (and Tape every sample).
#include "SC_PlugIn.hpp"
#include "driver.h"

static InterfaceTable* ft;

namespace {

template <class M, int NP, bool VEL>
struct SlagUnit : public SCUnit {
  slag::Driver<M, NP, VEL> d;
  SlagUnit() {
    d.setRate(float(sampleRate()));
    set_calc_function<SlagUnit, &SlagUnit::next>();
    out0(0) = 0.f;  // no state is touched here: the first block handles a trigger on sample 0
  }
  void next(int n) {
    constexpr int first = VEL ? 2 : 1;
    float p[NP];
    for (int k = 0; k < NP; k++) p[k] = in0(first + k);
    d.setParams(p, VEL ? in0(1) : 1.f);
    const float* trig = in(0);
    float* o = out(0);
    for (int i = 0; i < n; i++) o[i] = d.tick(trig[i]);
  }
};

#define SLAG_DECLARE(NAME, MODULE, NP, VEL) \
  struct NAME : SlagUnit<MODULE, NP, VEL> {};
SLAG_VOICES(SLAG_DECLARE)

}  // namespace

PluginLoad(Slagverk) {
  ft = inTable;
  slag::warm();
#define SLAG_REGISTER(NAME, MODULE, NP, VEL) registerUnit<NAME>(ft, #NAME, false);
  SLAG_VOICES(SLAG_REGISTER)
}
