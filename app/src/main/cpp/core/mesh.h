// Núcleo de malha: vértices únicos + atributos por "canto" (corner), como os "loops" do Blender.
// Cada triângulo t tem 3 cantos (3t, 3t+1, 3t+2); UV e normal são por canto, então costuras
// de UV e arestas duras não exigem duplicar posições.
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "vec_math.h"

namespace tuv {

struct Mesh {
  std::vector<Vec3> positions;        // vértices únicos
  std::vector<uint32_t> triVerts;     // 3 índices de `positions` por triângulo
  std::vector<Vec2> cornerUV;         // 3 por triângulo
  std::vector<Vec3> cornerNormal;     // 3 por triângulo (unitárias)
  std::vector<uint32_t> triMaterial;  // 1 por triângulo (índice do `usemtl`)

  bool hasOriginalUV = false;  // o arquivo trazia UV completa
  bool uvGenerated = false;    // UV provisória gerada pelo app (projeção cúbica)

  // Transformação aplicada na normalização: p_normalizado = (p_original - normCenter) * normScale.
  // Guardada para poder exportar o modelo nas coordenadas originais (fases futuras).
  Vec3 normCenter{0.f, 0.f, 0.f};
  float normScale = 1.f;

  size_t triCount() const { return triVerts.size() / 3; }
  Vec3 triPos(size_t tri, int k) const { return positions[triVerts[3 * tri + k]]; }
  Aabb bounds() const;

  // Calcula normais por canto, suavizando entre faces cujo ângulo seja <= creaseDegrees
  // (ponderado pelo ângulo do canto). Sobrescreve cornerNormal.
  void computeCornerNormals(float creaseDegrees);

  // Centraliza a caixa envolvente na origem e escala para que a maior meia-dimensão vire 1.
  void normalizeToUnitBox();

  // UV provisória: projeção cúbica (6 faces numa grade 3x3), densidade uniforme.
  // Será substituída pelo unwrap real na Fase 3.
  void generateCubeUV();

  // Raio da esfera envolvente centrada na origem (válido após normalizeToUnitBox).
  float boundingRadius() const;
};

}  // namespace tuv
