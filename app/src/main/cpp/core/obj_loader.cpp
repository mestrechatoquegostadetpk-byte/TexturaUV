#include "obj_loader.h"

#include <array>
#include <cmath>
#include <cstring>
#include <string>
#include <unordered_map>

namespace tuv {
namespace {

struct Cursor {
  const char* p;
  const char* end;
};

inline bool isBlank(char c) { return c == ' ' || c == '\t' || c == '\r'; }
inline bool isDigit(char c) { return c >= '0' && c <= '9'; }

inline void skipBlanks(Cursor& c) {
  while (c.p < c.end && isBlank(*c.p)) ++c.p;
}

// Converte texto em float sem depender de std::from_chars (indisponível em libc++ antigas).
bool parseFloat(Cursor& c, float& out) {
  skipBlanks(c);
  const char* p = c.p;
  bool neg = false;
  if (p < c.end && (*p == '-' || *p == '+')) {
    neg = (*p == '-');
    ++p;
  }
  double mant = 0.0;
  int fracDigits = 0;
  bool any = false;
  while (p < c.end && isDigit(*p)) {
    mant = mant * 10.0 + (*p - '0');
    any = true;
    ++p;
  }
  if (p < c.end && *p == '.') {
    ++p;
    while (p < c.end && isDigit(*p)) {
      mant = mant * 10.0 + (*p - '0');
      ++fracDigits;
      any = true;
      ++p;
    }
  }
  if (!any) return false;
  int exp10 = 0;
  if (p < c.end && (*p == 'e' || *p == 'E')) {
    const char* save = p;
    ++p;
    bool eneg = false;
    if (p < c.end && (*p == '-' || *p == '+')) {
      eneg = (*p == '-');
      ++p;
    }
    if (p < c.end && isDigit(*p)) {
      int e = 0;
      while (p < c.end && isDigit(*p)) {
        if (e < 1000) e = e * 10 + (*p - '0');
        ++p;
      }
      exp10 = eneg ? -e : e;
    } else {
      p = save;  // 'e' não fazia parte do número
    }
  }
  double v = mant * std::pow(10.0, static_cast<double>(exp10 - fracDigits));
  out = static_cast<float>(neg ? -v : v);
  if (!std::isfinite(out)) out = 0.f;
  c.p = p;
  return true;
}

bool parseInt(Cursor& c, long& out) {
  const char* p = c.p;
  bool neg = false;
  if (p < c.end && (*p == '-' || *p == '+')) {
    neg = (*p == '-');
    ++p;
  }
  if (p >= c.end || !isDigit(*p)) return false;
  long v = 0;
  while (p < c.end && isDigit(*p)) {
    if (v < 100000000L) v = v * 10 + (*p - '0');
    ++p;
  }
  out = neg ? -v : v;
  c.p = p;
  return true;
}

struct FaceCorner {
  long v = 0, vt = 0, vn = 0;  // 0 = ausente
};

// Índice OBJ (1-based, ou negativo relativo ao fim) -> índice 0-based; -1 se inválido.
long resolveIndex(long idx, size_t count) {
  if (idx > 0) return (static_cast<size_t>(idx) <= count) ? idx - 1 : -1;
  if (idx < 0) {
    long r = static_cast<long>(count) + idx;
    return r >= 0 ? r : -1;
  }
  return -1;
}

// Lê "v", "v/vt", "v//vn" ou "v/vt/vn".
bool parseFaceCorner(Cursor& c, FaceCorner& fc) {
  skipBlanks(c);
  fc = FaceCorner{};
  if (!parseInt(c, fc.v)) return false;
  if (c.p < c.end && *c.p == '/') {
    ++c.p;
    if (c.p < c.end && *c.p != '/') parseInt(c, fc.vt);
    if (c.p < c.end && *c.p == '/') {
      ++c.p;
      parseInt(c, fc.vn);
    }
  }
  // Ignora qualquer lixo até o próximo espaço.
  while (c.p < c.end && !isBlank(*c.p)) ++c.p;
  return true;
}

}  // namespace

ObjError loadObj(const uint8_t* data, size_t size, Mesh& out) {
  out = Mesh{};
  if (data == nullptr || size == 0) return ObjError::EmptyOrInvalid;

  std::vector<Vec3> texNormals;  // "vn"
  std::vector<Vec2> texCoords;   // "vt"
  std::unordered_map<std::string, uint32_t> materials;
  uint32_t currentMaterial = 0;
  bool anyMissingUV = false;
  bool anyMissingNormal = false;

  const char* p = reinterpret_cast<const char*>(data);
  const char* const fileEnd = p + size;
  std::vector<FaceCorner> poly;

  while (p < fileEnd) {
    const char* lineEnd = static_cast<const char*>(std::memchr(p, '\n', static_cast<size_t>(fileEnd - p)));
    if (lineEnd == nullptr) lineEnd = fileEnd;
    Cursor c{p, lineEnd};
    p = (lineEnd < fileEnd) ? lineEnd + 1 : fileEnd;

    skipBlanks(c);
    if (c.p >= c.end || *c.p == '#') continue;

    if (c.p[0] == 'v' && c.p + 1 < c.end && (c.p[1] == ' ' || c.p[1] == '\t')) {
      c.p += 1;
      Vec3 v;
      if (parseFloat(c, v.x) && parseFloat(c, v.y) && parseFloat(c, v.z)) out.positions.push_back(v);
    } else if (c.p[0] == 'v' && c.p + 2 < c.end && c.p[1] == 't' && isBlank(c.p[2])) {
      c.p += 2;
      Vec2 t;
      if (parseFloat(c, t.x) && parseFloat(c, t.y)) texCoords.push_back(t);
    } else if (c.p[0] == 'v' && c.p + 2 < c.end && c.p[1] == 'n' && isBlank(c.p[2])) {
      c.p += 2;
      Vec3 n;
      if (parseFloat(c, n.x) && parseFloat(c, n.y) && parseFloat(c, n.z)) texNormals.push_back(normalize(n));
    } else if (c.p[0] == 'f' && c.p + 1 < c.end && isBlank(c.p[1])) {
      c.p += 1;
      poly.clear();
      FaceCorner fc;
      while (true) {
        skipBlanks(c);
        if (c.p >= c.end) break;
        if (!parseFaceCorner(c, fc)) break;
        poly.push_back(fc);
      }
      if (poly.size() < 3) continue;

      // Resolve índices; descarta a face inteira se algum for inválido.
      struct Resolved {
        long v, vt, vn;
      };
      std::vector<Resolved> rs;
      rs.reserve(poly.size());
      bool ok = true;
      for (const FaceCorner& f : poly) {
        Resolved r;
        r.v = resolveIndex(f.v, out.positions.size());
        r.vt = (f.vt != 0) ? resolveIndex(f.vt, texCoords.size()) : -1;
        r.vn = (f.vn != 0) ? resolveIndex(f.vn, texNormals.size()) : -1;
        if (r.v < 0) {
          ok = false;
          break;
        }
        rs.push_back(r);
      }
      if (!ok) continue;

      // Triangulação: quad escolhe a diagonal mais curta; n>4 usa leque.
      std::vector<std::array<int, 3>> tris;
      const int n = static_cast<int>(rs.size());
      if (n == 3) {
        tris.push_back({0, 1, 2});
      } else if (n == 4) {
        Vec3 a = out.positions[rs[0].v], b = out.positions[rs[1].v];
        Vec3 cc = out.positions[rs[2].v], d = out.positions[rs[3].v];
        float d02 = length(cc - a), d13 = length(d - b);
        if (d02 <= d13) {
          tris.push_back({0, 1, 2});
          tris.push_back({0, 2, 3});
        } else {
          tris.push_back({0, 1, 3});
          tris.push_back({1, 2, 3});
        }
      } else {
        for (int i = 1; i + 1 < n; ++i) tris.push_back({0, i, i + 1});
      }

      for (const auto& tri : tris) {
        Vec3 p0 = out.positions[rs[tri[0]].v];
        Vec3 p1 = out.positions[rs[tri[1]].v];
        Vec3 p2 = out.positions[rs[tri[2]].v];
        if (!(length(cross(p1 - p0, p2 - p0)) > 0.f)) continue;  // degenerado
        if (out.triCount() >= kMaxTriangles) return ObjError::TooManyTriangles;
        for (int k = 0; k < 3; ++k) {
          const Resolved& r = rs[tri[k]];
          out.triVerts.push_back(static_cast<uint32_t>(r.v));
          if (r.vt >= 0) {
            out.cornerUV.push_back(texCoords[r.vt]);
          } else {
            out.cornerUV.push_back(Vec2{});
            anyMissingUV = true;
          }
          if (r.vn >= 0) {
            out.cornerNormal.push_back(texNormals[r.vn]);
          } else {
            out.cornerNormal.push_back(Vec3{});
            anyMissingNormal = true;
          }
        }
        out.triMaterial.push_back(currentMaterial);
      }
    } else if (std::strncmp(c.p, "usemtl", 6) == 0 && c.p + 6 < c.end && isBlank(c.p[6])) {
      c.p += 6;
      skipBlanks(c);
      const char* e = c.end;
      while (e > c.p && isBlank(e[-1])) --e;
      std::string name(c.p, static_cast<size_t>(e - c.p));
      auto it = materials.find(name);
      if (it == materials.end()) {
        it = materials.emplace(name, static_cast<uint32_t>(materials.size())).first;
      }
      currentMaterial = it->second;
    }
    // Demais linhas (o, g, s, mtllib, ...) são ignoradas na Fase 1.
  }

  if (out.positions.empty()) return ObjError::EmptyOrInvalid;
  if (out.triCount() == 0) return ObjError::NoTriangles;

  out.normalizeToUnitBox();
  if (anyMissingNormal) out.computeCornerNormals(50.f);

  if (anyMissingUV || texCoords.empty()) {
    out.generateCubeUV();
  } else {
    out.hasOriginalUV = true;
    out.uvGenerated = false;
  }
  return ObjError::Ok;
}

}  // namespace tuv
