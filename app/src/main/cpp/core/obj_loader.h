// Leitor de Wavefront OBJ (sem dependências). Suporta v/vt/vn/f (inclusive índices negativos),
// polígonos (triangulados), grupos de material (usemtl) e arquivos com CRLF.
#pragma once

#include <cstddef>
#include <cstdint>

#include "mesh.h"

namespace tuv {

enum class ObjError : int {
  Ok = 0,
  EmptyOrInvalid = 1,  // arquivo sem vértices/faces legíveis
  NoTriangles = 2,     // nenhuma face utilizável
  TooManyTriangles = 3 // acima de kMaxTriangles
};

// Limite de triângulos para caber em memória de celulares intermediários.
constexpr size_t kMaxTriangles = 400000;

// Lê o OBJ de um buffer. Ao final (sucesso), a malha está normalizada para a caixa unitária,
// com normais por canto e UV (original ou provisória por projeção cúbica).
ObjError loadObj(const uint8_t* data, size_t size, Mesh& out);

}  // namespace tuv
