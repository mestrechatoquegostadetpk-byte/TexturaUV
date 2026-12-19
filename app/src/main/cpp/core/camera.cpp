#include "camera.h"

#include <cmath>

namespace tuv {

void OrbitCamera::orbitPixels(float dx, float dy) {
  const float kRadPerPixel = 0.0065f;
  yaw -= dx * kRadPerPixel;
  pitch = clampf(pitch + dy * kRadPerPixel, -kMaxPitch, kMaxPitch);
  // Mantém yaw em [-pi, pi] para não acumular erro.
  if (yaw > kPi) yaw -= 2.f * kPi;
  if (yaw < -kPi) yaw += 2.f * kPi;
}

void OrbitCamera::panPixels(float dx, float dy, float viewportHeight) {
  const float wpp = worldPerPixel(distance, viewportHeight);
  target = target - right() * (dx * wpp) + up() * (dy * wpp);
}

void OrbitCamera::zoomBy(float factor) {
  distance = clampf(distance * factor, kMinDistance, kMaxDistance);
}

void OrbitCamera::setPreset(ViewPreset preset) {
  switch (preset) {
    case ViewPreset::Front: yaw = 0.f; pitch = 0.f; break;
    case ViewPreset::Back: yaw = kPi; pitch = 0.f; break;
    case ViewPreset::Right: yaw = kPi * 0.5f; pitch = 0.f; break;
    case ViewPreset::Left: yaw = -kPi * 0.5f; pitch = 0.f; break;
    case ViewPreset::Top: yaw = 0.f; pitch = kMaxPitch; break;
    case ViewPreset::Bottom: yaw = 0.f; pitch = -kMaxPitch; break;
  }
}

void OrbitCamera::frame(float radius, float aspect) {
  target = Vec3{0.f, 0.f, 0.f};
  const float halfV = fovY * 0.5f;
  const float halfH = std::atan(std::tan(halfV) * aspect);
  const float half = std::min(halfV, halfH);
  distance = clampf(radius / std::sin(half) * 1.05f, kMinDistance, kMaxDistance);
}

Vec3 OrbitCamera::eye() const {
  const float cp = std::cos(pitch);
  return target + Vec3{cp * std::sin(yaw), std::sin(pitch), cp * std::cos(yaw)} * distance;
}

Vec3 OrbitCamera::forward() const { return normalize(target - eye()); }
Vec3 OrbitCamera::right() const { return normalize(cross(forward(), Vec3{0.f, 1.f, 0.f})); }
Vec3 OrbitCamera::up() const { return cross(right(), forward()); }

Mat4 OrbitCamera::viewMatrix() const { return lookAt(eye(), target, Vec3{0.f, 1.f, 0.f}); }
Mat4 OrbitCamera::projMatrix(float aspect) const { return perspective(fovY, aspect, nearZ, farZ); }
Mat4 OrbitCamera::viewProj(float aspect) const { return mul(projMatrix(aspect), viewMatrix()); }

void OrbitCamera::pixelRay(float px, float py, float width, float height, Vec3& origin, Vec3& dir) const {
  const float aspect = width / height;
  const float tanHalf = std::tan(fovY * 0.5f);
  const float ndcX = 2.f * px / width - 1.f;
  const float ndcY = 1.f - 2.f * py / height;
  const Vec3 f = forward(), r = right(), u = up();
  origin = eye();
  dir = normalize(f + r * (ndcX * tanHalf * aspect) + u * (ndcY * tanHalf));
}

bool OrbitCamera::project(Vec3 p, float width, float height, float& px, float& py) const {
  const float aspect = width / height;
  const float tanHalf = std::tan(fovY * 0.5f);
  const Vec3 v = p - eye();
  const float z = dot(v, forward());
  if (z <= 1e-6f) return false;
  const float ndcX = dot(v, right()) / (z * tanHalf * aspect);
  const float ndcY = dot(v, up()) / (z * tanHalf);
  px = (ndcX * 0.5f + 0.5f) * width;
  py = (1.f - (ndcY * 0.5f + 0.5f)) * height;
  return true;
}

float OrbitCamera::worldPerPixel(float depth, float viewportHeight) const {
  return 2.f * std::tan(fovY * 0.5f) * depth / viewportHeight;
}

}  // namespace tuv
