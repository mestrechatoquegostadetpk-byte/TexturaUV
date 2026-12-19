#include "gl_util.h"

#include <vector>

#include "../core/log.h"

namespace tuv {
namespace {

GLuint compileShader(GLenum type, const char* src, const char* debugName) {
  GLuint sh = glCreateShader(type);
  glShaderSource(sh, 1, &src, nullptr);
  glCompileShader(sh);
  GLint ok = 0;
  glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
  if (!ok) {
    GLint len = 0;
    glGetShaderiv(sh, GL_INFO_LOG_LENGTH, &len);
    std::vector<char> log(static_cast<size_t>(len > 1 ? len : 1));
    glGetShaderInfoLog(sh, static_cast<GLsizei>(log.size()), nullptr, log.data());
    TUV_LOGE("Shader '%s' (%s) falhou: %s", debugName, type == GL_VERTEX_SHADER ? "vertex" : "fragment",
             log.data());
    glDeleteShader(sh);
    return 0;
  }
  return sh;
}

}  // namespace

GLuint buildProgram(const char* vertexSrc, const char* fragmentSrc, const char* debugName) {
  GLuint vs = compileShader(GL_VERTEX_SHADER, vertexSrc, debugName);
  GLuint fs = compileShader(GL_FRAGMENT_SHADER, fragmentSrc, debugName);
  if (!vs || !fs) {
    if (vs) glDeleteShader(vs);
    if (fs) glDeleteShader(fs);
    return 0;
  }
  GLuint prog = glCreateProgram();
  glAttachShader(prog, vs);
  glAttachShader(prog, fs);
  glLinkProgram(prog);
  glDeleteShader(vs);
  glDeleteShader(fs);
  GLint ok = 0;
  glGetProgramiv(prog, GL_LINK_STATUS, &ok);
  if (!ok) {
    GLint len = 0;
    glGetProgramiv(prog, GL_INFO_LOG_LENGTH, &len);
    std::vector<char> log(static_cast<size_t>(len > 1 ? len : 1));
    glGetProgramInfoLog(prog, static_cast<GLsizei>(log.size()), nullptr, log.data());
    TUV_LOGE("Link do programa '%s' falhou: %s", debugName, log.data());
    glDeleteProgram(prog);
    return 0;
  }
  return prog;
}

bool checkGl(const char* where) {
  bool had = false;
  GLenum e;
  while ((e = glGetError()) != GL_NO_ERROR) {
    TUV_LOGE("Erro GL 0x%04x em %s", static_cast<unsigned>(e), where);
    had = true;
  }
  return had;
}

}  // namespace tuv
