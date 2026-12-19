// Matemática básica 2D/3D: vetores, caixas (AABB) e matrizes 4x4 (coluna-maior, estilo OpenGL).
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace tuv {

constexpr float kPi = 3.14159265358979323846f;

struct Vec2 {
  float x = 0.f, y = 0.f;
};

struct Vec3 {
  float x = 0.f, y = 0.f, z = 0.f;
};

inline Vec2 operator+(Vec2 a, Vec2 b) { return {a.x + b.x, a.y + b.y}; }
inline Vec2 operator-(Vec2 a, Vec2 b) { return {a.x - b.x, a.y - b.y}; }
inline Vec2 operator*(Vec2 a, float s) { return {a.x * s, a.y * s}; }

inline Vec3 operator+(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec3 operator-(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec3 operator*(Vec3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
inline Vec3 operator-(Vec3 a) { return {-a.x, -a.y, -a.z}; }
inline Vec3& operator+=(Vec3& a, Vec3 b) {
  a.x += b.x;
  a.y += b.y;
  a.z += b.z;
  return a;
}

inline float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 cross(Vec3 a, Vec3 b) {
  return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline float length(Vec3 a) { return std::sqrt(dot(a, a)); }
// Normaliza; vetor nulo (ou NaN) devolve (0,0,0).
inline Vec3 normalize(Vec3 a) {
  float l = length(a);
  if (!(l > 1e-20f)) return {0.f, 0.f, 0.f};
  return a * (1.f / l);
}
inline float axisValue(Vec3 a, int axis) { return axis == 0 ? a.x : (axis == 1 ? a.y : a.z); }
inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }

// Caixa alinhada aos eixos.
struct Aabb {
  Vec3 lo{1e30f, 1e30f, 1e30f};
  Vec3 hi{-1e30f, -1e30f, -1e30f};

  void expand(Vec3 p) {
    lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)};
    hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)};
  }
  void expand(const Aabb& b) {
    expand(b.lo);
    expand(b.hi);
  }
  bool valid() const { return lo.x <= hi.x && lo.y <= hi.y && lo.z <= hi.z; }
  Vec3 center() const { return (lo + hi) * 0.5f; }
  Vec3 extent() const { return hi - lo; }
};

// Distância ao quadrado do ponto p até a caixa (0 se estiver dentro).
inline float sqDistPointAabb(Vec3 p, const Aabb& b) {
  float dx = std::max(std::max(b.lo.x - p.x, 0.f), p.x - b.hi.x);
  float dy = std::max(std::max(b.lo.y - p.y, 0.f), p.y - b.hi.y);
  float dz = std::max(std::max(b.lo.z - p.z, 0.f), p.z - b.hi.z);
  return dx * dx + dy * dy + dz * dz;
}

// Matriz 4x4 coluna-maior: m[coluna * 4 + linha].
struct Mat4 {
  float m[16];
  static Mat4 identity() {
    Mat4 r;
    for (int i = 0; i < 16; ++i) r.m[i] = (i % 5 == 0) ? 1.f : 0.f;
    return r;
  }
};

// r = a * b
inline Mat4 mul(const Mat4& a, const Mat4& b) {
  Mat4 r;
  for (int c = 0; c < 4; ++c) {
    for (int row = 0; row < 4; ++row) {
      float s = 0.f;
      for (int k = 0; k < 4; ++k) s += a.m[k * 4 + row] * b.m[c * 4 + k];
      r.m[c * 4 + row] = s;
    }
  }
  return r;
}

// Projeção em perspectiva (profundidade NDC -1..1, como OpenGL).
inline Mat4 perspective(float fovY, float aspect, float nearZ, float farZ) {
  Mat4 r;
  for (int i = 0; i < 16; ++i) r.m[i] = 0.f;
  float f = 1.f / std::tan(fovY * 0.5f);
  r.m[0] = f / aspect;
  r.m[5] = f;
  r.m[10] = (farZ + nearZ) / (nearZ - farZ);
  r.m[11] = -1.f;
  r.m[14] = 2.f * farZ * nearZ / (nearZ - farZ);
  return r;
}

inline Mat4 lookAt(Vec3 eye, Vec3 target, Vec3 up) {
  Vec3 f = normalize(target - eye);
  Vec3 r = normalize(cross(f, up));
  Vec3 u = cross(r, f);
  Mat4 m = Mat4::identity();
  m.m[0] = r.x;
  m.m[4] = r.y;
  m.m[8] = r.z;
  m.m[1] = u.x;
  m.m[5] = u.y;
  m.m[9] = u.z;
  m.m[2] = -f.x;
  m.m[6] = -f.y;
  m.m[10] = -f.z;
  m.m[12] = -dot(r, eye);
  m.m[13] = -dot(u, eye);
  m.m[14] = dot(f, eye);
  return m;
}

}  // namespace tuv
