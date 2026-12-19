// BVH (árvore de volumes envolventes) sobre os triângulos da malha.
// Usado para: raycast do toque -> ponto na superfície, e consulta de esfera para descobrir
// quais triângulos um pincel pode atingir (evita desenhar a malha inteira a cada "carimbo").
#pragma once

#include <cstdint>
#include <vector>

#include "mesh.h"

namespace tuv {

struct RayHit {
  float t = 0.f;       // distância ao longo do raio (direção unitária)
  uint32_t tri = 0;    // triângulo atingido
  float w0 = 0.f, w1 = 0.f, w2 = 0.f;  // coordenadas baricêntricas (canto 0,1,2)
  Vec3 position;       // ponto atingido (espaço do objeto)
  Vec3 normal;         // normal interpolada ARMAZENADA (não virada para a câmera)
  Vec2 uv;             // UV interpolada
};

class Bvh {
 public:
  void build(const Mesh& mesh);
  bool empty() const { return nodes_.empty(); }

  // Raio com direção unitária. Triângulos são tratados como dupla face. Devolve o mais próximo.
  bool raycast(const Mesh& mesh, Vec3 origin, Vec3 dir, float tMax, RayHit& hit) const;

  // Adiciona em `out` todos os triângulos cuja caixa toca a esfera (centro, raio).
  void querySphere(const Mesh& mesh, Vec3 center, float radius, std::vector<uint32_t>& out) const;

 private:
  struct Node {
    Aabb box;
    uint32_t a = 0;      // nó interno: índice do filho esquerdo (direito = a + 1); folha: início em tris_
    uint32_t count = 0;  // 0 = nó interno; >0 = nº de triângulos da folha
  };

  static constexpr uint32_t kLeafSize = 4;

  void buildNode(uint32_t nodeIndex, size_t begin, size_t end, const std::vector<Aabb>& boxes,
                 const std::vector<Vec3>& centroids);

  std::vector<Node> nodes_;
  std::vector<uint32_t> tris_;  // permutação dos índices de triângulo
};

}  // namespace tuv
