// WAV 書き出しと、録画の音声基準同期の計算。
// SDL に依存しないので tests/ から単体でテストできる。
#ifndef BUBIC_WAV_WRITER_H
#define BUBIC_WAV_WRITER_H

#include <cstdint>
#include <cstdio>
#include <string>

// 16bit ステレオ PCM の WAV を書く。close() で RIFF と data のサイズを書き戻す。
class WavWriter {
public:
  WavWriter() = default;
  ~WavWriter() { close(); }
  WavWriter(const WavWriter &) = delete;
  WavWriter &operator=(const WavWriter &) = delete;

  // path は UTF-8
  bool open(const std::string &path, int rate);
  // frames はステレオのサンプル組の数（int16_t は frames * 2 個）
  bool write(const int16_t *samples, int frames);
  void close();

  bool is_open() const { return fp != nullptr; }
  // frames 組を書くと WAV のサイズ上限（4GB）を超えるか
  bool would_overflow(int frames) const;
  int rate() const { return sample_rate; }
  uint64_t frames_written() const { return frames; }
  const std::string &path() const { return file_path; }

private:
  FILE *fp = nullptr;
  int sample_rate = 0;
  uint64_t frames = 0;
  uint32_t data_bytes = 0;
  std::string file_path;
};

// UTF-8 パスで fopen する（Windows では _wfopen を使う）
FILE *fopen_utf8(const std::string &path, const char *mode);

// 音声の位置 audio_pos（サンプル組の数）までに書いておくべき映像フレーム数。
// expected = audio_pos * fps / rate を切り捨てで求める。
int64_t expected_video_frames(int64_t audio_pos, int fps, int rate);

#endif
