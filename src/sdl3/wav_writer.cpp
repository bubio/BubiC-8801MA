#include "wav_writer.h"

#include <cstring>

#if defined(_WIN32)
#include <windows.h>
#endif

FILE *fopen_utf8(const std::string &path, const char *mode) {
#if defined(_WIN32)
  auto widen = [](const char *s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0);
    std::wstring w(n > 0 ? n : 0, L'\0');
    if (n > 0) MultiByteToWideChar(CP_UTF8, 0, s, -1, &w[0], n);
    if (!w.empty()) w.pop_back(); // 終端の NUL
    return w;
  };
  return _wfopen(widen(path.c_str()).c_str(), widen(mode).c_str());
#else
  return fopen(path.c_str(), mode);
#endif
}

static void put_le16(uint8_t *p, uint16_t v) {
  p[0] = (uint8_t)(v & 0xff);
  p[1] = (uint8_t)(v >> 8);
}

static void put_le32(uint8_t *p, uint32_t v) {
  p[0] = (uint8_t)(v & 0xff);
  p[1] = (uint8_t)((v >> 8) & 0xff);
  p[2] = (uint8_t)((v >> 16) & 0xff);
  p[3] = (uint8_t)(v >> 24);
}

static const int WAV_HEADER_SIZE = 44;
static const int WAV_CHANNELS = 2;
static const int WAV_BYTES_PER_FRAME = WAV_CHANNELS * 2;
// RIFF のサイズは 32bit なので、data がこれを超える分は書かない
static const uint32_t WAV_MAX_DATA_BYTES = 0xFFFFFFFFu - (WAV_HEADER_SIZE - 8);

static void build_header(uint8_t *h, int rate, uint32_t data_bytes) {
  memcpy(h + 0, "RIFF", 4);
  put_le32(h + 4, (uint32_t)(WAV_HEADER_SIZE - 8) + data_bytes);
  memcpy(h + 8, "WAVE", 4);
  memcpy(h + 12, "fmt ", 4);
  put_le32(h + 16, 16);                                   // fmt チャンクのサイズ
  put_le16(h + 20, 1);                                    // PCM
  put_le16(h + 22, WAV_CHANNELS);
  put_le32(h + 24, (uint32_t)rate);
  put_le32(h + 28, (uint32_t)rate * WAV_BYTES_PER_FRAME); // byte rate
  put_le16(h + 32, WAV_BYTES_PER_FRAME);                  // block align
  put_le16(h + 34, 16);                                   // bits per sample
  memcpy(h + 36, "data", 4);
  put_le32(h + 40, data_bytes);
}

bool WavWriter::open(const std::string &path, int rate) {
  close();
  if (rate <= 0) return false;
  fp = fopen_utf8(path, "wb");
  if (!fp) return false;
  uint8_t h[WAV_HEADER_SIZE];
  build_header(h, rate, 0);
  if (fwrite(h, 1, sizeof(h), fp) != sizeof(h)) {
    fclose(fp);
    fp = nullptr;
    return false;
  }
  sample_rate = rate;
  frames = 0;
  data_bytes = 0;
  file_path = path;
  return true;
}

bool WavWriter::would_overflow(int count) const {
  if (count <= 0) return false;
  return (uint64_t)data_bytes + (uint64_t)count * WAV_BYTES_PER_FRAME >
         WAV_MAX_DATA_BYTES;
}

bool WavWriter::write(const int16_t *samples, int count) {
  if (!fp || !samples || count <= 0) return fp != nullptr;
  uint64_t bytes = (uint64_t)count * WAV_BYTES_PER_FRAME;
  if ((uint64_t)data_bytes + bytes > WAV_MAX_DATA_BYTES) {
    return false; // 4GB の上限に達した
  }
  // ファイルはリトルエンディアン。対応ホストはすべてリトルエンディアンなので
  // そのまま書く。
  if (fwrite(samples, 1, (size_t)bytes, fp) != (size_t)bytes) {
    return false;
  }
  data_bytes += (uint32_t)bytes;
  frames += (uint64_t)count;
  return true;
}

void WavWriter::close() {
  if (!fp) return;
  uint8_t h[WAV_HEADER_SIZE];
  build_header(h, sample_rate, data_bytes);
  if (fseek(fp, 0, SEEK_SET) == 0) {
    fwrite(h, 1, sizeof(h), fp);
  }
  fclose(fp);
  fp = nullptr;
}

int64_t expected_video_frames(int64_t audio_pos, int fps, int rate) {
  if (audio_pos <= 0 || fps <= 0 || rate <= 0) return 0;
  // audio_pos * fps はオーバーフローしないよう商と余りに分ける
  int64_t q = audio_pos / rate;
  int64_t r = audio_pos % rate;
  return q * fps + (r * fps) / rate;
}
