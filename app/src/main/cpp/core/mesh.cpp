#include "mesh.h"

#include <cmath>

namespace tuv {

Aabb Mesh::bounds() const {
  Aabb b;
  for (const Vec3& p : positions) b.expand(p);
  return b;
}

float Mesh::boundingRadius() const {
  float r2 = 0.f;
  for (const Vec3& p : positions) r2 = std::max(r2, dot(p, p));
  return std::sqrt(r2);
}

void Mesh::computeCornerNormals(float creaseDegrees) {
  const size_t triTotal = triCount();
  cornerNormal.assign(3 * triTotal, Vec3{});
  if (triTotal == 0) return;

  std::vector<Vec3> faceNormal(triTotal);
  std::vector<float> cornerAngle(3 * triTotal, 0.f);
  for (size_t t = 0; t < triTotal; ++t) {
    Vec3 p0 = triPos(t, 0), p1 = triPos(t, 1), p2 = triPos(t, 2);
    faceNormal[t] = normalize(cross(p1 - p0, p2 - p0));
    const Vec3 pts[3] = {p0, p1, p2};
    for (int k = 0; k < 3; ++k) {
      Vec3 e1 = normalize(pts[(k + 1) % 3] - pts[k]);
      Vec3 e2 = normalize(pts[(k + 2) % 3] - pts[k]);
      cornerAngle[3 * t + k] = std::acos(clampf(dot(e1, e2), -1.f, 1.f));
    }
  }

  // Incidência vértice -> cantos (formato CSR).
  std::vector<uint32_t> start(positions.size() + 1, 0);
  for (size_t c = 0; c < 3 * triTotal; ++c) start[triVerts[c] + 1]++;
  for (size_t i = 0; i < positions.size(); ++i) start[i + 1] += start[i];
  std::vector<uint32_t> fill(start.begin(), start.end() - 1);
  std::vector<uint32_t> incident(3 * triTotal);
  for (size_t c = 0; c < 3 * triTotal; ++c) incident[fill[triVerts[c]]++] = static_cast<uint32_t>(c);

  const float cosCrease = std::cos(creaseDegrees * kPi / 180.f);
  for (size_t t = 0; t < triTotal; ++t) {
    for (int k = 0; k < 3; ++k) {
      const size_t c = 3 * t + k;
      const uint32_t v = triVerts[c];
      Vec3 sum{};
      for (uint32_t j = start[v]; j < start[v + 1]; ++j) {
        const uint32_t c2 = incident[j];
        const size_t t2 = c2 / 3;
        if (dot(faceNormal[t2], faceNormal[t]) >= cosCrease) sum += faceNormal[t2] * cornerAngle[c2];
      }
      Vec3 n = normalize(sum);
      if (length(n) < 0.5f) n = faceNormal[t];
      if (length(n) < 0.5f) n = Vec3{0.f, 1.f, 0.f};  // triângulo degenerado
      cornerNormal[c] = n;
    }
  }
}

void Mesh::normalizeToUnitBox() {
  Aabb b = bounds();
  if (!b.valid()) return;
  Vec3 c = b.center();
  Vec3 e = b.extent();
  float half = std::max(e.x, std::max(e.y, e.z)) * 0.5f;
  if (!(half > 1e-12f)) half = 1.f;
  normCenter = c;
  normScale = 1.f / half;
  for (Vec3& p : positions) p = (p - c) * normScale;
}

void Mesh::generateCubeUV() {
  const size_t triTotal = triCount();
  cornerUV.assign(3 * triTotal, Vec2{});
  const float cell = 1.f / 3.f;
  const float inset = 0.02f * cell;
  for (size_t t = 0; t < triTotal; ++t) {
    Vec3 p0 = triPos(t, 0), p1 = triPos(t, 1), p2 = triPos(t, 2);
    Vec3 n = cross(p1 - p0, p2 - p0);
    float ax = std::fabs(n.x), ay = std::fabs(n.y), az = std::fabs(n.z);
    int face;  // 0:+X 1:-X 2:+Y 3:-Y 4:+Z 5:-Z
    if (ax >= ay && ax >= az) {
      face = n.x >= 0.f ? 0 : 1;
    } else if (ay >= az) {
      face = n.y >= 0.f ? 2 : 3;
    } else {
      face = n.z >= 0.f ? 4 : 5;
    }
    const int col = face % 3, row = face / 3;
    const Vec3 pts[3] = {p0, p1, p2};
    for (int k = 0; k < 3; ++k) {
      const Vec3 p = pts[k];
      float s, tt;
      switch (face) {
        case 0: s = -p.z; tt = p.y; break;
        case 1: s = p.z; tt = p.y; break;
        case 2: s = p.x; tt = -p.z; break;
        case 3: s = p.x; tt = p.z; break;
        case 4: s = p.x; tt = p.y; break;
        default: s = -p.x; tt = p.y; break;
      }
      // Após a normalização s e tt estão em [-1, 1]; mapeia para a célula (col,row).
      float u01 = clampf((s + 1.f) * 0.5f, 0.f, 1.f);
      float v01 = clampf((tt + 1.f) * 0.5f, 0.f, 1.f);
      cornerUV[3 * t + k] = {col * cell + inset + u01 * (cell - 2.f * inset),
                             row * cell + inset + v01 * (cell - 2.f * inset)};
    }
  }
  uvGenerated = true;
  hasOriginalUV = false;
}

}  // namespace tuv
