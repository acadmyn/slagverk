// The 909 digital voices of native/rack-host/cym909.h, natively, for check.py (ctypes):
//   c++ -O2 -std=c++17 -shared -fPIC -I native/rack-host -o $DRUMFIT_OUT/cym909/rendercym.so native/drumfit/cym909/render.cc
// Voices: 0 closed hat, 1 open hat, 2 crash, 3 ride; p: Decay or Tune, Transpose, accent (0 = v1, 1 = v2).
#define AG909_NO_RACK
#include "../ugens/dsp/cym909.h"
using namespace agcym909;

extern "C" int agcym_render(int voice, float sr, int n, const float* p, float* out) {
  Digital v;
  v.which = voice;
  v.strike(p, sr);
  for (int i = 0; i < n; i++) out[i] = v.active ? v.step(1.f / sr) : 0.f;
  return 0;
}
