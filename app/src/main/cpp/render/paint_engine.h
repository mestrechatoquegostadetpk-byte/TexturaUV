// Motor de pintura e visualização (OpenGL ES 3.0).
//
// Fluxo de pintura (tudo na GPU):
//   toque -> raio da câmera -> BVH -> ponto 3D + normal na malha
//   -> "carimbo" (dab): desenha, no espaço UV, os triângulos próximos do ponto, e o fragment
//      shader mede a distância 3D de cada texel ao ponto (esfera do pincel) para dar a forma
//      do pincel. A pintura vai para `paintTex` (renderização em textura, sem passar pela CPU).
//   -> passada de sangramento: copia `paintTex` -> `displayTex`, estendendo a cor das ilhas
//      para além das bordas (usa o mapa de sangramento da UV).
//   -> o viewport 3D amostra `displayTex`.
//
// Convenções: textura premultiplicada (RGBA8). Origem da UV: v=0 é a LINHA 0 (embaixo); o PNG
// exportado usa v=1 no topo, como o padrão OBJ/glTF.
//
// Threading: todos os métodos (exceto setPendingAsset) devem rodar na thread GL.
#pragma once

#include <GLES3/gl3.h>

#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "../core/camera.h"
#include "../core/mesh_asset.h"
#include "../core/symmetry.h"

namespace tuv {

// Anel de cursor: centro (x,y,z) no espaço do objeto + raio no mundo.
struct Vec4Ring {
  float x = 0.f, y = 0.f, z = 0.f, r = 0.f;
};

struct BrushSettings {
  float r = 0.9f, g = 0.1f, b = 0.1f;  // cor (sRGB "de tela", não premultiplicada)
  float sizePx = 48.f;                 // diâmetro na tela, em pixels
  float opacity = 1.f;                 // 0..1 (por carimbo; ver "fluxo" na documentação)
  float hardness = 0.7f;               // 0 (macio) .. 1 (duro)
  bool erase = false;
};

class PaintEngine {
 public:
  PaintEngine();
  ~PaintEngine();

  // Qualquer thread: entrega um modelo já construído; é adotado no próximo applyPendingAsset().
  void setPendingAsset(std::shared_ptr<MeshAsset> asset);

  // ---- Thread GL ----
  void onSurfaceCreated();                 // (re)cria recursos GL; chamada a cada novo contexto
  void onSurfaceChanged(int width, int height);
  void onDrawFrame();
  void releaseGl();                        // libera tudo (contexto ainda válido)
  bool applyPendingAsset();                // true se um novo modelo foi adotado

  // Câmera.
  void orbit(float dx, float dy) { camera_.orbitPixels(dx, dy); }
  void pan(float dx, float dy) { camera_.panPixels(dx, dy, static_cast<float>(height_)); }
  void zoom(float factor) { camera_.zoomBy(factor); }
  void setView(int preset) { camera_.setPreset(static_cast<ViewPreset>(preset)); }
  void frameObject();

  // Configurações.
  void setBrush(const BrushSettings& b) { brush_ = b; }
  void setSymmetry(const SymmetrySettings& s) { symmetry_ = s; }
  void setShading(bool lit) { lit_ = lit; }
  void setPixelPerfect(bool on);
  void setAutosavePath(const std::string& path) { autosavePath_ = path; }

  // Traço (coordenadas em pixels da view, origem no canto superior esquerdo).
  void strokeBegin();
  void strokeMove(float x, float y);
  void strokeEnd();

  // Arquivos.
  int exportPng(const std::string& path);  // 0 = ok
  bool autosave();
  void clearTexture();

  bool hasModel() const { return asset_ != nullptr; }
  int texSize() const { return asset_ ? asset_->texSize : 0; }
  // Contadores para testes/diagnóstico.
  uint64_t dabCount() const { return dabCount_; }
  const OrbitCamera& camera() const { return camera_; }
  OrbitCamera& camera() { return camera_; }

  // Lê o texel (x,y) da textura de pintura (RGBA premultiplicado) — usado nos testes.
  bool readPaintTexel(int x, int y, uint8_t rgba[4]);
  bool readDisplayTexel(int x, int y, uint8_t rgba[4]);

 private:
  struct DirtyRect {
    float u0 = 1.f, v0 = 1.f, u1 = 0.f, v1 = 0.f;  // vazio quando u0 > u1
    bool empty() const { return u0 > u1 || v0 > v1; }
  };

  bool createGlResources();
  void destroyGlResources();
  void uploadMeshBuffers();
  void createTextures();
  void doDab(Vec3 center, Vec3 normal, float radius);
  void stampAtPixel(float x, float y);
  void bleedPass();
  void drawScene();
  void drawSymmetryPlanes(const Mat4& viewProj);
  void markDirtyAll();
  bool readRaw(const std::string& path);
  bool saveRaw(const std::string& path);
  void bindPaintTarget();

  // Dados CPU.
  std::shared_ptr<MeshAsset> asset_;
  std::mutex pendingMutex_;
  std::shared_ptr<MeshAsset> pending_;

  // Estado.
  OrbitCamera camera_;
  BrushSettings brush_;
  SymmetrySettings symmetry_;
  bool lit_ = true;
  bool pixelPerfect_ = false;
  int width_ = 1, height_ = 1;
  std::string autosavePath_;
  bool autosaveValid_ = false;

  // Traço.
  bool stroking_ = false;
  bool haveLast_ = false;
  float lastX_ = 0.f, lastY_ = 0.f;
  float carry_ = 0.f;  // distância já percorrida desde o último carimbo (px)
  std::vector<Vec4Ring> rings_;  // definido abaixo (anéis de cursor)
  uint64_t dabCount_ = 0;
  std::vector<uint32_t> dabTris_;
  std::vector<uint32_t> dabIndices_;

  // Sujeira (região da textura a refazer no sangramento).
  DirtyRect dirty_;
  int framesSinceMip_ = 0;
  bool mipsStale_ = false;

  // Recursos GL.
  bool glReady_ = false;
  GLuint progDab_ = 0, progBleed_ = 0, progMesh_ = 0, progPlane_ = 0;
  GLuint vao_ = 0, vbo_ = 0, ebo_ = 0, emptyVao_ = 0, planeVao_ = 0, planeVbo_ = 0;
  GLuint paintTex_ = 0, displayTex_ = 0, bleedMapTex_ = 0;
  GLuint paintFbo_ = 0, displayFbo_ = 0;
  int mipLevels_ = 1;
  GLsizei vertexCount_ = 0;

  // Locais de uniformes.
  GLint uDabCenter_ = -1, uDabNormal_ = -1, uDabRadius_ = -1, uDabHardness_ = -1, uDabColor_ = -1, uDabErase_ = -1;
  GLint uBleedPaint_ = -1, uBleedMap_ = -1;
  GLint uMeshMvp_ = -1, uMeshTex_ = -1, uMeshEye_ = -1, uMeshLit_ = -1, uMeshRings_ = -1, uMeshRingCount_ = -1;
  GLint uPlaneMvp_ = -1, uPlaneColor_ = -1;
};

}  // namespace tuv
