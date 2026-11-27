#!/bin/sh
# Build slagverk's UGens on the norns (armv7l, g++, SuperCollider's plugin headers in /usr/local/include).
# Also builds tools/render808 (the reference renderer) with the same flags, for the null test.
set -e
cd "$(dirname "$0")"
SC="${SC_INCLUDE:-/usr/local/include/SuperCollider}"
# cortex-a53 is the oldest norns CPU (CM3, Pi 3); the Pi 4's cortex-a72 runs the same code.
CPU="-mcpu=cortex-a53 -mfpu=neon-fp-armv8 -mfloat-abi=hard"
FLAGS="-O2 -std=c++17 $CPU"
mkdir -p bin
g++ $FLAGS -shared -fPIC -I"$SC/plugin_interface" -I"$SC/common" -o bin/SlagverkUGens.so src/SlagverkUGens.cpp
g++ $FLAGS -DAG808_MAIN -o ../tools/render808 ../tools/render808.cc
echo "built ugens/bin/SlagverkUGens.so and tools/render808"
