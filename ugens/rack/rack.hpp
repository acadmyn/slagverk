// A stand-in for the few parts of the VCV Rack 2 SDK that the voices in ../dsp use, so their Rack modules compile and
// run unchanged outside Rack: Module (params, inputs, outputs, config*; fixed arrays, no allocation), ProcessArgs, dsp::SchmittTrigger (the SDK's
// float specialisation, same states and thresholds) and math::clamp. Nothing else of Rack is provided.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <initializer_list>

namespace rack {

namespace math {
inline float clamp(float x, float a, float b) { return std::fmax(std::fmin(x, b), a); }
}  // namespace math

namespace dsp {
/** Rack 2's TSchmittTrigger<float>: starts UNINITIALIZED, so a high input on the very first call does not fire. */
struct SchmittTrigger {
  enum State : uint8_t { LOW, HIGH, UNINITIALIZED };
  State s = UNINITIALIZED;
  void reset() { s = UNINITIALIZED; }
  bool process(float in, float lowThreshold = 0.f, float highThreshold = 1.f) {
    if (s == LOW && in >= highThreshold) { s = HIGH; return true; }
    else if (s == HIGH && in <= lowThreshold) s = LOW;
    else if (s == UNINITIALIZED && in >= highThreshold) s = HIGH;
    else if (s == UNINITIALIZED && in <= lowThreshold) s = LOW;
    return false;
  }
};
}  // namespace dsp

namespace engine {
struct Param {
  float value = 0.f;
  float getValue() const { return value; }
  void setValue(float v) { value = v; }
};
struct Input {
  float voltage = 0.f;
  bool connected = false;
  float getVoltage() const { return voltage; }
  void setVoltage(float v) { voltage = v; }
  bool isConnected() const { return connected; }
};
struct Output {
  float voltage = 0.f;
  float getVoltage() const { return voltage; }
  void setVoltage(float v) { voltage = v; }
};

struct Module {
  // Fixed sizes: SuperCollider constructs units in the audio thread, so nothing here may allocate.
  static constexpr int kMaxParams = 8, kMaxInputs = 2, kMaxOutputs = 1;
  Param params[kMaxParams];
  Input inputs[kMaxInputs];
  Output outputs[kMaxOutputs];
  struct ProcessArgs {
    float sampleRate = 48000.f;
    float sampleTime = 1.f / 48000.f;
    int64_t frame = 0;
  };
  virtual ~Module() {}
  virtual void process(const ProcessArgs&) {}
  void config(int numParams, int numInputs, int numOutputs, int numLights = 0) {
    (void)numParams; (void)numInputs; (void)numOutputs; (void)numLights;
  }
  void configParam(int id, float, float, float def, const char* = "", const char* = "", float = 0.f, float = 1.f,
                   float = 0.f) {
    params[id].value = def;
  }
  void configSwitch(int id, float, float, float def, const char* = "", std::initializer_list<const char*> = {}) {
    params[id].value = def;
  }
  void configInput(int, const char* = "") {}
  void configOutput(int, const char* = "") {}
};
}  // namespace engine
}  // namespace rack
