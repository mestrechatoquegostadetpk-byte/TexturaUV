#include "bvh.h"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace tuv {
namespace {

// Interseção raio x caixa (método dos "slabs"). `inv` = 1/direção (já sem zeros).
// Devolve true e a distância de entrada em `tEnter` se houver interseção antes de tMax.
inline bool rayAabb(const Aabb& b, Vec3 o, Vec3 inv, float tMax, float& tEnter) {
  const float eps = 1e-6f;
  float t1 = (b.lo.x - eps - o.x) * inv.x, t2 = (b.hi.x + eps - o.x) * inv.x;
  float tmin = std::min(t1, t2), tmax = std::max(t1, t2);
  t1 = (b.lo.y - eps - o.y) * inv.y;
  t2 = (b.hi.y + eps - o.y) * inv.y;
  tmin = std::max(tmin, std::min(t1, t2));
  tmax = std::min(tmax, std::max(t1, t2));
  t1 = (b.lo.z - eps - o.z) * inv.z;
  t2 = (b.hi.z + eps - o.z) * inv.z;
  tmin = std::max(tmin, std::min(t1, t2));
  tmax = std::min(tmax, std::max(t1, t2));
  tEnter = std::max(tmin, 0.f);
  return tmax >= tEnter && tEnter <= tMax;
}

inline float safeInv(float d) {
  if (std::fabs(d) < 1e-20f) d = std::copysign(1e-20f, d);
  return 1.f / d;
}

// Möller–Trumbore, dupla face.
inline bool rayTriangle(Vec3 o, Vec3 d, Vec3 a, Vec3 b, Vec3 c, float& t, float& u, float& v) {
  Vec3 e1 = b - a, e2 = c - a;
  Vec3 p = cross(d, e2);
  float det = dot(e1, p);
  if (std::fabs(det) < 1e-14f) return false;
  float invDet = 1.f / det;
  Vec3 tv = o - a;
  u = dot(tv, p) * invDet;
  if (u < 0.f || u > 1.f) return false;
  Vec3 q = cross(tv, e1);
  v = dot(d, q) * invDet;
  if (v < 0.f || u + v > 1.f) return false;
  t = dot(e2, q) * invDet;
  return t > 1e-6f;
}

inline Aabb triangleBox(const Mesh& m, size_t t) {
  Aabb b;
  b.expand(m.triPos(t, 0));
  b.expand(m.triPos(t, 1));
  b.expand(m.triPos(t, 2));
  return b;
}

}  // namespace

void Bvh::build(const Mesh& mesh) {
  nodes_.clear();
  tris_.clear();
  const size_t triTotal = mesh.triCount();
  if (triTotal == 0) return;

  std::vector<Aabb> boxes(triTotal);
  std::vector<Vec3> centroids(triTotal);
  for (size_t t = 0; t < triTotal; ++t) {
    boxes[t] = triangleBox(mesh, t);
    centroids[t] = boxes[t].center();
  }
  tris_.resize(triTotal);
  std::iota(tris_.begin(), tris_.end(), 0u);
  nodes_.reserve(triTotal / 2 + 2);
  nodes_.push_back(Node{});
  buildNode(0, 0, triTotal, boxes, centroids);
}

void Bvh::buildNode(uint32_t nodeIndex, size_t begin, size_t end, const std::vector<Aabb>& boxes,
                    const std::vector<Vec3>& centroids) {
  Aabb box, cbox;
  for (size_t i = begin; i < end; ++i) {
    box.expand(boxes[tris_[i]]);
    cbox.expand(centroids[tris_[i]]);
  }
  nodes_[nodeIndex].box = box;

  const size_t n = end - begin;
  Vec3 ext = cbox.extent();
  int axis = 0;
  if (ext.y > axisValue(ext, axis)) axis = 1;
  if (ext.z > axisValue(ext, axis)) axis = 2;

  if (n <= kLeafSize || !(axisValue(ext, axis) > 0.f)) {
    nodes_[nodeIndex].a = static_cast<uint32_t>(begin);
    nodes_[nodeIndex].count = static_cast<uint32_t>(n);
    return;
  }

  const size_t mid = begin + n / 2;
  std::nth_element(tris_.begin() + begin, tris_.begin() + mid, tris_.begin() + end,
                   [&](uint32_t l, uint32_t r) {
                     return axisValue(centroids[l], axis) < axisValue(centroids[r], axis);
                   });

  const uint32_t left = static_cast<uint32_t>(nodes_.size());
  nodes_.push_back(Node{});
  nodes_.push_back(Node{});
  nodes_[nodeIndex].a = left;
  nodes_[nodeIndex].count = 0;
  buildNode(left, begin, mid, boxes, centroids);
  buildNode(left + 1, mid, end, boxes, centroids);
}

bool Bvh::raycast(const Mesh& mesh, Vec3 origin, Vec3 dir, float tMax, RayHit& hit) const {
  if (nodes_.empty()) return false;
  const Vec3 inv{safeInv(dir.x), safeInv(dir.y), safeInv(dir.z)};

  uint32_t stack[96];
  int sp = 0;
  stack[sp++] = 0;
  float best = tMax;
  bool found = false;
  float bu = 0.f, bv = 0.f;
  uint32_t bestTri = 0;

  while (sp > 0) {
    const Node& node = nodes_[stack[--sp]];
    float tEnter;
    if (!rayAabb(node.box, origin, inv, best, tEnter)) continue;

    if (node.count > 0) {
      for (uint32_t i = 0; i < node.count; ++i) {
        const uint32_t tri = tris_[node.a + i];
        float t, u, v;
        if (rayTriangle(origin, dir, mesh.triPos(tri, 0), mesh.triPos(tri, 1), mesh.triPos(tri, 2), t, u, v) &&
            t < best) {
          best = t;
          bu = u;
          bv = v;
          bestTri = tri;
          found = true;
        }
      }
    } else {
      const uint32_t l = node.a, r = node.a + 1;
      float tl, tr;
      const bool hl = rayAabb(nodes_[l].box, origin, inv, best, tl);
      const bool hr = rayAabb(nodes_[r].box, origin, inv, best, tr);
      if (hl && hr) {
        // Empilha o mais distante primeiro para visitar o mais próximo antes.
        if (tl <= tr) {
          stack[sp++] = r;
          stack[sp++] = l;
        } else {
          stack[sp++] = l;
          stack[sp++] = r;
        }
      } else if (hl) {
        stack[sp++] = l;
      } else if (hr) {
        stack[sp++] = r;
      }
    }
  }

  if (!found) return false;
  hit.t = best;
  hit.tri = bestTri;
  hit.w1 = bu;
  hit.w2 = bv;
  hit.w0 = 1.f - bu - bv;
  hit.position = origin + dir * best;
  const size_t c = 3 * static_cast<size_t>(bestTri);
  hit.normal = normalize(mesh.cornerNormal[c] * hit.w0 + mesh.cornerNormal[c + 1] * hit.w1 +
                         mesh.cornerNormal[c + 2] * hit.w2);
  hit.uv = {mesh.cornerUV[c].x * hit.w0 + mesh.cornerUV[c + 1].x * hit.w1 + mesh.cornerUV[c + 2].x * hit.w2,
            mesh.cornerUV[c].y * hit.w0 + mesh.cornerUV[c + 1].y * hit.w1 + mesh.cornerUV[c + 2].y * hit.w2};
  return true;
}

void Bvh::querySphere(const Mesh& mesh, Vec3 center, float radius, std::vector<uint32_t>& out) const {
  if (nodes_.empty()) return;
  const float r2 = radius * radius;
  uint32_t stack[96];
  int sp = 0;
  stack[sp++] = 0;
  while (sp > 0) {
    const Node& node = nodes_[stack[--sp]];
    if (sqDistPointAabb(center, node.box) > r2) continue;
    if (node.count > 0) {
      for (uint32_t i = 0; i < node.count; ++i) {
        const uint32_t tri = tris_[node.a + i];
        if (sqDistPointAabb(center, triangleBox(mesh, tri)) <= r2) out.push_back(tri);
      }
    } else {
      stack[sp++] = node.a;
      stack[sp++] = node.a + 1;
    }
  }
}

}  // namespace tuv
