// The reference for the null test: one hit of a voice at sample 0, through the same Driver as the UGens, natively.
//   ref <UGen name> <sr> <seconds> <vel> <p0> <p1> ... > raw float32
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include "../ugens/src/driver.h"

template <class M, int NP, bool VEL>
static void render(float sr, int n, float vel, const float* p, float* out) {
  auto* d = new slag::Driver<M, NP, VEL>();
  d->setRate(sr);
  d->setParams(p, vel);
  for (int i = 0; i < n; i++) out[i] = d->tick(i == 0 ? 1.f : 0.f);
  delete d;
}

/** Flush denormals to zero, as scsynth does in its audio thread, so tails that decay into them match. */
static void flushDenormals() {
#if defined(__arm__)
  unsigned int r;
  asm volatile("vmrs %0, fpscr" : "=r"(r));
  asm volatile("vmsr fpscr, %0" : : "r"(r | (1u << 24)));
#elif defined(__aarch64__)
  unsigned long r;
  asm volatile("mrs %0, fpcr" : "=r"(r));
  asm volatile("msr fpcr, %0" : : "r"(r | (1ul << 24)));
#endif
}

int main(int argc, char** argv) {
  flushDenormals();
  if (argc < 5) { fprintf(stderr, "ref <name> <sr> <seconds> <vel> <p0> ...\n"); return 1; }
  slag::warm();
  const float sr = atof(argv[2]), secs = atof(argv[3]), vel = atof(argv[4]);
  float p[8] = {};
  for (int i = 5; i < argc && i < 13; i++) p[i - 5] = atof(argv[i]);
  const int n = int(sr * secs);
  std::vector<float> out(n, 0.f);
  bool found = false;
#define SLAG_CASE(NAME, MODULE, NP, VEL) \
  if (!strcmp(argv[1], #NAME)) { render<MODULE, NP, VEL>(sr, n, vel, p, out.data()); found = true; }
  SLAG_VOICES(SLAG_CASE)
  if (!found) { fprintf(stderr, "unknown voice %s\n", argv[1]); return 1; }
  fwrite(out.data(), 4, n, stdout);
}
