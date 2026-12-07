// DISK::open() で同じイメージを開き直したときの挙動。
// 外部で更新されたファイルは読み直し、ゲストの書き込みで上書きしないこと。
// _ANY2D88 でビルドし、DISK を EMU なしで単体で動かす。

#include "vm/disk.h"
#include <cstdio>
#include <cstring>
#include <vector>

static const char *PATH = "disk_reopen_test.d88";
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

static const int HDR_SIZE = 0x2b0;

// 1トラック1セクタ(256バイト)の最小D88を、指定バイトで埋めて書く
static void write_d88(uint8_t fill) {
  const int total = HDR_SIZE + 16 + 256;
  std::vector<uint8_t> img(total, 0);
  img[0x1c] = total & 0xff;
  img[0x1d] = (total >> 8) & 0xff;
  img[0x20] = HDR_SIZE & 0xff; // track 0 offset
  img[0x21] = (HDR_SIZE >> 8) & 0xff;
  uint8_t *s = &img[HDR_SIZE];
  s[2] = 1;    // R
  s[3] = 1;    // N (256 bytes)
  s[4] = 1;    // sectors in track
  s[15] = 0x01; // data size 256
  memset(s + 16, fill, 256);
  FILE *fp = fopen(PATH, "wb");
  fwrite(img.data(), 1, img.size(), fp);
  fclose(fp);
}

static uint8_t file_fill() {
  FILE *fp = fopen(PATH, "rb");
  fseek(fp, HDR_SIZE + 16, SEEK_SET);
  int c = fgetc(fp);
  fclose(fp);
  return (uint8_t)c;
}

static uint8_t disk_fill(DISK *d) {
  return d->get_sector(0, 0, 0) ? d->sector[0] : 0;
}

static void guest_write(DISK *d, uint8_t v) {
  d->get_sector(0, 0, 0);
  memset(d->sector, v, 256);
}

int main() {
  // DISK はバッファが大きいのでヒープに置く
  {
    puts("1) 外部で更新されたファイルを開き直すと新しい内容になる");
    write_d88('A');
    DISK *d = new DISK();
    d->open(_T("disk_reopen_test.d88"), 0);
    CHECK(disk_fill(d) == 'A', "初回は A");
    write_d88('B');
    d->open(_T("disk_reopen_test.d88"), 0);
    CHECK(disk_fill(d) == 'B', "開き直すと B");
    d->close();
    delete d;
  }
  {
    puts("2) 外部更新がなければ、ゲストの書き込みは残り close で保存される");
    write_d88('A');
    DISK *d = new DISK();
    d->open(_T("disk_reopen_test.d88"), 0);
    guest_write(d, 'C');
    d->open(_T("disk_reopen_test.d88"), 0);
    CHECK(disk_fill(d) == 'C', "バッファは C のまま");
    d->close();
    CHECK(file_fill() == 'C', "close 後のファイルは C");
    delete d;
  }
  {
    puts("3) ゲストの書き込み後に外部で更新されたら、ファイルを優先する");
    write_d88('A');
    DISK *d = new DISK();
    d->open(_T("disk_reopen_test.d88"), 0);
    guest_write(d, 'C');
    write_d88('D');
    d->open(_T("disk_reopen_test.d88"), 0);
    CHECK(disk_fill(d) == 'D', "開き直すと D");
    d->close();
    CHECK(file_fill() == 'D', "close 後もファイルは D");
    delete d;
  }
  remove(PATH);
  printf("%s (%d failures)\n", failures ? "FAILED" : "PASSED", failures);
  return failures ? 1 : 0;
}
