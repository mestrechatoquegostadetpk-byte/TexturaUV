#include "mesh_asset.h"

#include <algorithm>

namespace tuv {

ObjError buildAssetFromObj(const uint8_t* data, size_t size, int texSize, std::shared_ptr<MeshAsset>& out) {
  auto asset = std::make_shared<MeshAsset>();
  ObjError err = loadObj(data, size, asset->mesh);
  if (err != ObjError::Ok) return err;
  asset->texSize = std::max(16, std::min(4096, texSize));
  asset->bvh.build(asset->mesh);
  buildUvBleedMap(asset->mesh, asset->texSize, defaultBleedRadius(asset->texSize), asset->bleed);
  out = std::move(asset);
  return ObjError::Ok;
}

}  // namespace tuv
