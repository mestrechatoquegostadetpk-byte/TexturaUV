#include "png_writer.h"

#include <cstring>

namespace tuv {
namespace {

void putBE32(uint8_t* p, uint32_t v) {
  p[0] = static_cast<uint8_t>(v >> 24);
  p[1] = static_cast<uint8_t>(v >> 16);
  p[2] = static_cast<uint8_t>(v >> 8);
  p[3] = static_cast<uint8_t>(v);
}

}  // namespace

PngWriter::~PngWriter() {
  if (zInit_) deflateEnd(&zs_);
  if (file_) std::fclose(file_);
}

bool PngWriter::writeChunk(const char type[4], const uint8_t* data, uint32_t length) {
  if (!file_) return false;
  uint8_t head[8];
  putBE32(head, length);
  std::memcpy(head + 4, type, 4);
  uLong crc = crc32(0L, reinterpret_cast<const Bytef*>(type), 4);
  if (length > 0) crc = crc32(crc, data, length);
  uint8_t tail[4];
  putBE32(tail, static_cast<uint32_t>(crc));
  bool ok = std::fwrite(head, 1, 8, file_) == 8;
  if (length > 0) ok = ok && std::fwrite(data, 1, length, file_) == length;
  ok = ok && std::fwrite(tail, 1, 4, file_) == 4;
  return ok;
}

bool PngWriter::open(const std::string& path, int width, int height) {
  if (width <= 0 || height <= 0) return false;
  file_ = std::fopen(path.c_str(), "wb");
  if (!file_) return false;
  width_ = width;
  height_ = height;
  rowsWritten_ = 0;
  rowBuf_.assign(static_cast<size_t>(width) * 4 + 1, '\0');
  outBuf_.assign(1 << 16, '\0');

  static const uint8_t sig[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
  if (std::fwrite(sig, 1, 8, file_) != 8) return false;

  uint8_t ihdr[13];
  putBE32(ihdr, static_cast<uint32_t>(width));
  putBE32(ihdr + 4, static_cast<uint32_t>(height));
  ihdr[8] = 8;   // profundidade de bits
  ihdr[9] = 6;   // RGBA
  ihdr[10] = 0;  // compressão
  ihdr[11] = 0;  // filtro
  ihdr[12] = 0;  // sem entrelaçamento
  if (!writeChunk("IHDR", ihdr, 13)) return false;

  std::memset(&zs_, 0, sizeof(zs_));
  if (deflateInit(&zs_, 3) != Z_OK) return false;
  zInit_ = true;
  return true;
}

bool PngWriter::feed(const uint8_t* data, size_t length, int flushMode) {
  zs_.next_in = const_cast<Bytef*>(data);
  zs_.avail_in = static_cast<uInt>(length);
  do {
    zs_.next_out = reinterpret_cast<Bytef*>(&outBuf_[0]);
    zs_.avail_out = static_cast<uInt>(outBuf_.size());
    int rc = deflate(&zs_, flushMode);
    if (rc == Z_STREAM_ERROR) return false;
    const size_t have = outBuf_.size() - zs_.avail_out;
    if (have > 0 && !writeChunk("IDAT", reinterpret_cast<const uint8_t*>(outBuf_.data()), static_cast<uint32_t>(have))) {
      return false;
    }
  } while (zs_.avail_out == 0);
  return true;
}

bool PngWriter::writeRow(const uint8_t* rgba) {
  if (failed_ || !file_ || !zInit_ || rowsWritten_ >= height_) return false;
  rowBuf_[0] = 0;  // filtro "None"
  std::memcpy(&rowBuf_[1], rgba, static_cast<size_t>(width_) * 4);
  if (!feed(reinterpret_cast<const uint8_t*>(rowBuf_.data()), rowBuf_.size(), Z_NO_FLUSH)) {
    failed_ = true;
    return false;
  }
  ++rowsWritten_;
  return true;
}

bool PngWriter::close() {
  if (!file_) return false;
  bool ok = !failed_ && rowsWritten_ == height_;
  if (ok && zInit_) ok = feed(nullptr, 0, Z_FINISH);
  if (ok) ok = writeChunk("IEND", nullptr, 0);
  if (zInit_) {
    deflateEnd(&zs_);
    zInit_ = false;
  }
  ok = (std::fclose(file_) == 0) && ok;
  file_ = nullptr;
  return ok;
}

}  // namespace tuv
