// 録音・録画: WAV ヘッダの内容と、音声基準の同期の式（expected_video_frames）。

#include "wav_writer.h"
#include <cstdio>
#include <cstring>
#include <vector>

static const char *PATH = "recorder_test.wav";
static int failures = 0;

#define CHECK(cond, msg)                                                       \
  do {                                                                         \
    if (cond) {                                                                \
      printf("  ok   %s\n", msg);                                              \
    } else {                                                                   \
      printf("  FAIL %s\n", msg);                                              \
      failures++;                                                              \
    }                                                                          \
  } while (0)

static uint32_t le32(const uint8_t *p) {
  return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24);
}
static uint16_t le16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }

static std::vector<uint8_t> read_file() {
  std::vector<uint8_t> v;
  FILE *fp = fopen(PATH, "rb");
  if (!fp) return v;
  int c;
  while ((c = fgetc(fp)) != EOF) v.push_back((uint8_t)c);
  fclose(fp);
  return v;
}

static void test_wav_header() {
  printf("WAV header\n");
  const int rate = 55467;
  WavWriter w;
  CHECK(w.open(PATH, rate), "open");
  std::vector<int16_t> buf(1000 * 2);
  for (size_t i = 0; i < buf.size(); i++) buf[i] = (int16_t)(i * 7 - 3000);
  CHECK(w.write(buf.data(), 600), "write 600 frames");
  CHECK(w.write(buf.data() + 1200, 400), "write 400 frames");
  CHECK(w.frames_written() == 1000, "frames_written == 1000");
  w.close();

  std::vector<uint8_t> f = read_file();
  const uint32_t data_bytes = 1000 * 4;
  CHECK(f.size() == 44 + data_bytes, "file size = 44 + data");
  if (f.size() < 44) return;
  CHECK(memcmp(&f[0], "RIFF", 4) == 0, "RIFF");
  CHECK(le32(&f[4]) == 36 + data_bytes, "RIFF size = 36 + data");
  CHECK(memcmp(&f[8], "WAVEfmt ", 8) == 0, "WAVEfmt ");
  CHECK(le32(&f[16]) == 16, "fmt size 16");
  CHECK(le16(&f[20]) == 1, "PCM");
  CHECK(le16(&f[22]) == 2, "2 channels");
  CHECK(le32(&f[24]) == (uint32_t)rate, "sample rate");
  CHECK(le32(&f[28]) == (uint32_t)rate * 4, "byte rate");
  CHECK(le16(&f[32]) == 4, "block align");
  CHECK(le16(&f[34]) == 16, "16 bits");
  CHECK(memcmp(&f[36], "data", 4) == 0, "data");
  CHECK(le32(&f[40]) == data_bytes, "data size");
  CHECK(f.size() == 44 + data_bytes &&
            memcmp(&f[44], buf.data(), data_bytes) == 0,
        "samples written as-is");
  remove(PATH);
}

static void test_wav_empty() {
  printf("WAV empty\n");
  WavWriter w;
  CHECK(w.open(PATH, 44100), "open");
  w.close();
  std::vector<uint8_t> f = read_file();
  CHECK(f.size() == 44, "header only");
  if (f.size() == 44) {
    CHECK(le32(&f[4]) == 36, "RIFF size 36");
    CHECK(le32(&f[40]) == 0, "data size 0");
  }
  remove(PATH);
}

static void test_expected_frames() {
  printf("expected_video_frames\n");
  const int rates[] = {44100, 48000, 55467};
  const int fpss[] = {60, 30, 15};
  bool exact = true, floor_ok = true, monotonic = true;
  for (int rate : rates) {
    for (int fps : fpss) {
      // 1秒ちょうどで fps 枚
      if (expected_video_frames(rate, fps, rate) != fps) exact = false;
      if (expected_video_frames(rate * 10LL, fps, rate) != fps * 10LL) exact = false;
      // 端数は切り捨て: 1フレーム分に1サンプル足りなければ0枚
      int64_t one = (rate + fps - 1) / fps; // 1フレーム目に届く最小のサンプル数
      if (expected_video_frames(one - 1, fps, rate) != 0) floor_ok = false;
      if (expected_video_frames(one, fps, rate) != 1) floor_ok = false;
      int64_t prev = 0;
      for (int64_t pos = 0; pos < rate * 3LL; pos += 97) {
        int64_t e = expected_video_frames(pos, fps, rate);
        if (e < prev || e != pos * fps / rate) monotonic = false;
        prev = e;
      }
    }
  }
  CHECK(exact, "1s / 10s of audio gives fps / 10*fps frames");
  CHECK(floor_ok, "fraction is floored");
  CHECK(monotonic, "monotonic and equal to pos*fps/rate");

  // 長時間・巨大な値でもオーバーフローしない
  const int64_t big = INT64_MAX / 4;
  int64_t e = expected_video_frames(big, 60, 55467);
  int64_t want = (big / 55467) * 60 + (big % 55467) * 60 / 55467;
  CHECK(e == want && e > 0, "no overflow on huge audio_pos");

  CHECK(expected_video_frames(0, 60, 48000) == 0, "pos 0");
  CHECK(expected_video_frames(-5, 60, 48000) == 0, "negative pos");
  CHECK(expected_video_frames(48000, 0, 48000) == 0, "fps 0");
  CHECK(expected_video_frames(48000, 60, 0) == 0, "rate 0");
}

int main() {
  test_wav_header();
  test_wav_empty();
  test_expected_frames();
  if (failures) {
    printf("%d failure(s)\n", failures);
    return 1;
  }
  printf("all passed\n");
  return 0;
}
