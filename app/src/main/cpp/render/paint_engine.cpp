#include "paint_engine.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "../core/log.h"
#include "../core/png_writer.h"
#include "gl_util.h"

namespace tuv {
namespace {

// ---------------------------------------------------------------------------------------------
// Shaders
// ---------------------------------------------------------------------------------------------

// Carimbo: desenha os triângulos no espaço UV (a posição de saída É a UV). O fragment shader
// recebe a posição 3D do texel e dá a forma do pincel como uma esfera em torno do ponto tocado.
const char* kDabVs = R"GLSL(#version 300 es
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNrm;
layout(location = 2) in vec2 aUv;
out vec3 vPos;
out vec3 vNrm;
void main() {
  vPos = aPos;
  vNrm = aNrm;
  gl_Position = vec4(aUv * 2.0 - 1.0, 0.0, 1.0);
}
)GLSL";

const char* kDabFs = R"GLSL(#version 300 es
precision highp float;
uniform vec3 uCenter;
uniform vec3 uNormal;
uniform float uRadius;
uniform float uHardness;
uniform vec4 uColor;   // rgb "reto", a = opacidade do pincel
uniform float uErase;
in vec3 vPos;
in vec3 vNrm;
out vec4 outColor;
void main() {
  float d = length(vPos - uCenter) / uRadius;
  if (d >= 1.0) discard;
  // Só pinta superfícies voltadas para o mesmo lado do ponto tocado: impede que a tinta
  // "vaze" para o lado de trás de partes finas do modelo.
  float facing = dot(normalize(vNrm), uNormal);
  if (facing <= 0.15) discard;
  float h = clamp(uHardness, 0.0, 0.999);
  float fall = (1.0 - smoothstep(h, 1.0, d)) * smoothstep(0.15, 0.45, facing);
  float a = uColor.a * fall;
  if (uErase > 0.5) {
    outColor = vec4(0.0, 0.0, 0.0, a);        // com blend (ZERO, 1-src.a) apaga proporcionalmente
  } else {
    outColor = vec4(uColor.rgb * a, a);       // premultiplicado
  }
}
)GLSL";

// Sangramento: tela cheia (triângulo gerado por gl_VertexID, sem buffers).
const char* kBleedVs = R"GLSL(#version 300 es
void main() {
  vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));
  gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
)GLSL";

const char* kBleedFs = R"GLSL(#version 300 es
precision highp float;
precision highp int;
precision highp usampler2D;
uniform sampler2D uPaint;
uniform usampler2D uMap;
out vec4 outColor;
void main() {
  ivec2 p = ivec2(gl_FragCoord.xy);
  uvec2 s = texelFetch(uMap, p, 0).rg;
  if (s.x == 65535u) {
    outColor = texelFetch(uPaint, p, 0);
  } else {
    outColor = texelFetch(uPaint, ivec2(s), 0);
  }
}
)GLSL";

const char* kMeshVs = R"GLSL(#version 300 es
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNrm;
layout(location = 2) in vec2 aUv;
uniform mat4 uMvp;
out vec3 vPos;
out vec3 vNrm;
out vec2 vUv;
void main() {
  vPos = aPos;
  vNrm = aNrm;
  vUv = aUv;
  gl_Position = uMvp * vec4(aPos, 1.0);
}
)GLSL";

const char* kMeshFs = R"GLSL(#version 300 es
precision highp float;
uniform sampler2D uTex;
uniform vec3 uEye;
uniform float uLit;
uniform vec4 uRings[8];
uniform int uRingCount;
in vec3 vPos;
in vec3 vNrm;
in vec2 vUv;
out vec4 outColor;
void main() {
  vec3 N = normalize(vNrm);
  vec3 V = normalize(uEye - vPos);
  if (dot(N, V) < 0.0) N = -N;   // iluminação de dupla face
  vec4 t = texture(uTex, vUv);   // premultiplicado
  vec3 albedo = t.rgb + (1.0 - t.a) * vec3(0.78);
  vec3 col = albedo;
  if (uLit > 0.5) {
    float key = max(dot(N, V), 0.0);                         // luz na câmera
    float fill = max(dot(N, normalize(vec3(0.5, 0.8, 0.3))), 0.0);
    float hemi = 0.5 + 0.5 * N.y;
    col = albedo * (0.22 * hemi + 0.52 * key + 0.30 * fill);
  }
  for (int i = 0; i < 8; ++i) {
    if (i >= uRingCount) break;
    float d = distance(vPos, uRings[i].xyz);
    float r = uRings[i].w;
    float w = max(r * 0.05, 0.0012);
    float e = abs(d - r);
    if (e < w * 2.4) col = mix(col, vec3(0.04), 0.65);
    if (e < w) col = vec3(1.0);
  }
  outColor = vec4(col, 1.0);
}
)GLSL";

const char* kPlaneVs = R"GLSL(#version 300 es
layout(location = 0) in vec3 aPos;
uniform mat4 uMvp;
void main() { gl_Position = uMvp * vec4(aPos, 1.0); }
)GLSL";

const char* kPlaneFs = R"GLSL(#version 300 es
precision mediump float;
uniform vec4 uColor;
out vec4 outColor;
void main() { outColor = uColor; }
)GLSL";

int levelsFor(int size) {
  int levels = 1;
  while ((size >> levels) > 0) ++levels;
  return levels;
}

}  // namespace

PaintEngine::PaintEngine() = default;
PaintEngine::~PaintEngine() = default;

void PaintEngine::setPendingAsset(std::shared_ptr<MeshAsset> asset) {
  std::lock_guard<std::mutex> lock(pendingMutex_);
  pending_ = std::move(asset);
}

// ---------------------------------------------------------------------------------------------
// Ciclo de vida GL
// ---------------------------------------------------------------------------------------------

bool PaintEngine::createGlResources() {
  progDab_ = buildProgram(kDabVs, kDabFs, "dab");
  progBleed_ = buildProgram(kBleedVs, kBleedFs, "bleed");
  progMesh_ = buildProgram(kMeshVs, kMeshFs, "mesh");
  progPlane_ = buildProgram(kPlaneVs, kPlaneFs, "plane");
  if (!progDab_ || !progBleed_ || !progMesh_ || !progPlane_) return false;

  uDabCenter_ = glGetUniformLocation(progDab_, "uCenter");
  uDabNormal_ = glGetUniformLocation(progDab_, "uNormal");
  uDabRadius_ = glGetUniformLocation(progDab_, "uRadius");
  uDabHardness_ = glGetUniformLocation(progDab_, "uHardness");
  uDabColor_ = glGetUniformLocation(progDab_, "uColor");
  uDabErase_ = glGetUniformLocation(progDab_, "uErase");
  uBleedPaint_ = glGetUniformLocation(progBleed_, "uPaint");
  uBleedMap_ = glGetUniformLocation(progBleed_, "uMap");
  uMeshMvp_ = glGetUniformLocation(progMesh_, "uMvp");
  uMeshTex_ = glGetUniformLocation(progMesh_, "uTex");
  uMeshEye_ = glGetUniformLocation(progMesh_, "uEye");
  uMeshLit_ = glGetUniformLocation(progMesh_, "uLit");
  uMeshRings_ = glGetUniformLocation(progMesh_, "uRings");
  uMeshRingCount_ = glGetUniformLocation(progMesh_, "uRingCount");
  uPlaneMvp_ = glGetUniformLocation(progPlane_, "uMvp");
  uPlaneColor_ = glGetUniformLocation(progPlane_, "uColor");

  glGenVertexArrays(1, &emptyVao_);
  glGenVertexArrays(1, &planeVao_);
  glGenBuffers(1, &planeVbo_);
  glBindVertexArray(planeVao_);
  glBindBuffer(GL_ARRAY_BUFFER, planeVbo_);
  glEnableVertexAttribArray(0);
  glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 12, nullptr);
  glBindVertexArray(0);
  return !checkGl("createGlResources");
}

void PaintEngine::destroyGlResources() {
  auto delProg = [](GLuint& p) {
    if (p) glDeleteProgram(p);
    p = 0;
  };
  delProg(progDab_);
  delProg(progBleed_);
  delProg(progMesh_);
  delProg(progPlane_);
  auto delBuf = [](GLuint& b) {
    if (b) glDeleteBuffers(1, &b);
    b = 0;
  };
  auto delVao = [](GLuint& v) {
    if (v) glDeleteVertexArrays(1, &v);
    v = 0;
  };
  auto delTex = [](GLuint& t) {
    if (t) glDeleteTextures(1, &t);
    t = 0;
  };
  auto delFbo = [](GLuint& f) {
    if (f) glDeleteFramebuffers(1, &f);
    f = 0;
  };
  delBuf(vbo_);
  delBuf(ebo_);
  delBuf(planeVbo_);
  delVao(vao_);
  delVao(emptyVao_);
  delVao(planeVao_);
  delTex(paintTex_);
  delTex(displayTex_);
  delTex(bleedMapTex_);
  delFbo(paintFbo_);
  delFbo(displayFbo_);
  vertexCount_ = 0;
}

void PaintEngine::releaseGl() {
  if (glReady_) destroyGlResources();
  glReady_ = false;
}

void PaintEngine::onSurfaceCreated() {
  // Se havia um contexto anterior, seus objetos já não existem: só zera os identificadores.
  progDab_ = progBleed_ = progMesh_ = progPlane_ = 0;
  vao_ = vbo_ = ebo_ = emptyVao_ = planeVao_ = planeVbo_ = 0;
  paintTex_ = displayTex_ = bleedMapTex_ = 0;
  paintFbo_ = displayFbo_ = 0;
  vertexCount_ = 0;
  glReady_ = createGlResources();
  if (!glReady_) {
    TUV_LOGE("Falha ao criar recursos GL");
    return;
  }
  if (asset_) {
    createTextures();
    uploadMeshBuffers();
    if (autosaveValid_ && !autosavePath_.empty()) readRaw(autosavePath_);
    markDirtyAll();
  }
}

void PaintEngine::onSurfaceChanged(int width, int height) {
  width_ = std::max(1, width);
  height_ = std::max(1, height);
}

void PaintEngine::frameObject() {
  float aspect = static_cast<float>(width_) / static_cast<float>(height_);
  float radius = asset_ ? std::max(0.2f, asset_->mesh.boundingRadius()) : 1.f;
  camera_.frame(radius, aspect);
}

bool PaintEngine::applyPendingAsset() {
  std::shared_ptr<MeshAsset> next;
  {
    std::lock_guard<std::mutex> lock(pendingMutex_);
    next = std::move(pending_);
    pending_.reset();
  }
  if (!next) return false;
  asset_ = std::move(next);
  autosaveValid_ = false;
  if (glReady_) {
    createTextures();
    uploadMeshBuffers();
    markDirtyAll();
  }
  stroking_ = false;
  haveLast_ = false;
  rings_.clear();
  frameObject();
  return true;
}

void PaintEngine::createTextures() {
  auto delTex = [](GLuint& t) {
    if (t) glDeleteTextures(1, &t);
    t = 0;
  };
  auto delFbo = [](GLuint& f) {
    if (f) glDeleteFramebuffers(1, &f);
    f = 0;
  };
  delTex(paintTex_);
  delTex(displayTex_);
  delTex(bleedMapTex_);
  delFbo(paintFbo_);
  delFbo(displayFbo_);

  const int n = asset_->texSize;
  mipLevels_ = levelsFor(n);

  glGenTextures(1, &paintTex_);
  glBindTexture(GL_TEXTURE_2D, paintTex_);
  glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, n, n);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

  glGenTextures(1, &displayTex_);
  glBindTexture(GL_TEXTURE_2D, displayTex_);
  glTexStorage2D(GL_TEXTURE_2D, mipLevels_, GL_RGBA8, n, n);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  setPixelPerfect(pixelPerfect_);

  glGenTextures(1, &bleedMapTex_);
  glBindTexture(GL_TEXTURE_2D, bleedMapTex_);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RG16UI, n, n, 0, GL_RG_INTEGER, GL_UNSIGNED_SHORT, asset_->bleed.map.data());
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

  glGenFramebuffers(1, &paintFbo_);
  glBindFramebuffer(GL_FRAMEBUFFER, paintFbo_);
  glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, paintTex_, 0);
  if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) TUV_LOGE("FBO de pintura incompleto");
  glClearColor(0.f, 0.f, 0.f, 0.f);
  glClear(GL_COLOR_BUFFER_BIT);

  glGenFramebuffers(1, &displayFbo_);
  glBindFramebuffer(GL_FRAMEBUFFER, displayFbo_);
  glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, displayTex_, 0);
  if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) TUV_LOGE("FBO de exibição incompleto");
  glClear(GL_COLOR_BUFFER_BIT);
  glBindFramebuffer(GL_FRAMEBUFFER, 0);

  glBindTexture(GL_TEXTURE_2D, displayTex_);
  glGenerateMipmap(GL_TEXTURE_2D);
  mipsStale_ = false;
  checkGl("createTextures");
}

void PaintEngine::setPixelPerfect(bool on) {
  pixelPerfect_ = on;
  if (!glReady_ || !displayTex_) return;
  glBindTexture(GL_TEXTURE_2D, displayTex_);
  if (on) {
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  } else {
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  }
}

void PaintEngine::uploadMeshBuffers() {
  if (vao_) glDeleteVertexArrays(1, &vao_);
  if (vbo_) glDeleteBuffers(1, &vbo_);
  if (ebo_) glDeleteBuffers(1, &ebo_);
  vao_ = vbo_ = ebo_ = 0;

  const Mesh& m = asset_->mesh;
  const size_t corners = 3 * m.triCount();
  std::vector<float> data(corners * 8);
  for (size_t c = 0; c < corners; ++c) {
    const Vec3& p = m.positions[m.triVerts[c]];
    const Vec3& n = m.cornerNormal[c];
    const Vec2& uv = m.cornerUV[c];
    float* d = &data[c * 8];
    d[0] = p.x;
    d[1] = p.y;
    d[2] = p.z;
    d[3] = n.x;
    d[4] = n.y;
    d[5] = n.z;
    d[6] = uv.x;
    d[7] = uv.y;
  }
  vertexCount_ = static_cast<GLsizei>(corners);

  glGenVertexArrays(1, &vao_);
  glGenBuffers(1, &vbo_);
  glGenBuffers(1, &ebo_);
  glBindVertexArray(vao_);
  glBindBuffer(GL_ARRAY_BUFFER, vbo_);
  glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(data.size() * sizeof(float)), data.data(), GL_STATIC_DRAW);
  glEnableVertexAttribArray(0);
  glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 32, reinterpret_cast<const void*>(0));
  glEnableVertexAttribArray(1);
  glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 32, reinterpret_cast<const void*>(12));
  glEnableVertexAttribArray(2);
  glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, 32, reinterpret_cast<const void*>(24));
  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo_);  // guardado no VAO
  glBindVertexArray(0);
  checkGl("uploadMeshBuffers");
}

void PaintEngine::markDirtyAll() {
  dirty_.u0 = 0.f;
  dirty_.v0 = 0.f;
  dirty_.u1 = 1.f;
  dirty_.v1 = 1.f;
}

// ---------------------------------------------------------------------------------------------
// Pintura
// ---------------------------------------------------------------------------------------------

void PaintEngine::bindPaintTarget() {
  const int n = asset_->texSize;
  glBindFramebuffer(GL_FRAMEBUFFER, paintFbo_);
  glViewport(0, 0, n, n);
  glDisable(GL_SCISSOR_TEST);
  glDisable(GL_DEPTH_TEST);
  glDisable(GL_CULL_FACE);
  glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
  glEnable(GL_BLEND);
  if (brush_.erase) {
    glBlendFunc(GL_ZERO, GL_ONE_MINUS_SRC_ALPHA);
  } else {
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
  }
  glUseProgram(progDab_);
  glUniform1f(uDabHardness_, brush_.hardness);
  glUniform4f(uDabColor_, brush_.r, brush_.g, brush_.b, clampf(brush_.opacity, 0.f, 1.f));
  glUniform1f(uDabErase_, brush_.erase ? 1.f : 0.f);
  glBindVertexArray(vao_);
}

void PaintEngine::doDab(Vec3 center, Vec3 normal, float radius) {
  dabTris_.clear();
  asset_->bvh.querySphere(asset_->mesh, center, radius, dabTris_);
  if (dabTris_.empty()) return;

  const Mesh& m = asset_->mesh;
  dabIndices_.resize(dabTris_.size() * 3);
  for (size_t i = 0; i < dabTris_.size(); ++i) {
    const uint32_t t = dabTris_[i];
    for (int k = 0; k < 3; ++k) {
      dabIndices_[3 * i + k] = 3 * t + k;
      const Vec2& uv = m.cornerUV[3 * t + k];
      dirty_.u0 = std::min(dirty_.u0, uv.x);
      dirty_.v0 = std::min(dirty_.v0, uv.y);
      dirty_.u1 = std::max(dirty_.u1, uv.x);
      dirty_.v1 = std::max(dirty_.v1, uv.y);
    }
  }
  glUniform3f(uDabCenter_, center.x, center.y, center.z);
  glUniform3f(uDabNormal_, normal.x, normal.y, normal.z);
  glUniform1f(uDabRadius_, radius);
  glBufferData(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLsizeiptr>(dabIndices_.size() * sizeof(uint32_t)),
               dabIndices_.data(), GL_STREAM_DRAW);
  glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(dabIndices_.size()), GL_UNSIGNED_INT, nullptr);
  ++dabCount_;
}

void PaintEngine::stampAtPixel(float x, float y) {
  Vec3 o, d;
  camera_.pixelRay(x, y, static_cast<float>(width_), static_cast<float>(height_), o, d);
  RayHit hit;
  if (!asset_->bvh.raycast(asset_->mesh, o, d, 1e30f, hit)) return;
  const float depth = dot(hit.position - camera_.eye(), camera_.forward());
  const float radius = std::max(1e-5f, 0.5f * brush_.sizePx * camera_.worldPerPixel(depth, static_cast<float>(height_)));

  doDab(hit.position, hit.normal, radius);
  if (rings_.size() < 8) rings_.push_back({hit.position.x, hit.position.y, hit.position.z, radius});

  // Réplicas por simetria: ponto 3D e normal espelhados em relação ao plano do objeto.
  uint8_t masks[7];
  const int n = mirrorMasks(symmetry_, masks);
  for (int i = 0; i < n; ++i) {
    const Vec3 mp = mirrorPoint(hit.position, symmetry_.origin, masks[i]);
    const Vec3 mn = mirrorDir(hit.normal, masks[i]);
    doDab(mp, mn, radius);
    if (rings_.size() < 8) rings_.push_back({mp.x, mp.y, mp.z, radius});
  }
}

void PaintEngine::strokeBegin() {
  if (!asset_ || !glReady_) return;
  stroking_ = true;
  haveLast_ = false;
  carry_ = 0.f;
  rings_.clear();
}

void PaintEngine::strokeMove(float x, float y) {
  if (!stroking_ || !asset_ || !glReady_) return;
  rings_.clear();
  bindPaintTarget();

  if (!haveLast_) {
    stampAtPixel(x, y);
    haveLast_ = true;
    lastX_ = x;
    lastY_ = y;
    carry_ = 0.f;
  } else {
    const float dx = x - lastX_, dy = y - lastY_;
    const float dist = std::sqrt(dx * dx + dy * dy);
    if (dist > 1e-4f) {
      const float spacing = std::max(1.f, 0.15f * brush_.sizePx);
      float pos = spacing - carry_;
      int guard = 0;
      while (pos <= dist && guard++ < 4000) {
        const float t = pos / dist;
        stampAtPixel(lastX_ + dx * t, lastY_ + dy * t);
        pos += spacing;
      }
      carry_ = dist - (pos - spacing);
      lastX_ = x;
      lastY_ = y;
    }
  }

  glDisable(GL_BLEND);
  glBindVertexArray(0);
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void PaintEngine::strokeEnd() {
  stroking_ = false;
  haveLast_ = false;
  rings_.clear();
  mipsStale_ = mipsStale_ || !dirty_.empty();
}

// ---------------------------------------------------------------------------------------------
// Quadro
// ---------------------------------------------------------------------------------------------

void PaintEngine::bleedPass() {
  if (dirty_.empty() || !asset_) return;
  const int n = asset_->texSize;
  const int margin = asset_->bleed.radius + 2;
  int x0 = static_cast<int>(std::floor(dirty_.u0 * n)) - margin;
  int y0 = static_cast<int>(std::floor(dirty_.v0 * n)) - margin;
  int x1 = static_cast<int>(std::ceil(dirty_.u1 * n)) + margin;
  int y1 = static_cast<int>(std::ceil(dirty_.v1 * n)) + margin;
  x0 = std::max(0, x0);
  y0 = std::max(0, y0);
  x1 = std::min(n, x1);
  y1 = std::min(n, y1);
  dirty_ = DirtyRect();
  if (x1 <= x0 || y1 <= y0) return;

  glBindFramebuffer(GL_FRAMEBUFFER, displayFbo_);
  glViewport(0, 0, n, n);
  glEnable(GL_SCISSOR_TEST);
  glScissor(x0, y0, x1 - x0, y1 - y0);
  glDisable(GL_BLEND);
  glDisable(GL_DEPTH_TEST);
  glDisable(GL_CULL_FACE);
  glUseProgram(progBleed_);
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, paintTex_);
  glUniform1i(uBleedPaint_, 0);
  glActiveTexture(GL_TEXTURE1);
  glBindTexture(GL_TEXTURE_2D, bleedMapTex_);
  glUniform1i(uBleedMap_, 1);
  glBindVertexArray(emptyVao_);
  glDrawArrays(GL_TRIANGLES, 0, 3);
  glBindVertexArray(0);
  glDisable(GL_SCISSOR_TEST);
  glActiveTexture(GL_TEXTURE0);
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
  mipsStale_ = true;
}

void PaintEngine::drawSymmetryPlanes(const Mat4& viewProj) {
  if (!symmetry_.showPlane || !(symmetry_.x || symmetry_.y || symmetry_.z)) return;
  const float e = 1.25f;
  const Vec3 o = symmetry_.origin;
  glUseProgram(progPlane_);
  glUniformMatrix4fv(uPlaneMvp_, 1, GL_FALSE, viewProj.m);
  glBindVertexArray(planeVao_);
  glBindBuffer(GL_ARRAY_BUFFER, planeVbo_);
  glEnable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  glDepthMask(GL_FALSE);

  struct Axis {
    bool on;
    float color[3];
  };
  const Axis axes[3] = {{symmetry_.x, {1.f, 0.25f, 0.25f}}, {symmetry_.y, {0.3f, 0.9f, 0.3f}}, {symmetry_.z, {0.3f, 0.5f, 1.f}}};
  for (int a = 0; a < 3; ++a) {
    if (!axes[a].on) continue;
    Vec3 q[4];
    for (int k = 0; k < 4; ++k) {
      const float s1 = (k == 0 || k == 3) ? -e : e;
      const float s2 = (k < 2) ? -e : e;
      if (a == 0) q[k] = {o.x, o.y + s1, o.z + s2};
      else if (a == 1) q[k] = {o.x + s1, o.y, o.z + s2};
      else q[k] = {o.x + s1, o.y + s2, o.z};
    }
    const float tri[18] = {q[0].x, q[0].y, q[0].z, q[1].x, q[1].y, q[1].z, q[2].x, q[2].y, q[2].z,
                           q[0].x, q[0].y, q[0].z, q[2].x, q[2].y, q[2].z, q[3].x, q[3].y, q[3].z};
    glBufferData(GL_ARRAY_BUFFER, sizeof(tri), tri, GL_STREAM_DRAW);
    glUniform4f(uPlaneColor_, axes[a].color[0], axes[a].color[1], axes[a].color[2], 0.16f);
    glDrawArrays(GL_TRIANGLES, 0, 6);
    const float loop[12] = {q[0].x, q[0].y, q[0].z, q[1].x, q[1].y, q[1].z,
                            q[2].x, q[2].y, q[2].z, q[3].x, q[3].y, q[3].z};
    glBufferData(GL_ARRAY_BUFFER, sizeof(loop), loop, GL_STREAM_DRAW);
    glUniform4f(uPlaneColor_, axes[a].color[0], axes[a].color[1], axes[a].color[2], 0.85f);
    glDrawArrays(GL_LINE_LOOP, 0, 4);
  }
  glDepthMask(GL_TRUE);
  glDisable(GL_BLEND);
  glBindVertexArray(0);
}

void PaintEngine::drawScene() {
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
  glViewport(0, 0, width_, height_);
  glDisable(GL_SCISSOR_TEST);
  glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
  glDepthMask(GL_TRUE);
  glClearColor(0.15f, 0.16f, 0.18f, 1.f);
  glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
  if (!asset_ || !glReady_ || vertexCount_ == 0) return;

  glEnable(GL_DEPTH_TEST);
  glDepthFunc(GL_LEQUAL);
  glDisable(GL_CULL_FACE);
  glDisable(GL_BLEND);

  const float aspect = static_cast<float>(width_) / static_cast<float>(height_);
  const Mat4 vp = camera_.viewProj(aspect);
  const Vec3 eye = camera_.eye();

  glUseProgram(progMesh_);
  glUniformMatrix4fv(uMeshMvp_, 1, GL_FALSE, vp.m);
  glUniform3f(uMeshEye_, eye.x, eye.y, eye.z);
  glUniform1f(uMeshLit_, lit_ ? 1.f : 0.f);
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, displayTex_);
  glUniform1i(uMeshTex_, 0);

  float ringData[32] = {0};
  int ringCount = 0;
  if (stroking_) {
    for (const Vec4Ring& r : rings_) {
      if (ringCount >= 8) break;
      ringData[ringCount * 4 + 0] = r.x;
      ringData[ringCount * 4 + 1] = r.y;
      ringData[ringCount * 4 + 2] = r.z;
      ringData[ringCount * 4 + 3] = r.r;
      ++ringCount;
    }
  }
  glUniform4fv(uMeshRings_, 8, ringData);
  glUniform1i(uMeshRingCount_, ringCount);

  glBindVertexArray(vao_);
  glDrawArrays(GL_TRIANGLES, 0, vertexCount_);
  glBindVertexArray(0);

  drawSymmetryPlanes(vp);
}

void PaintEngine::onDrawFrame() {
  applyPendingAsset();
  if (glReady_ && asset_) {
    bleedPass();
    ++framesSinceMip_;
    if (mipsStale_ && (framesSinceMip_ >= 8 || !stroking_)) {
      glBindTexture(GL_TEXTURE_2D, displayTex_);
      glGenerateMipmap(GL_TEXTURE_2D);
      mipsStale_ = false;
      framesSinceMip_ = 0;
    }
  }
  drawScene();
}

// ---------------------------------------------------------------------------------------------
// Arquivos e leitura de pixels
// ---------------------------------------------------------------------------------------------

bool PaintEngine::readPaintTexel(int x, int y, uint8_t rgba[4]) {
  if (!glReady_ || !asset_ || !paintFbo_) return false;
  glBindFramebuffer(GL_FRAMEBUFFER, paintFbo_);
  glReadPixels(x, y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
  return !checkGl("readPaintTexel");
}

bool PaintEngine::readDisplayTexel(int x, int y, uint8_t rgba[4]) {
  if (!glReady_ || !asset_ || !displayFbo_) return false;
  glBindFramebuffer(GL_FRAMEBUFFER, displayFbo_);
  glReadPixels(x, y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
  return !checkGl("readDisplayTexel");
}

int PaintEngine::exportPng(const std::string& path) {
  if (!glReady_ || !asset_) return 1;
  const int n = asset_->texSize;
  PngWriter png;
  if (!png.open(path, n, n)) return 2;

  const int chunk = std::max(1, std::min(n, (4 * 1024 * 1024) / (n * 4)));  // ~4 MB por leitura
  std::vector<uint8_t> buf(static_cast<size_t>(chunk) * n * 4);
  std::vector<uint8_t> row(static_cast<size_t>(n) * 4);
  glBindFramebuffer(GL_FRAMEBUFFER, paintFbo_);
  glPixelStorei(GL_PACK_ALIGNMENT, 4);
  bool ok = true;
  // PNG: primeira linha = topo (v=1). A textura GL tem a linha 0 em v=0, então vamos de cima p/ baixo.
  for (int top = n; top > 0 && ok; top -= chunk) {
    const int y0 = std::max(0, top - chunk);
    const int rows = top - y0;
    glReadPixels(0, y0, n, rows, GL_RGBA, GL_UNSIGNED_BYTE, buf.data());
    for (int r = rows - 1; r >= 0 && ok; --r) {
      const uint8_t* src = &buf[static_cast<size_t>(r) * n * 4];
      for (int x = 0; x < n; ++x) {
        const uint8_t a = src[x * 4 + 3];
        if (a == 0) {
          row[x * 4 + 0] = row[x * 4 + 1] = row[x * 4 + 2] = 0;
          row[x * 4 + 3] = 0;
        } else if (a == 255) {
          std::memcpy(&row[x * 4], &src[x * 4], 4);
        } else {
          for (int c = 0; c < 3; ++c) {
            const int v = (src[x * 4 + c] * 255 + a / 2) / a;  // desfaz a pré-multiplicação
            row[x * 4 + c] = static_cast<uint8_t>(v > 255 ? 255 : v);
          }
          row[x * 4 + 3] = a;
        }
      }
      ok = png.writeRow(row.data());
    }
  }
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
  if (!ok) return 3;
  return png.close() ? 0 : 3;
}

// Formato bruto do autosave: "TUVR", int32 tamanho, depois N*N*4 bytes (premultiplicado, linha 0 = v 0).
bool PaintEngine::saveRaw(const std::string& path) {
  if (!glReady_ || !asset_) return false;
  const int n = asset_->texSize;
  FILE* f = std::fopen(path.c_str(), "wb");
  if (!f) return false;
  const char magic[4] = {'T', 'U', 'V', 'R'};
  int32_t size = n;
  bool ok = std::fwrite(magic, 1, 4, f) == 4 && std::fwrite(&size, 4, 1, f) == 1;
  const int chunk = std::max(1, std::min(n, (4 * 1024 * 1024) / (n * 4)));
  std::vector<uint8_t> buf(static_cast<size_t>(chunk) * n * 4);
  glBindFramebuffer(GL_FRAMEBUFFER, paintFbo_);
  glPixelStorei(GL_PACK_ALIGNMENT, 4);
  for (int y0 = 0; y0 < n && ok; y0 += chunk) {
    const int rows = std::min(chunk, n - y0);
    glReadPixels(0, y0, n, rows, GL_RGBA, GL_UNSIGNED_BYTE, buf.data());
    ok = std::fwrite(buf.data(), 1, static_cast<size_t>(rows) * n * 4, f) == static_cast<size_t>(rows) * n * 4;
  }
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
  ok = (std::fclose(f) == 0) && ok;
  return ok;
}

bool PaintEngine::readRaw(const std::string& path) {
  if (!glReady_ || !asset_) return false;
  const int n = asset_->texSize;
  FILE* f = std::fopen(path.c_str(), "rb");
  if (!f) return false;
  char magic[4];
  int32_t size = 0;
  bool ok = std::fread(magic, 1, 4, f) == 4 && std::memcmp(magic, "TUVR", 4) == 0 && std::fread(&size, 4, 1, f) == 1 && size == n;
  if (ok) {
    const int chunk = std::max(1, std::min(n, (4 * 1024 * 1024) / (n * 4)));
    std::vector<uint8_t> buf(static_cast<size_t>(chunk) * n * 4);
    glBindTexture(GL_TEXTURE_2D, paintTex_);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    for (int y0 = 0; y0 < n && ok; y0 += chunk) {
      const int rows = std::min(chunk, n - y0);
      ok = std::fread(buf.data(), 1, static_cast<size_t>(rows) * n * 4, f) == static_cast<size_t>(rows) * n * 4;
      if (ok) glTexSubImage2D(GL_TEXTURE_2D, 0, 0, y0, n, rows, GL_RGBA, GL_UNSIGNED_BYTE, buf.data());
    }
  }
  std::fclose(f);
  if (ok) markDirtyAll();
  return ok;
}

bool PaintEngine::autosave() {
  if (autosavePath_.empty() || !glReady_ || !asset_) return false;
  autosaveValid_ = saveRaw(autosavePath_);
  return autosaveValid_;
}

void PaintEngine::clearTexture() {
  if (!glReady_ || !asset_) return;
  glBindFramebuffer(GL_FRAMEBUFFER, paintFbo_);
  glDisable(GL_SCISSOR_TEST);
  glClearColor(0.f, 0.f, 0.f, 0.f);
  glClear(GL_COLOR_BUFFER_BIT);
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
  markDirtyAll();
}

}  // namespace tuv
