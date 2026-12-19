// Pacote de dados CPU de um modelo carregado: malha + BVH + mapa de sangramento da UV.
// É construído em thread de fundo (sem GL) e depois entregue ao motor de render na thread GL.
#pragma once

#include <memory>

#include "bvh.h"
#include "mesh.h"
#include "obj_loader.h"
#include "uv_bleed.h"

namespace tuv {

struct MeshAsset {
  Mesh mesh;
  Bvh bvh;
  UvBleedMap bleed;
  int texSize = 1024;
};

// Lê OBJ, normaliza, gera normais/UV se faltarem, e constrói BVH e mapa de sangramento.
ObjError buildAssetFromObj(const uint8_t* data, size_t size, int texSize, std::shared_ptr<MeshAsset>& out);

}  // namespace tuv
