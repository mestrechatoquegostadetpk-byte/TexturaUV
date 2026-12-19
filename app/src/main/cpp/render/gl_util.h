// Utilitários OpenGL ES 3.0: compilação de shaders e verificação de erros.
#pragma once

#include <GLES3/gl3.h>

#include <string>

namespace tuv {

// Compila e liga um programa (vertex + fragment). Retorna 0 em caso de falha (erro vai ao log).
GLuint buildProgram(const char* vertexSrc, const char* fragmentSrc, const char* debugName);

// Lê glGetError e registra no log. Retorna true se havia erro.
bool checkGl(const char* where);

}  // namespace tuv
