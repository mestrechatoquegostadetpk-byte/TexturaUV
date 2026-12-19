// Testes do núcleo (sem GL, sem Android). Compilam e rodam no computador:
//   cd app/src/main/cpp/tests && ./run_tests.sh
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <string>
#include <vector>

#include <zlib.h>

#include "../core/bvh.h"
#include "../core/camera.h"
#include "../core/mesh_asset.h"
#include "../core/obj_loader.h"
#include "../core/png_writer.h"
#include "../core/symmetry.h"
#include "../core/uv_bleed.h"

using namespace tuv;

static int g_checks = 0, g_failed = 0;

#define CHECK(cond)                                                          \
  do {                                                                       \
    ++g_checks;                                                              \
    if (!(cond)) {                                                           \
      ++g_failed;                                                            \
      std::fprintf(stderr, "  FALHOU %s:%d: %s\n", __FILE__, __LINE__, #cond); \
    }                                                                        \
  } while (0)

static ObjError parse(const std::string& s, Mesh& m) {
  return loadObj(reinterpret_cast<const uint8_t*>(s.data()), s.size(), m);
}

// Esfera UV em texto OBJ (triângulos, com normais e UV).
static std::string sphereObj(int seg, int rings) {
  std::string s;
  char buf[160];
  for (int r = 0; r <= rings; ++r) {
    for (int k = 0; k <= seg; ++k) {
      float th = kPi * r / rings, ph = 2.f * kPi * k / seg;
      std::snprintf(buf, sizeof buf, "v %f %f %f\n", std::sin(th) * std::cos(ph), std::cos(th), std::sin(th) * std::sin(ph));
      s += buf;
    }
  }
  for (int r = 0; r <= rings; ++r) {
    for (int k = 0; k <= seg; ++k) {
      std::snprintf(buf, sizeof buf, "vt %f %f\n", static_cast<float>(k) / seg, 1.f - static_cast<float>(r) / rings);
      s += buf;
    }
  }
  auto idx = [&](int r, int k) { return r * (seg + 1) + k + 1; };
  for (int r = 0; r < rings; ++r) {
    for (int k = 0; k < seg; ++k) {
      int a = idx(r, k), b = idx(r, k + 1), c = idx(r + 1, k + 1), d = idx(r + 1, k);
      if (r != 0) {
        std::snprintf(buf, sizeof buf, "f %d/%d %d/%d %d/%d\n", a, a, c, c, d, d);
        s += buf;
      }
      if (r != rings - 1) {
        std::snprintf(buf, sizeof buf, "f %d/%d %d/%d %d/%d\n", a, a, b, b, c, c);
        s += buf;
      }
    }
  }
  return s;
}

static const char* kCubeObj =
    "# cubo com quads, UV e normais\r\n"
    "v -1 -1 -1\nv 1 -1 -1\nv 1 1 -1\nv -1 1 -1\nv -1 -1 1\nv 1 -1 1\nv 1 1 1\nv -1 1 1\n"
    "vt 0 0\nvt 1 0\nvt 1 1\nvt 0 1\n"
    "vn 0 0 -1\nvn 0 0 1\nvn 0 -1 0\nvn 0 1 0\nvn -1 0 0\nvn 1 0 0\n"
    "usemtl A\n"
    "f 1/1/1 4/4/1 3/3/1 2/2/1\n"
    "f 5/1/2 6/2/2 7/3/2 8/4/2\n"
    "f 1/1/3 2/2/3 6/3/3 5/4/3\n"
    "f 4/1/4 8/2/4 7/3/4 3/4/4\n"
    "f 1/1/5 5/2/5 8/3/5 4/4/5\n"
    "usemtl B\n"
    "f 2/1/6 3/2/6 7/3/6 6/4/6\n";

static void testObjLoader() {
  std::puts("OBJ loader");
  Mesh m;
  CHECK(parse(kCubeObj, m) == ObjError::Ok);
  CHECK(m.triCount() == 12);
  CHECK(m.hasOriginalUV && !m.uvGenerated);
  Aabb b = m.bounds();
  CHECK(std::fabs(b.lo.x + 1.f) < 1e-5f && std::fabs(b.hi.x - 1.f) < 1e-5f);
  CHECK(m.triMaterial[0] == 0 && m.triMaterial[11] == 1);

  // Sem UV nem normais, índices negativos, pentágono (leque), tab e espaços extras.
  Mesh m2;
  std::string s = "v 10 0 0\nv 12 0 0\nv 13 1 0\nv 11 2 0\nv 9 1 0\nf -5 -4 -3 -2 -1\n";
  CHECK(parse(s, m2) == ObjError::Ok);
  CHECK(m2.triCount() == 3);
  CHECK(m2.uvGenerated && !m2.hasOriginalUV);
  CHECK(m2.cornerNormal.size() == 9 && std::fabs(length(m2.cornerNormal[0]) - 1.f) < 1e-4f);
  // Normalizada: maior meia-dimensão = 1 e centrada.
  Aabb b2 = m2.bounds();
  CHECK(std::fabs(std::max(b2.hi.x - b2.lo.x, b2.hi.y - b2.lo.y) - 2.f) < 1e-4f);
  CHECK(std::fabs(b2.center().x) < 1e-4f);

  // Notação científica e números colados.
  Mesh m3;
  CHECK(parse("v 1e0 -2.5E-1 +0.5\nv 0 0 0\nv 0 1 0\nf 1 2 3\n", m3) == ObjError::Ok);

  Mesh m4;
  CHECK(parse("", m4) == ObjError::EmptyOrInvalid);
  CHECK(parse("lixo qualquer\n", m4) == ObjError::EmptyOrInvalid);
  CHECK(parse("v 0 0 0\nv 1 0 0\nv 0 1 0\n", m4) == ObjError::NoTriangles);
  CHECK(parse("v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 9\n", m4) == ObjError::NoTriangles);  // índice inválido
  CHECK(parse("v 0 0 0\nv 1 0 0\nv 2 0 0\nf 1 2 3\n", m4) == ObjError::NoTriangles);  // degenerado
}

static void testNormals() {
  std::puts("Normais");
  Mesh sph;
  CHECK(parse(sphereObj(24, 12), sph) == ObjError::Ok);
  sph.computeCornerNormals(50.f);
  float worst = 1.f;
  for (size_t c = 0; c < sph.cornerNormal.size(); ++c) {
    Vec3 p = normalize(sph.positions[sph.triVerts[c]]);
    worst = std::min(worst, dot(p, sph.cornerNormal[c]));
  }
  CHECK(worst > 0.9f);  // suaves: apontam quase radialmente

  Mesh cube;
  parse(kCubeObj, cube);
  cube.computeCornerNormals(50.f);  // faces a 90° não se suavizam entre si
  CHECK(std::fabs(std::fabs(cube.cornerNormal[0].z) - 1.f) < 1e-4f);
}

static void testBvh() {
  std::puts("BVH");
  Mesh m;
  CHECK(parse(sphereObj(40, 20), m) == ObjError::Ok);
  Bvh bvh;
  bvh.build(m);
  CHECK(!bvh.empty());

  std::mt19937 rng(1234);
  std::uniform_real_distribution<float> U(-1.f, 1.f);
  int mismatches = 0, hits = 0;
  for (int i = 0; i < 400; ++i) {
    Vec3 o{U(rng) * 3.f, U(rng) * 3.f, U(rng) * 3.f};
    Vec3 target{U(rng) * 0.6f, U(rng) * 0.6f, U(rng) * 0.6f};
    Vec3 d = normalize(target - o);
    // Força bruta (mesma interseção usada pela BVH, comparando só a distância).
    float bestT = 1e30f;
    for (size_t t = 0; t < m.triCount(); ++t) {
      Vec3 a = m.triPos(t, 0), b = m.triPos(t, 1), c = m.triPos(t, 2);
      Vec3 e1 = b - a, e2 = c - a, p = cross(d, e2);
      float det = dot(e1, p);
      if (std::fabs(det) < 1e-14f) continue;
      float inv = 1.f / det;
      Vec3 tv = o - a;
      float u = dot(tv, p) * inv;
      if (u < 0 || u > 1) continue;
      Vec3 q = cross(tv, e1);
      float v = dot(d, q) * inv;
      if (v < 0 || u + v > 1) continue;
      float tt = dot(e2, q) * inv;
      if (tt > 1e-6f && tt < bestT) bestT = tt;
    }
    RayHit h;
    bool hit = bvh.raycast(m, o, d, 1e30f, h);
    if (hit != (bestT < 1e29f)) ++mismatches;
    else if (hit) {
      ++hits;
      if (std::fabs(h.t - bestT) > 1e-4f) ++mismatches;
      CHECK(std::fabs(length(h.position - (o + d * h.t))) < 1e-4f);
      CHECK(std::fabs(h.w0 + h.w1 + h.w2 - 1.f) < 1e-4f);
    }
  }
  CHECK(mismatches == 0);
  CHECK(hits > 100);

  // Consulta de esfera vs força bruta (conjunto igual).
  int badQueries = 0;
  for (int i = 0; i < 100; ++i) {
    Vec3 c{U(rng), U(rng), U(rng)};
    float r = 0.05f + std::fabs(U(rng)) * 0.5f;
    std::vector<uint32_t> got;
    bvh.querySphere(m, c, r, got);
    std::vector<char> inGot(m.triCount(), 0);
    for (uint32_t t : got) inGot[t] = 1;
    for (size_t t = 0; t < m.triCount(); ++t) {
      Aabb b;
      b.expand(m.triPos(t, 0));
      b.expand(m.triPos(t, 1));
      b.expand(m.triPos(t, 2));
      bool expected = sqDistPointAabb(c, b) <= r * r;
      if (expected != (inGot[t] != 0)) ++badQueries;
    }
  }
  CHECK(badQueries == 0);
}

static void testCamera() {
  std::puts("Câmera");
  OrbitCamera cam;
  cam.frame(1.7f, 9.f / 16.f);  // retrato
  float w = 540, h = 960;
  int bad = 0;
  for (int i = 0; i < 50; ++i) {
    float px = 20.f + (i * 37) % 500, py = 30.f + (i * 91) % 900;
    Vec3 o, d;
    cam.pixelRay(px, py, w, h, o, d);
    Vec3 p = o + d * 2.5f;
    float qx, qy;
    if (!cam.project(p, w, h, qx, qy) || std::fabs(qx - px) > 0.05f || std::fabs(qy - py) > 0.05f) ++bad;
  }
  CHECK(bad == 0);
  // Esfera de raio 1.7 enquadrada: o ponto mais à direita fica dentro da tela.
  float qx, qy;
  Vec3 rp = cam.target + cam.right() * 1.7f;
  CHECK(cam.project(rp, w, h, qx, qy) && qx <= w && qx >= 0);

  // Matriz de projeção coerente com o projetor manual (NDC).
  Mat4 vp = cam.viewProj(w / h);
  Vec3 p{0.3f, -0.2f, 0.1f};
  float cx = vp.m[0] * p.x + vp.m[4] * p.y + vp.m[8] * p.z + vp.m[12];
  float cy = vp.m[1] * p.x + vp.m[5] * p.y + vp.m[9] * p.z + vp.m[13];
  float cw = vp.m[3] * p.x + vp.m[7] * p.y + vp.m[11] * p.z + vp.m[15];
  float px = (cx / cw * 0.5f + 0.5f) * w, py = (1.f - (cy / cw * 0.5f + 0.5f)) * h;
  CHECK(cam.project(p, w, h, qx, qy) && std::fabs(qx - px) < 0.05f && std::fabs(qy - py) < 0.05f);

  cam.setPreset(ViewPreset::Right);
  CHECK(cam.eye().x > 1.f && std::fabs(cam.eye().z) < 1e-3f);
  cam.setPreset(ViewPreset::Top);
  CHECK(cam.eye().y > 1.f);
  float d0 = cam.distance;
  cam.zoomBy(0.5f);
  CHECK(cam.distance < d0);
  for (int i = 0; i < 100; ++i) cam.zoomBy(0.5f);
  CHECK(cam.distance >= OrbitCamera::kMinDistance);
}

static void testSymmetry() {
  std::puts("Simetria");
  SymmetrySettings s;
  uint8_t masks[7];
  CHECK(mirrorMasks(s, masks) == 0);
  s.x = true;
  CHECK(mirrorMasks(s, masks) == 1 && masks[0] == 1);
  s.y = true;
  CHECK(mirrorMasks(s, masks) == 3);
  s.z = true;
  CHECK(mirrorMasks(s, masks) == 7);
  Vec3 p = mirrorPoint({0.5f, 0.2f, -0.3f}, {0.1f, 0.f, 0.f}, 1);
  CHECK(std::fabs(p.x + 0.3f) < 1e-6f && std::fabs(p.y - 0.2f) < 1e-6f);
  Vec3 n = mirrorDir({1.f, 0.f, 0.f}, 1);
  CHECK(n.x == -1.f);
  // Espelhar duas vezes devolve o original.
  Vec3 q = mirrorPoint(mirrorPoint({0.4f, 0.1f, 0.9f}, {0.f, 0.f, 0.f}, 5), {0.f, 0.f, 0.f}, 5);
  CHECK(std::fabs(q.x - 0.4f) < 1e-6f && std::fabs(q.z - 0.9f) < 1e-6f);
}

// Conta quantas vezes cada texel é coberto (interior estrito) para detectar sobreposição.
static void coverageCounts(const Mesh& m, int size, std::vector<uint16_t>& counts, std::vector<uint8_t>& empty) {
  counts.assign(static_cast<size_t>(size) * size, 0);
  empty.assign(m.triCount(), 0);
  for (size_t t = 0; t < m.triCount(); ++t) {
    float x[3], y[3];
    for (int k = 0; k < 3; ++k) {
      x[k] = m.cornerUV[3 * t + k].x * size;
      y[k] = m.cornerUV[3 * t + k].y * size;
    }
    float area = (x[1] - x[0]) * (y[2] - y[0]) - (y[1] - y[0]) * (x[2] - x[0]);
    if (std::fabs(area) < 1e-9f) {
      empty[t] = 1;
      continue;
    }
    float sg = area > 0 ? 1.f : -1.f;
    int x0 = std::max(0, (int)std::floor(std::min({x[0], x[1], x[2]})));
    int x1 = std::min(size - 1, (int)std::ceil(std::max({x[0], x[1], x[2]})));
    int y0 = std::max(0, (int)std::floor(std::min({y[0], y[1], y[2]})));
    int y1 = std::min(size - 1, (int)std::ceil(std::max({y[0], y[1], y[2]})));
    for (int j = y0; j <= y1; ++j) {
      for (int i = x0; i <= x1; ++i) {
        float px = i + 0.5f, py = j + 0.5f;
        auto e = [&](int a, int b) { return sg * ((x[b] - x[a]) * (py - y[a]) - (y[b] - y[a]) * (px - x[a])); };
        // interior estrito (margem de 1e-3) para não contar arestas compartilhadas
        if (e(1, 2) > 1e-3f && e(2, 0) > 1e-3f && e(0, 1) > 1e-3f) counts[(size_t)j * size + i]++;
      }
    }
  }
}

static void testUvAndBleed() {
  std::puts("UV (cobertura, sobreposição, ilhas vazias) e sangramento");
  const int size = 256;
  // Cubo e esfera sem UV -> projeção cúbica provisória.
  std::string noUvSphere;
  {
    std::string s = sphereObj(32, 16);
    // remove linhas vt e referências a vt
    std::string out;
    size_t pos = 0;
    while (pos < s.size()) {
      size_t e = s.find('\n', pos);
      std::string line = s.substr(pos, e - pos);
      pos = e + 1;
      if (line.rfind("vt", 0) == 0) continue;
      if (line[0] == 'f') {
        std::string nl = "f";
        size_t p = 1;
        while (p < line.size()) {
          while (p < line.size() && line[p] == ' ') ++p;
          size_t q = line.find(' ', p);
          std::string tok = line.substr(p, q == std::string::npos ? std::string::npos : q - p);
          nl += " " + tok.substr(0, tok.find('/'));
          if (q == std::string::npos) break;
          p = q;
        }
        line = nl;
      }
      out += line + "\n";
    }
    noUvSphere = out;
  }
  std::shared_ptr<MeshAsset> asset;
  CHECK(buildAssetFromObj(reinterpret_cast<const uint8_t*>(noUvSphere.data()), noUvSphere.size(), size, asset) == ObjError::Ok);
  CHECK(asset && asset->mesh.uvGenerated);

  const Mesh& m = asset->mesh;
  for (const Vec2& uv : m.cornerUV) CHECK(uv.x >= 0.f && uv.x <= 1.f && uv.y >= 0.f && uv.y <= 1.f);

  std::vector<uint16_t> counts;
  std::vector<uint8_t> empty;
  coverageCounts(m, size, counts, empty);
  size_t emptyTris = 0, overlapped = 0, covered = 0;
  for (uint8_t e : empty) emptyTris += e;
  for (uint16_t c : counts) {
    if (c >= 1) ++covered;
    if (c >= 2) ++overlapped;
  }
  CHECK(emptyTris == 0);                // nenhuma ilha/triângulo vazio
  CHECK(overlapped == 0);               // esfera é convexa: projeção por face dominante não se sobrepõe
  CHECK(covered > static_cast<size_t>(size) * size / 20);

  // Mapa de sangramento.
  const UvBleedMap& bm = asset->bleed;
  CHECK(bm.size == size && bm.radius == defaultBleedRadius(size));
  CHECK(bm.coveredTexels > 0);
  size_t bad = 0, sources = 0;
  for (int j = 0; j < size; ++j) {
    for (int i = 0; i < size; ++i) {
      size_t idx = (size_t)j * size + i;
      uint16_t sx = bm.map[idx * 2], sy = bm.map[idx * 2 + 1];
      if (bm.mask[idx]) {
        if (sx != i || sy != j) ++bad;  // coberto aponta para si
      } else if (sx != kNoBleedSource) {
        ++sources;
        // origem tem de estar coberta e dentro do alcance (Chebyshev <= radius)
        if (sx >= size || sy >= size || !bm.mask[(size_t)sy * size + sx]) ++bad;
        else if (std::max(std::abs(sx - i), std::abs(sy - j)) > bm.radius) ++bad;
      }
    }
  }
  CHECK(bad == 0);
  CHECK(sources > 0);

  // Todo texel a distância 1 de um coberto tem de receber origem.
  size_t missing = 0;
  for (int j = 1; j < size - 1; ++j) {
    for (int i = 1; i < size - 1; ++i) {
      size_t idx = (size_t)j * size + i;
      if (bm.mask[idx]) continue;
      bool adj = false;
      for (int dj = -1; dj <= 1; ++dj)
        for (int di = -1; di <= 1; ++di)
          if (bm.mask[(size_t)(j + dj) * size + (i + di)]) adj = true;
      if (adj && bm.map[idx * 2] == kNoBleedSource) ++missing;
    }
  }
  CHECK(missing == 0);

  // UV original do cubo: ilhas sem triângulos vazios.
  Mesh cube;
  parse(kCubeObj, cube);
  coverageCounts(cube, 128, counts, empty);
  size_t ce = 0;
  for (uint8_t e : empty) ce += e;
  CHECK(ce == 0);
}

static void testPng() {
  std::puts("PNG");
  const int w = 37, h = 19;
  const char* path = "/tmp/tuv_test.png";
  PngWriter pw;
  CHECK(pw.open(path, w, h));
  std::vector<uint8_t> row(w * 4);
  for (int y = 0; y < h; ++y) {
    for (int x = 0; x < w; ++x) {
      row[x * 4 + 0] = (uint8_t)(x * 6);
      row[x * 4 + 1] = (uint8_t)(y * 13);
      row[x * 4 + 2] = (uint8_t)(x + y);
      row[x * 4 + 3] = (uint8_t)(255 - x);
    }
    CHECK(pw.writeRow(row.data()));
  }
  CHECK(pw.close());

  // Lê de volta: assinatura, CRCs, IDAT -> inflate -> compara pixels.
  FILE* f = std::fopen(path, "rb");
  CHECK(f != nullptr);
  if (!f) return;
  std::vector<uint8_t> file;
  uint8_t buf[4096];
  size_t n;
  while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) file.insert(file.end(), buf, buf + n);
  std::fclose(f);
  const uint8_t sig[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
  CHECK(file.size() > 8 && std::memcmp(file.data(), sig, 8) == 0);
  size_t pos = 8;
  std::vector<uint8_t> idat;
  bool sawIhdr = false, sawIend = false, crcOk = true;
  while (pos + 12 <= file.size()) {
    uint32_t len = (file[pos] << 24) | (file[pos + 1] << 16) | (file[pos + 2] << 8) | file[pos + 3];
    std::string type(reinterpret_cast<char*>(&file[pos + 4]), 4);
    const uint8_t* data = &file[pos + 8];
    uint32_t crcFile = (file[pos + 8 + len] << 24) | (file[pos + 9 + len] << 16) | (file[pos + 10 + len] << 8) | file[pos + 11 + len];
    uLong c = crc32(0L, reinterpret_cast<const Bytef*>(type.data()), 4);
    if (len) c = crc32(c, data, len);
    if (static_cast<uint32_t>(c) != crcFile) crcOk = false;
    if (type == "IHDR") {
      sawIhdr = true;
      CHECK(((data[0] << 24) | (data[1] << 16) | (data[2] << 8) | data[3]) == w);
      CHECK(((data[4] << 24) | (data[5] << 16) | (data[6] << 8) | data[7]) == h);
      CHECK(data[8] == 8 && data[9] == 6);
    } else if (type == "IDAT") {
      idat.insert(idat.end(), data, data + len);
    } else if (type == "IEND") {
      sawIend = true;
    }
    pos += 12 + len;
  }
  CHECK(sawIhdr && sawIend && crcOk);
  std::vector<uint8_t> raw((size_t)(w * 4 + 1) * h);
  uLongf rawLen = raw.size();
  CHECK(uncompress(raw.data(), &rawLen, idat.data(), idat.size()) == Z_OK);
  CHECK(rawLen == raw.size());
  bool same = true;
  for (int y = 0; y < h && same; ++y) {
    if (raw[(size_t)y * (w * 4 + 1)] != 0) same = false;
    for (int x = 0; x < w; ++x) {
      const uint8_t* px = &raw[(size_t)y * (w * 4 + 1) + 1 + x * 4];
      if (px[0] != (uint8_t)(x * 6) || px[1] != (uint8_t)(y * 13) || px[2] != (uint8_t)(x + y) || px[3] != (uint8_t)(255 - x)) same = false;
    }
  }
  CHECK(same);

  // Faltando linhas -> close() falha.
  PngWriter pw2;
  CHECK(pw2.open("/tmp/tuv_test2.png", 4, 4));
  CHECK(pw2.writeRow(row.data()));
  CHECK(!pw2.close());
}

int main() {
  testObjLoader();
  testNormals();
  testBvh();
  testCamera();
  testSymmetry();
  testUvAndBleed();
  testPng();
  std::printf("\n%d verificações, %d falhas\n", g_checks, g_failed);
  return g_failed == 0 ? 0 : 1;
}
