// Simetria (espelho) em 3D. O espelhamento é feito no ESPAÇO DO OBJETO, não na UV: cada
// "carimbo" do pincel é repetido no ponto 3D espelhado e a pintura vai para a UV de lá, então
// funciona mesmo quando a UV não é simétrica.
#pragma once

#include <cstdint>

#include "vec_math.h"

namespace tuv {

struct SymmetrySettings {
  bool x = false, y = false, z = false;
  bool showPlane = true;
  Vec3 origin{0.f, 0.f, 0.f};  // o plano de cada eixo passa por este ponto
};

// Gera as máscaras (bit0=X, bit1=Y, bit2=Z) de todas as réplicas, SEM incluir o original (0).
// Ex.: X e Y ativos -> {X, Y, X+Y} (3 réplicas). Retorna a quantidade (0..7).
inline int mirrorMasks(const SymmetrySettings& s, uint8_t out[7]) {
  uint8_t enabled = static_cast<uint8_t>((s.x ? 1 : 0) | (s.y ? 2 : 0) | (s.z ? 4 : 0));
  int n = 0;
  for (uint8_t m = 1; m < 8; ++m) {
    if ((m & enabled) == m) out[n++] = m;
  }
  return n;
}

inline Vec3 mirrorPoint(Vec3 p, Vec3 origin, uint8_t mask) {
  if (mask & 1) p.x = 2.f * origin.x - p.x;
  if (mask & 2) p.y = 2.f * origin.y - p.y;
  if (mask & 4) p.z = 2.f * origin.z - p.z;
  return p;
}

inline Vec3 mirrorDir(Vec3 n, uint8_t mask) {
  if (mask & 1) n.x = -n.x;
  if (mask & 2) n.y = -n.y;
  if (mask & 4) n.z = -n.z;
  return n;
}

}  // namespace tuv
