#include "uv_bleed.h"

#include <algorithm>
#include <cmath>

namespace tuv {

int defaultBleedRadius(int size) { return std::max(2, std::min(16, size / 128)); }

namespace {

// Função de aresta (área orientada x2) do ponto p em relação à aresta a->b.
inline float edgeFn(float ax, float ay, float bx, float by, float px, float py) {
  return (bx - ax) * (py - ay) - (by - ay) * (px - ax);
}

}  // namespace

void buildUvBleedMap(const Mesh& mesh, int size, int radius, UvBleedMap& out) {
  size = std::max(1, std::min(4096, size));
  out.size = size;
  out.radius = radius;
  out.coveredTexels = 0;
  const size_t texels = static_cast<size_t>(size) * size;
  out.mask.assign(texels, 0);
  out.map.assign(texels * 2, kNoBleedSource);

  // 1) Cobertura: centro do texel (i+0.5, j+0.5) dentro do triângulo (qualquer orientação).
  const size_t triTotal = mesh.triCount();
  const float fs = static_cast<float>(size);
  const float tol = 1e-4f;
  for (size_t t = 0; t < triTotal; ++t) {
    float x[3], y[3];
    for (int k = 0; k < 3; ++k) {
      x[k] = mesh.cornerUV[3 * t + k].x * fs;
      y[k] = mesh.cornerUV[3 * t + k].y * fs;
    }
    const float area = edgeFn(x[0], y[0], x[1], y[1], x[2], y[2]);
    if (!(std::fabs(area) > 1e-12f)) continue;

    const float minX = std::min(x[0], std::min(x[1], x[2]));
    const float maxX = std::max(x[0], std::max(x[1], x[2]));
    const float minY = std::min(y[0], std::min(y[1], y[2]));
    const float maxY = std::max(y[0], std::max(y[1], y[2]));
    const int x0 = std::max(0, static_cast<int>(std::floor(minX - 0.5f)));
    const int x1 = std::min(size - 1, static_cast<int>(std::ceil(maxX - 0.5f)));
    const int y0 = std::max(0, static_cast<int>(std::floor(minY - 0.5f)));
    const int y1 = std::min(size - 1, static_cast<int>(std::ceil(maxY - 0.5f)));
    const float sgn = area > 0.f ? 1.f : -1.f;

    for (int j = y0; j <= y1; ++j) {
      const float py = j + 0.5f;
      for (int i = x0; i <= x1; ++i) {
        const float px = i + 0.5f;
        const float w0 = sgn * edgeFn(x[1], y[1], x[2], y[2], px, py);
        const float w1 = sgn * edgeFn(x[2], y[2], x[0], y[0], px, py);
        const float w2 = sgn * edgeFn(x[0], y[0], x[1], y[1], px, py);
        if (w0 >= -tol && w1 >= -tol && w2 >= -tol) {
          const size_t idx = static_cast<size_t>(j) * size + i;
          if (!out.mask[idx]) {
            out.mask[idx] = 1;
            ++out.coveredTexels;
          }
        }
      }
    }
  }

  // Texels cobertos apontam para si mesmos.
  for (int j = 0; j < size; ++j) {
    for (int i = 0; i < size; ++i) {
      const size_t idx = static_cast<size_t>(j) * size + i;
      if (out.mask[idx]) {
        out.map[idx * 2] = static_cast<uint16_t>(i);
        out.map[idx * 2 + 1] = static_cast<uint16_t>(j);
      }
    }
  }

  // 2) Propagação em camadas (BFS multi-fonte, vizinhança de 8).
  std::vector<uint32_t> frontier, next;
  for (int j = 0; j < size; ++j) {
    for (int i = 0; i < size; ++i) {
      const size_t idx = static_cast<size_t>(j) * size + i;
      if (!out.mask[idx]) continue;
      bool border = false;
      for (int dj = -1; dj <= 1 && !border; ++dj) {
        for (int di = -1; di <= 1; ++di) {
          const int ni = i + di, nj = j + dj;
          if (ni < 0 || nj < 0 || ni >= size || nj >= size) continue;
          if (!out.mask[static_cast<size_t>(nj) * size + ni]) {
            border = true;
            break;
          }
        }
      }
      if (border) frontier.push_back(static_cast<uint32_t>(idx));
    }
  }

  for (int step = 0; step < radius && !frontier.empty(); ++step) {
    next.clear();
    for (uint32_t idx : frontier) {
      const int i = static_cast<int>(idx % static_cast<uint32_t>(size));
      const int j = static_cast<int>(idx / static_cast<uint32_t>(size));
      const uint16_t sx = out.map[static_cast<size_t>(idx) * 2];
      const uint16_t sy = out.map[static_cast<size_t>(idx) * 2 + 1];
      for (int dj = -1; dj <= 1; ++dj) {
        for (int di = -1; di <= 1; ++di) {
          if (di == 0 && dj == 0) continue;
          const int ni = i + di, nj = j + dj;
          if (ni < 0 || nj < 0 || ni >= size || nj >= size) continue;
          const size_t nidx = static_cast<size_t>(nj) * size + ni;
          if (out.map[nidx * 2] != kNoBleedSource) continue;  // já tem origem
          out.map[nidx * 2] = sx;
          out.map[nidx * 2 + 1] = sy;
          next.push_back(static_cast<uint32_t>(nidx));
        }
      }
    }
    frontier.swap(next);
  }
}

}  // namespace tuv
