// Câmera orbital no estilo do Blender: gira em torno de um alvo, com zoom e pan.
// Convenção: eixo Y para cima; yaw=0, pitch=0 olha o objeto "de frente" a partir de +Z.
#pragma once

#include "vec_math.h"

namespace tuv {

enum class ViewPreset : int { Front = 0, Back = 1, Right = 2, Left = 3, Top = 4, Bottom = 5 };

class OrbitCamera {
 public:
  Vec3 target{0.f, 0.f, 0.f};
  float distance = 3.f;
  float yaw = 0.6f;    // rad, em torno do eixo Y
  float pitch = 0.35f; // rad, limitado a +-kMaxPitch
  float fovY = 45.f * kPi / 180.f;
  float nearZ = 0.02f;
  float farZ = 60.f;

  static constexpr float kMaxPitch = 89.f * kPi / 180.f;
  static constexpr float kMinDistance = 0.25f;
  static constexpr float kMaxDistance = 40.f;

  // Rotação por arrasto, em pixels.
  void orbitPixels(float dx, float dy);
  // Pan em pixels da tela (arrastar o conteúdo junto com o dedo).
  void panPixels(float dx, float dy, float viewportHeight);
  // factor < 1 aproxima, > 1 afasta.
  void zoomBy(float factor);
  void setPreset(ViewPreset preset);
  // Enquadra uma esfera de `radius` centrada na origem.
  void frame(float radius, float aspect);

  Vec3 eye() const;
  Vec3 forward() const;
  Vec3 right() const;
  Vec3 up() const;
  Mat4 viewMatrix() const;
  Mat4 projMatrix(float aspect) const;
  Mat4 viewProj(float aspect) const;

  // Raio (origem e direção unitária) que passa pelo pixel (px,py); origem no canto superior esquerdo.
  void pixelRay(float px, float py, float width, float height, Vec3& origin, Vec3& dir) const;
  // Projeta um ponto 3D em pixels. Devolve false se estiver atrás da câmera.
  bool project(Vec3 p, float width, float height, float& px, float& py) const;
  // Tamanho de um pixel no mundo a uma profundidade `depth` (ao longo do eixo da câmera).
  float worldPerPixel(float depth, float viewportHeight) const;
};

}  // namespace tuv
