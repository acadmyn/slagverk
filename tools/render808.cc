// The 808 voices of native/rack-host/drums808.h, natively, for the fits (ctypes, fitlib.py) and by hand:
//   c++ -O2 -std=c++17 -shared -fPIC -I native/rack-host -o $DRUMFIT_OUT/tr808/render808.so native/drumfit/tr808/render.cc
//   c++ -O2 -std=c++17 -DAG808_MAIN -I native/rack-host -o $DRUMFIT_OUT/tr808/render native/drumfit/tr808/render.cc
//   render <voice 0-10> <sr> <seconds> <p0> <p1> ... > raw float32
// Voices: 0 bd, 1 sd, 2 tom/conga (p2 = drum), 3 rim, 4 claves, 5 clap, 6 maracas, 7 cowbell, 8 cymbal, 9 open hat,
// 10 closed hat. `c` (may be null) overrides the voice's constants (`kC`).
#define AG909_NO_RACK
#include "../ugens/dsp/drums808.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
using namespace ag808;

template <class V>
static void go(V& v, const float* p, const float* c, float sr, int n, float* out) {
  v.cOverride = c;
  v.strike(p, sr);
  const float dt = 1.f / sr;
  for (int i = 0; i < n; i++) out[i] = v.active ? v.step(dt) : 0.f;
}

extern "C" int ag808_render(int voice, float sr, int n, const float* p, const float* c, float* out) {
  switch (voice) {
    case 0: { Bd808 v; go(v, p, c, sr, n, out); break; }
    case 1: { Sd808 v; go(v, p, c, sr, n, out); break; }
    case 2: { Tom808 v; go(v, p, c, sr, n, out); break; }
    case 3: { Rim808 v; go(v, p, c, sr, n, out); break; }
    case 4: { Cl808 v; go(v, p, c, sr, n, out); break; }
    case 5: { Clap808 v; go(v, p, c, sr, n, out); break; }
    case 6: { Ma808 v; go(v, p, c, sr, n, out); break; }
    case 7: { Cb808 v; go(v, p, c, sr, n, out); break; }
    case 8: { Cy808 v; go(v, p, c, sr, n, out); break; }
    case 9: { Hat808 v; v.open = true; go(v, p, c, sr, n, out); break; }
    case 10: { Hat808 v; go(v, p, c, sr, n, out); break; }
    default: return -1;
  }
  return 0;
}

/** The constants as compiled (drum: the tom/conga row), and their count. */
extern "C" int ag808_consts(int voice, int drum, float* out) {
  const float* c = nullptr;
  int n = 0;
  switch (voice) {
    case 0: c = bd::kC; n = bd::N; break;
    case 1: c = sd::kC; n = sd::N; break;
    case 2: c = tom::kC[drum]; n = tom::N; break;
    case 3: c = rim::kC; n = rim::N; break;
    case 4: c = cl::kC; n = cl::N; break;
    case 5: c = cp::kC; n = cp::N; break;
    case 6: c = ma::kC; n = ma::N; break;
    case 7: c = cb::kC; n = cb::N; break;
    case 8: c = cy::kC; n = cy::N; break;
    case 9: c = hh::kOpen; n = hh::N; break;
    case 10: c = hh::kClosed; n = hh::N; break;
    default: return -1;
  }
  if (out) std::memcpy(out, c, n * sizeof(float));
  return n;
}

#ifdef AG808_MAIN
int main(int argc, char** argv) {
  if (argc < 4) { fprintf(stderr, "render <voice> <sr> <seconds> <p0> ...\n"); return 1; }
  const int v = atoi(argv[1]);
  const float sr = atof(argv[2]), secs = atof(argv[3]);
  float p[8] = {0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f};
  for (int i = 4; i < argc && i < 12; i++) p[i - 4] = atof(argv[i]);
  const int n = int(sr * secs);
  std::vector<float> out(n, 0.f);
  ag808_render(v, sr, n, p, nullptr, out.data());
  fwrite(out.data(), 4, n, stdout);
}
#endif
