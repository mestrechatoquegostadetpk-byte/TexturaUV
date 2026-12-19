#!/usr/bin/env bash
# Roda o motor de pintura em GL por software (Mesa/llvmpipe) com EGL sem janela.
# Requer libEGL e libGLESv2 do sistema (pacotes mesa/libegl1/libgles2) e zlib.
set -euo pipefail
cd "$(dirname "$0")"
CXX="${CXX:-g++}"
OUT="${TMPDIR:-/tmp}/texturauv_host_gl"
CORE=../../core
"$CXX" -std=c++17 -O1 -g -Wall -Wextra -Wno-unused-parameter -I. \
  host_gl_test.cpp ../../render/paint_engine.cpp ../../render/gl_util.cpp \
  $CORE/mesh.cpp $CORE/obj_loader.cpp $CORE/bvh.cpp $CORE/camera.cpp $CORE/uv_bleed.cpp \
  $CORE/png_writer.cpp $CORE/mesh_asset.cpp \
  -l:libEGL.so.1 -l:libGLESv2.so.2 -lz -o "$OUT"
EGL_PLATFORM="${EGL_PLATFORM:-surfaceless}" LIBGL_ALWAYS_SOFTWARE=1 "$OUT"
