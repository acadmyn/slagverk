// A command line for Audiogrid's cymbal renderer (rendercym.cc has only the C entry point):
//   rendercym <voice 0-3> <sr> <seconds> <knob> <transpose> <accent> > raw float32
#include <cstdio>
#include <cstdlib>
#include <vector>
extern "C" int agcym_render(int voice, float sr, int n, const float* p, float* out);
int main(int argc, char** argv) {
  if (argc < 7) { fprintf(stderr, "rendercym <voice> <sr> <seconds> <knob> <transpose> <accent>\n"); return 1; }
  const float sr = atof(argv[2]);
  const int n = int(sr * atof(argv[3]));
  float p[3] = {float(atof(argv[4])), float(atof(argv[5])), float(atof(argv[6]))};
  std::vector<float> out(n);
  agcym_render(atoi(argv[1]), sr, n, p, out.data());
  fwrite(out.data(), 4, n, stdout);
}
