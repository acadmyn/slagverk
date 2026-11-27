// The 909 voices of native/rack-host/drums909.h, natively, for the fits (ctypes, fitlib.py) and by hand:
//   c++ -O2 -std=c++17 -shared -fPIC -I native/rack-host -o $DRUMFIT_OUT/voices909/render909.so native/drumfit/voices909/render.cc
//   c++ -O2 -std=c++17 -DAG909_MAIN -I native/rack-host -o $DRUMFIT_OUT/voices909/render native/drumfit/voices909/render.cc
//   render <voice 0-3> <sr> <seconds> <p0> <p1> ... > raw float32
// Voices: 0 snare (p: Tune, Tone, Snappy, Decay, Sweep, Transpose, accent), 1 tom (Tune, Decay, Drum, Sweep, Attack,
// Transpose, accent), 2 rim (Decay, Tone, Click, Transpose, accent), 3 clap (Decay, Tone, Spread, Transpose, accent).
// The accent: 0 = v1, 0.5 = v2, 1 = v3. `c` (may be null) overrides the voice's constants (`kC`); `seed` the noise.
#define AG909_NO_RACK
#include "../ugens/dsp/drums909.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
using namespace ag909;

template <class V>
static void go(V& v, const float* p, const float* c, unsigned seed, float sr, int n, float* out) {
  v.cOverride = c;
  v.seed = seed;
  v.strike(p, sr);
  const float dt = 1.f / sr;
  for (int i = 0; i < n; i++) out[i] = v.active ? v.step(dt) : 0.f;
}

extern "C" int ag909_render(int voice, float sr, int n, const float* p, const float* c, unsigned seed, float* out) {
  switch (voice) {
    case 0: { Snare v; go(v, p, c, seed, sr, n, out); break; }
    case 1: { Tom v; go(v, p, c, seed, sr, n, out); break; }
    case 2: { Rim v; go(v, p, c, seed, sr, n, out); break; }
    case 3: { Clap v; go(v, p, c, seed, sr, n, out); break; }
    default: return -1;
  }
  return 0;
}

/** The constants as compiled (drum: the tom row), and their count. */
extern "C" int ag909_consts(int voice, int drum, float* out) {
  const float* c = nullptr;
  int n = 0;
  switch (voice) {
    case 0: c = sd::kC; n = sd::N; break;
    case 1: c = tom::kC[drum]; n = tom::N; break;
    case 2: c = rim::kC; n = rim::N; break;
    case 3: c = clap::kC; n = clap::N; break;
    default: return -1;
  }
  if (out) std::memcpy(out, c, n * sizeof(float));
  return n;
}

#ifdef AG909_MAIN
int main(int argc, char** argv) {
  const int voice = atoi(argv[1]);
  const float sr = atof(argv[2]), secs = atof(argv[3]);
  float p[8] = {0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f};
  for (int i = 4; i < argc && i < 12; i++) p[i - 4] = atof(argv[i]);
  const int n = int(sr * secs);
  std::vector<float> out(n, 0.f);
  ag909_render(voice, sr, n, p, nullptr, 0x909u, out.data());
  fwrite(out.data(), 4, n, stdout);
}
#endif
