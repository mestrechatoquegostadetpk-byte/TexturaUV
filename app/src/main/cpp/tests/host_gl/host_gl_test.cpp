// Teste de integração do motor de pintura, rodando em GL por software (Mesa) no computador.
// Cria um contexto EGL sem janela, carrega uma esfera, pinta de verdade na GPU virtual e confere
// os texels lidos de volta, o sangramento, a simetria, a borracha, o PNG e a restauração do autosave.
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <zlib.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "../../core/mesh_asset.h"
#include "../../render/paint_engine.h"

using namespace tuv;

static int g_checks = 0, g_failed = 0;
#define CHECK(cond)                                                              \
  do {                                                                           \
    ++g_checks;                                                                  \
    if (!(cond)) {                                                               \
      ++g_failed;                                                                \
      std::fprintf(stderr, "  FALHOU %s:%d: %s\n", __FILE__, __LINE__, #cond);   \
    }                                                                            \
  } while (0)

// Esfera SEM UV (força a projeção cúbica provisória), triângulos voltados para fora.
static std::string sphereNoUv(int seg, int rings) {
  std::string s;
  char buf[128];
  for (int r = 0; r <= rings; ++r)
    for (int k = 0; k <= seg; ++k) {
      float th = kPi * r / rings, ph = 2.f * kPi * k / seg;
      std::snprintf(buf, sizeof buf, "v %f %f %f\n", std::sin(th) * std::cos(ph), std::cos(th), std::sin(th) * std::sin(ph));
      s += buf;
    }
  auto idx = [&](int r, int k) { return r * (seg + 1) + k + 1; };
  for (int r = 0; r < rings; ++r)
    for (int k = 0; k < seg; ++k) {
      int a = idx(r, k), b = idx(r, k + 1), c = idx(r + 1, k + 1), d = idx(r + 1, k);
      if (r != 0) { std::snprintf(buf, sizeof buf, "f %d %d %d\n", a, c, d); s += buf; }
      if (r != rings - 1) { std::snprintf(buf, sizeof buf, "f %d %d %d\n", a, b, c); s += buf; }
    }
  return s;
}

struct Png {
  int w = 0, h = 0;
  std::vector<uint8_t> px;  // RGBA, linha 0 = topo
};

static bool readPng(const char* path, Png& out) {
  FILE* f = std::fopen(path, "rb");
  if (!f) return false;
  std::vector<uint8_t> file;
  uint8_t b[8192];
  size_t n;
  while ((n = std::fread(b, 1, sizeof b, f)) > 0) file.insert(file.end(), b, b + n);
  std::fclose(f);
  size_t pos = 8;
  std::vector<uint8_t> idat;
  while (pos + 12 <= file.size()) {
    uint32_t len = (file[pos] << 24) | (file[pos + 1] << 16) | (file[pos + 2] << 8) | file[pos + 3];
    std::string type(reinterpret_cast<char*>(&file[pos + 4]), 4);
    const uint8_t* d = &file[pos + 8];
    if (type == "IHDR") {
      out.w = (d[0] << 24) | (d[1] << 16) | (d[2] << 8) | d[3];
      out.h = (d[4] << 24) | (d[5] << 16) | (d[6] << 8) | d[7];
    } else if (type == "IDAT") {
      idat.insert(idat.end(), d, d + len);
    }
    pos += 12 + len;
  }
  std::vector<uint8_t> raw((size_t)(out.w * 4 + 1) * out.h);
  uLongf rl = raw.size();
  if (uncompress(raw.data(), &rl, idat.data(), idat.size()) != Z_OK) return false;
  out.px.resize((size_t)out.w * out.h * 4);
  for (int y = 0; y < out.h; ++y) std::memcpy(&out.px[(size_t)y * out.w * 4], &raw[(size_t)y * (out.w * 4 + 1) + 1], out.w * 4);
  return true;
}

// UV do ponto atingido pelo pixel (px,py), usando a mesma câmera do motor.
static bool uvAtPixel(PaintEngine& e, const MeshAsset& a, float px, float py, float w, float h, Vec2& uv, Vec3* pos = nullptr) {
  Vec3 o, d;
  e.camera().pixelRay(px, py, w, h, o, d);
  RayHit hit;
  if (!a.bvh.raycast(a.mesh, o, d, 1e30f, hit)) return false;
  uv = hit.uv;
  if (pos) *pos = hit.position;
  return true;
}

int main() {
  // ---- EGL sem janela ----
  EGLDisplay dpy = eglGetDisplay(EGL_DEFAULT_DISPLAY);
  EGLint maj, min;
  if (!eglInitialize(dpy, &maj, &min)) { std::fprintf(stderr, "eglInitialize falhou\n"); return 2; }
  eglBindAPI(EGL_OPENGL_ES_API);
  const EGLint cfgAttr[] = {EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT,
                            EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8, EGL_DEPTH_SIZE, 24, EGL_NONE};
  EGLConfig cfg;
  EGLint ncfg = 0;
  if (!eglChooseConfig(dpy, cfgAttr, &cfg, 1, &ncfg) || ncfg < 1) { std::fprintf(stderr, "sem config EGL\n"); return 2; }
  const EGLint pbAttr[] = {EGL_WIDTH, 256, EGL_HEIGHT, 256, EGL_NONE};
  EGLSurface surf = eglCreatePbufferSurface(dpy, cfg, pbAttr);
  const EGLint ctxAttr[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
  EGLContext ctx = eglCreateContext(dpy, cfg, EGL_NO_CONTEXT, ctxAttr);
  if (!surf || !ctx || !eglMakeCurrent(dpy, surf, surf, ctx)) { std::fprintf(stderr, "contexto EGL falhou\n"); return 2; }

  const int N = 256;
  const float W = 256, H = 256;
  std::string obj = sphereNoUv(48, 24);
  std::shared_ptr<MeshAsset> asset;
  CHECK(buildAssetFromObj(reinterpret_cast<const uint8_t*>(obj.data()), obj.size(), N, asset) == ObjError::Ok);

  PaintEngine eng;
  eng.setAutosavePath("/tmp/tuv_host_autosave.raw");
  eng.onSurfaceCreated();
  eng.onSurfaceChanged(256, 256);
  eng.setPendingAsset(asset);
  eng.onDrawFrame();  // adota o modelo, cria texturas, desenha
  CHECK(eng.hasModel() && eng.texSize() == N);
  CHECK(glGetError() == GL_NO_ERROR);
  eng.setView(0);  // frente
  eng.frameObject();

  // ---- Pincel duro, vermelho, no centro ----
  BrushSettings br;
  br.r = 1.f; br.g = 0.f; br.b = 0.f; br.sizePx = 50.f; br.opacity = 1.f; br.hardness = 1.f;
  eng.setBrush(br);
  Vec2 uvC;
  CHECK(uvAtPixel(eng, *asset, 128, 128, W, H, uvC));
  eng.strokeBegin();
  eng.strokeMove(128, 128);
  eng.strokeEnd();
  CHECK(eng.dabCount() >= 1);
  uint8_t px[4];
  CHECK(eng.readPaintTexel((int)(uvC.x * N), (int)(uvC.y * N), px));
  CHECK(px[0] == 255 && px[1] == 0 && px[2] == 0 && px[3] == 255);

  // Longe do toque (lado oposto da esfera): sem tinta.
  Vec2 uvFar;
  eng.setView(1);  // costas
  CHECK(uvAtPixel(eng, *asset, 128, 128, W, H, uvFar));
  CHECK(eng.readPaintTexel((int)(uvFar.x * N), (int)(uvFar.y * N), px));
  CHECK(px[3] == 0);
  eng.setView(0);

  // ---- Visualização 3D: centro da tela deve estar avermelhado ----
  eng.onDrawFrame();
  uint8_t scr[4];
  glReadPixels(128, 128, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, scr);
  std::printf("  pixel central da tela: %d %d %d\n", scr[0], scr[1], scr[2]);
  CHECK(scr[0] > 100 && scr[0] > scr[1] * 2 && scr[0] > scr[2] * 2);
  glReadPixels(2, 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, scr);  // fundo
  CHECK(scr[0] < 60 && scr[1] < 60 && scr[2] < 60);

  // ---- Simetria em X: pintar à esquerda deve pintar também o ponto espelhado ----
  SymmetrySettings sym;
  sym.x = true;
  eng.setSymmetry(sym);
  br.r = 0.f; br.g = 0.f; br.b = 1.f; br.sizePx = 30.f;
  eng.setBrush(br);
  Vec2 uvL, uvR;
  CHECK(uvAtPixel(eng, *asset, 90, 128, W, H, uvL));
  CHECK(uvAtPixel(eng, *asset, 256 - 90, 128, W, H, uvR));  // vista frontal: espelho em X = espelho na tela
  eng.strokeBegin();
  eng.strokeMove(90, 128);
  eng.strokeEnd();
  CHECK(eng.readPaintTexel((int)(uvL.x * N), (int)(uvL.y * N), px) && px[2] == 255 && px[3] == 255);
  CHECK(eng.readPaintTexel((int)(uvR.x * N), (int)(uvR.y * N), px));
  std::printf("  espelho X: texel espelhado = %d %d %d %d\n", px[0], px[1], px[2], px[3]);
  CHECK(px[2] == 255 && px[3] == 255);  // pintado sem tocar nele
  SymmetrySettings none;
  eng.setSymmetry(none);

  // Mesmo toque sem simetria NÃO pinta o outro lado.
  Vec2 uvR2;
  CHECK(uvAtPixel(eng, *asset, 256 - 60, 80, W, H, uvR2));
  eng.readPaintTexel((int)(uvR2.x * N), (int)(uvR2.y * N), px);
  CHECK(px[3] == 0);

  // ---- Traço contínuo: interpola carimbos entre os pontos ----
  uint64_t before = eng.dabCount();
  br.r = 0.f; br.g = 1.f; br.b = 0.f; br.sizePx = 20.f;
  eng.setBrush(br);
  eng.strokeBegin();
  eng.strokeMove(60, 200);
  eng.strokeMove(200, 200);
  eng.strokeEnd();
  std::printf("  traço de 140px com pincel de 20px: %llu carimbos\n", (unsigned long long)(eng.dabCount() - before));
  CHECK(eng.dabCount() - before >= 40);  // espaçamento = 3px -> ~46 carimbos
  Vec2 uvMid;
  CHECK(uvAtPixel(eng, *asset, 130, 200, W, H, uvMid));
  CHECK(eng.readPaintTexel((int)(uvMid.x * N), (int)(uvMid.y * N), px) && px[1] == 255 && px[3] == 255);

  // ---- Opacidade parcial e dureza macia ----
  br.r = 1.f; br.g = 1.f; br.b = 0.f; br.sizePx = 40.f; br.opacity = 0.5f; br.hardness = 0.f;
  eng.setBrush(br);
  Vec2 uvS;
  CHECK(uvAtPixel(eng, *asset, 128, 40, W, H, uvS));
  eng.strokeBegin();
  eng.strokeMove(128, 40);
  eng.strokeEnd();
  eng.readPaintTexel((int)(uvS.x * N), (int)(uvS.y * N), px);
  std::printf("  opacidade 50%% macia no centro: %d %d %d %d\n", px[0], px[1], px[2], px[3]);
  CHECK(px[3] > 100 && px[3] < 140);  // ~128 no centro (premultiplicado)
  CHECK(px[0] == px[3] && px[1] == px[3] && px[2] == 0);  // amarelo premultiplicado

  // ---- Borracha ----
  br.erase = true; br.opacity = 1.f; br.hardness = 1.f; br.sizePx = 50.f;
  eng.setBrush(br);
  eng.strokeBegin();
  eng.strokeMove(128, 128);
  eng.strokeEnd();
  eng.readPaintTexel((int)(uvC.x * N), (int)(uvC.y * N), px);
  CHECK(px[3] == 0 && px[0] == 0);
  br.erase = false;

  // ---- Exportação PNG ----
  eng.onDrawFrame();
  CHECK(eng.exportPng("/tmp/tuv_host_export.png") == 0);
  Png png;
  CHECK(readPng("/tmp/tuv_host_export.png", png) && png.w == N && png.h == N);
  if (png.w == N) {
    // Faixa verde em (uvMid): PNG tem linha 0 = topo => y_png = N-1-y_gl
    int tx = (int)(uvMid.x * N), ty = (int)(uvMid.y * N);
    const uint8_t* p = &png.px[((size_t)(N - 1 - ty) * N + tx) * 4];
    std::printf("  PNG no ponto do traço verde: %d %d %d %d\n", p[0], p[1], p[2], p[3]);
    CHECK(p[0] == 0 && p[1] == 255 && p[2] == 0 && p[3] == 255);
    // Amarelo meio transparente: des-premultiplicado volta a (255,255,0) com alfa ~128.
    int sx = (int)(uvS.x * N), sy = (int)(uvS.y * N);
    const uint8_t* q = &png.px[((size_t)(N - 1 - sy) * N + sx) * 4];
    std::printf("  PNG no ponto amarelo 50%%: %d %d %d %d\n", q[0], q[1], q[2], q[3]);
    CHECK(q[0] >= 253 && q[1] >= 253 && q[2] == 0 && q[3] > 100 && q[3] < 140);
    size_t painted = 0;
    for (size_t i = 3; i < png.px.size(); i += 4) painted += png.px[i] != 0;
    CHECK(painted > 200);
  }

  // ---- Pinta a ilha inteira do lado de trás (pincel gigante) para ter tinta nas bordas ----
  eng.setView(1);
  br.r = 1.f; br.g = 0.f; br.b = 1.f; br.sizePx = 400.f; br.opacity = 1.f; br.hardness = 1.f; br.erase = false;
  eng.setBrush(br);
  eng.strokeBegin();
  eng.strokeMove(128, 128);
  eng.strokeEnd();
  eng.setView(0);

  // ---- Sangramento: texels fora das ilhas recebem a cor do texel de origem ----
  eng.onDrawFrame();  // roda a passada de sangramento
  CHECK(glGetError() == GL_NO_ERROR);
  const UvBleedMap& bm = asset->bleed;
  int checked = 0, wrong = 0;
  for (int j = 0; j < N && checked < 400; ++j) {
    for (int i = 0; i < N && checked < 400; ++i) {
      size_t idx = (size_t)j * N + i;
      if (bm.mask[idx] || bm.map[idx * 2] == kNoBleedSource) continue;
      uint8_t src[4], dst[4];
      eng.readPaintTexel(bm.map[idx * 2], bm.map[idx * 2 + 1], src);
      if (src[3] == 0) continue;  // origem sem tinta: nada a copiar
      eng.readDisplayTexel(i, j, dst);
      ++checked;
      if (std::memcmp(src, dst, 4) != 0) ++wrong;
    }
  }
  std::printf("  sangramento: %d texels de borda com tinta verificados\n", checked);
  CHECK(checked > 0);
  CHECK(wrong == 0);

  // ---- Autosave e restauração após perda de contexto ----
  CHECK(eng.autosave());
  eng.onSurfaceCreated();  // simula contexto novo (recursos recriados, textura relida do arquivo)
  CHECK(glGetError() == GL_NO_ERROR);
  eng.onSurfaceChanged(256, 256);
  eng.onDrawFrame();
  CHECK(eng.readPaintTexel((int)(uvMid.x * N), (int)(uvMid.y * N), px) && px[1] == 255 && px[3] == 255);

  // ---- Pixel perfeito + limpar ----
  eng.setPixelPerfect(true);
  eng.onDrawFrame();
  eng.clearTexture();
  eng.onDrawFrame();
  eng.readPaintTexel((int)(uvMid.x * N), (int)(uvMid.y * N), px);
  CHECK(px[3] == 0);
  CHECK(glGetError() == GL_NO_ERROR);

  // ---- Novo modelo no meio da sessão ----
  eng.setPendingAsset(asset);
  eng.onDrawFrame();
  CHECK(eng.hasModel());

  eng.releaseGl();
  eglMakeCurrent(dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
  eglTerminate(dpy);
  std::printf("\n%d verificações, %d falhas\n", g_checks, g_failed);
  return g_failed == 0 ? 0 : 1;
}
