#!/bin/sh
# Build slagverk's UGens on the norns (armv7l, g++, SuperCollider's plugin headers in /usr/local/include), plus the
# null-test references (tools/ref, render808, rendercym) with the same flags.
set -e
cd "$(dirname "$0")"
SC="${SC_INCLUDE:-/usr/local/include/SuperCollider}"
# cortex-a53 is the oldest norns CPU (CM3, Pi 3); the Pi 4's cortex-a72 runs the same code.
CPU="${CPU-"-mcpu=cortex-a53 -mfpu=neon-fp-armv8 -mfloat-abi=hard"}"
# No fused multiply-adds: Audiogrid runs as WebAssembly, which never fuses them, and fusing differs between
# translation units (the plugin and the null-test tools would round differently).
FLAGS="-O2 -std=c++17 -ffp-contract=off $CPU -Irack"
mkdir -p bin ../tools/bin
g++ $FLAGS -shared -fPIC -I"$SC/plugin_interface" -I"$SC/common" -o bin/SlagverkUGens.so src/SlagverkUGens.cpp
if [ "$1" != "--plugin-only" ]; then
  g++ $FLAGS -o ../tools/bin/ref ../tools/ref.cc
  g++ $FLAGS -DAG808_MAIN -o ../tools/bin/render808 ../tools/render808.cc
  g++ $FLAGS -o ../tools/bin/rendercym ../tools/rendercym.cc ../tools/rendercym_main.cc
fi
echo "built ugens/bin/SlagverkUGens.so"
