// Cobertura da UV e "mapa de sangramento" (bleed/padding).
//
// Problema: a textura só é pintada dentro das ilhas UV. Ao amostrar com filtro linear/mipmap
// perto da borda de uma ilha, o GPU mistura texels de fora (vazios) e aparece uma emenda.
// Solução: para cada texel FORA de uma ilha (até `radius` texels), guardamos as coordenadas do
// texel DENTRO da ilha mais próximo. Uma passada de GPU copia a cor dessas origens, estendendo
// a cor das ilhas para além das bordas.
#pragma once

#include <cstdint>
#include <vector>

#include "mesh.h"

namespace tuv {

constexpr uint16_t kNoBleedSource = 0xFFFF;

struct UvBleedMap {
  int size = 0;                 // textura size x size
  int radius = 0;               // alcance do sangramento em texels
  std::vector<uint8_t> mask;    // size*size; 1 = texel dentro de alguma ilha
  std::vector<uint16_t> map;    // size*size*2; (x,y) do texel de origem; 0xFFFF = sem origem
  uint32_t coveredTexels = 0;
};

// Alcance padrão proporcional à resolução (mipmaps pedem margem maior em texturas grandes).
int defaultBleedRadius(int size);

// Rasteriza os triângulos no espaço UV (mesma regra do GPU: centro do texel dentro do triângulo)
// e propaga o sangramento. size deve estar em [1, 4096] (limite de 16 bits).
void buildUvBleedMap(const Mesh& mesh, int size, int radius, UvBleedMap& out);

}  // namespace tuv
