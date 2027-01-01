// sjis_to_utf8() の変換。D88 のディスク名（Shift_JIS）の表示に使う。

#include "common.h"
#include <cstdio>
#include <cstring>

static int failures = 0;

static void check(const char *msg, const char *sjis, const char *expected,
                  size_t buffer_len = 64) {
  char out[64];
  size_t len = sjis_to_utf8(sjis, out, buffer_len);
  if (strcmp(out, expected) == 0 && len == strlen(expected)) {
    printf("  ok   %s\n", msg);
  } else {
    printf("  FAIL %s: \"%s\"\n", msg, out);
    failures++;
  }
}

int main() {
  check("ascii", "DISK A~\\", "DISK A~\\");
  check("half-width katakana", "\xc3\xde\xa8\xbd\xb8", "ﾃﾞｨｽｸ");
  check("kanji", "\x93\xb9\x89\xbb\x8e\x74\x8e\x45\x90\x6c\x8e\x96\x8c\x8f\x82\x50",
        "道化師殺人事件１");
  check("trail byte 0x5c", "\x95\x5c", "表");
  check("NEC extension", "\x87\x40", "①");
  check("two-byte UTF-8", "\x83\xbf\x81\x7e", "α×");
  check("IBM extension", "\xfb\xfc", "髙");
  check("last rows", "\xea\xa4", "熙");
  check("cut in the middle", "A\x93", "A?");
  check("undefined character", "\x85\x40" "A", "?A");
  check("output buffer full", "\x93\xb9\x89\xbb", "道", 6);
  printf("%s\n", failures ? "FAILED" : "PASSED");
  return failures ? 1 : 0;
}
