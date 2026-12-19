// Gravador de PNG RGBA 8 bits em fluxo (linha a linha), usando zlib.
// Evita manter a imagem inteira em memória (importante em texturas 4096x4096).
#pragma once

#include <cstdint>
#include <cstdio>
#include <string>

#include <zlib.h>

namespace tuv {

class PngWriter {
 public:
  PngWriter() = default;
  ~PngWriter();
  PngWriter(const PngWriter&) = delete;
  PngWriter& operator=(const PngWriter&) = delete;

  // Abre o arquivo e escreve o cabeçalho. Linhas devem ser enviadas de cima para baixo.
  bool open(const std::string& path, int width, int height);
  // `rgba` = width*4 bytes, alfa RETO (não pré-multiplicado).
  bool writeRow(const uint8_t* rgba);
  // Finaliza o PNG. Retorna false se faltaram linhas ou houve erro de escrita.
  bool close();

 private:
  bool writeChunk(const char type[4], const uint8_t* data, uint32_t length);
  bool feed(const uint8_t* data, size_t length, int flushMode);

  FILE* file_ = nullptr;
  z_stream zs_{};
  bool zInit_ = false;
  bool failed_ = false;
  int width_ = 0, height_ = 0, rowsWritten_ = 0;
  std::string rowBuf_;
  std::string outBuf_;
};

}  // namespace tuv
