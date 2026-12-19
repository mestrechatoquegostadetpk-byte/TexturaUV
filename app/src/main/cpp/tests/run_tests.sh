#!/usr/bin/env bash
# Compila e roda os testes do núcleo no computador (g++ ou clang++, C++17, zlib instalada).
set -euo pipefail
cd "$(dirname "$0")"
CXX="${CXX:-g++}"
OUT="${TMPDIR:-/tmp}/texturauv_tests"
"$CXX" -std=c++17 -O2 -g -Wall -Wextra -Wno-unused-parameter -fsanitize=address,undefined \
  test_core.cpp ../core/mesh.cpp ../core/obj_loader.cpp ../core/bvh.cpp ../core/camera.cpp \
  ../core/uv_bleed.cpp ../core/png_writer.cpp ../core/mesh_asset.cpp -lz -o "$OUT"
"$OUT"
