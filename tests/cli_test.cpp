// コマンドライン解析: QUASI88 マニュアルの「書式」の例と、オプションの扱い。

#include "cli.h"
#include <cstdio>
#include <string>
#include <vector>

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

static CliOptions parse(std::vector<std::string> args) {
  args.insert(args.begin(), "BubiC-8801MA");
  std::vector<char *> argv;
  for (auto &a : args) argv.push_back(&a[0]);
  CliOptions opt;
  parse_cli((int)argv.size(), argv.data(), opt);
  return opt;
}

static bool drives(const CliOptions &o, const char *p1, int n1, const char *p2,
                   int n2) {
  return o.images[0].path == p1 && o.images[0].image == n1 &&
         o.images[1].path == p2 && o.images[1].image == n2;
}

static void test_images() {
  printf("image files (QUASI88 manual examples)\n");
  CHECK(drives(parse({"a.d88"}), "a.d88", 0, "", 0), "a.d88");
  CHECK(drives(parse({"a.d88", "b.d88"}), "a.d88", 0, "b.d88", 0),
        "a.d88 b.d88");
  CHECK(drives(parse({"x.d88", "3"}), "x.d88", 3, "", 0), "x.d88 3");
  CHECK(drives(parse({"x.d88", "2", "4"}), "x.d88", 2, "x.d88", 4),
        "x.d88 2 4");
  CHECK(drives(parse({"x.d88", "3", "y.d88"}), "x.d88", 3, "y.d88", 0),
        "x.d88 3 y.d88");
  CHECK(drives(parse({"x.d88", "y.d88", "3"}), "x.d88", 0, "y.d88", 3),
        "x.d88 y.d88 3");
  CHECK(drives(parse({"x.d88", "4", "y.d88", "2"}), "x.d88", 4, "y.d88", 2),
        "x.d88 4 y.d88 2");

  CliOptions o = parse({"a.d88", "b.d88", "c.d88"});
  CHECK(drives(o, "a.d88", 0, "b.d88", 0) && !o.messages.empty(),
        "a third image is ignored with a warning");
  o = parse({"x.d88", "0"});
  CHECK(drives(o, "x.d88", 1, "", 0) && !o.messages.empty(),
        "image-number 0 becomes 1");
  o = parse({"-v1s", "x.d88", "2", "-4mhz"});
  CHECK(drives(o, "x.d88", 2, "", 0) && o.boot_mode == 0 && o.cpu_type == 1,
        "options before and after the image");
  o = parse({"-diskimage", "x.d88", "-diskimage", "y.d88"});
  CHECK(drives(o, "y.d88", 0, "", 0), "-diskimage: the last one to drive 1:");
}

static void test_options() {
  printf("options\n");
  CliOptions o = parse({});
  CHECK(o.boot_mode == -1 && o.cpu_type == -1 && o.messages.empty() && !o.any,
        "nothing given: resume stays on");
  CHECK(parse({"a.d88"}).any, "an image turns resume off");
  CHECK(parse({"-v2"}).any, "an option turns resume off");
  CHECK(parse({"-bogus"}).any, "even an unknown option turns resume off");

  o = parse({"-v2", "-n"});
  CHECK(o.boot_mode == 3, "the last of exclusive options wins");
  o = parse({"-8mhz", "-sd2", "-romboot", "-24k", "-pcg", "-nowait"});
  CHECK(o.cpu_type == 0 && o.sound_board2 == 1 && o.boot_from_rom == 1 &&
            o.monitor_24k == 1 && o.pcg == 1 && o.nowait == 1,
        "fixed-value options");
  o = parse({"-mouse", "-nomouse"});
  CHECK(o.mouse == 0, "-nomouse after -mouse");
  o = parse({"-joymouse"});
  CHECK(o.mouse == 2, "-joymouse");

  o = parse({"-extram", "2"});
  CHECK(o.exram_boards == 2, "-extram 2");
  o = parse({"-extram", "3"});
  CHECK(o.exram_boards == -1 && !o.messages.empty(), "-extram 3 is refused");
  o = parse({"-extram", "4", "-noextram"});
  CHECK(o.exram_boards == 0, "-noextram");
  o = parse({"-speed", "200"});
  CHECK(o.speed == 200, "-speed 200");
  o = parse({"-speed", "24"});
  CHECK(o.speed == -1 && !o.messages.empty(),
        "-speed below 25 is refused (the emulator would run at x1)");
  o = parse({"-speed", "25"});
  CHECK(o.speed == 25, "-speed 25");
  o = parse({"-speed", "abc"});
  CHECK(o.speed == -1 && !o.messages.empty(), "-speed not a number");
  o = parse({"-sf", "48000"});
  CHECK(o.sample_freq == 48000, "-sf 48000");
  o = parse({"-samplefreq", "22050"});
  CHECK(o.sample_freq == -1 && !o.messages.empty(),
        "-samplefreq 22050 is refused");
  o = parse({"-keyboard", "2"});
  CHECK(o.jis_keyboard == 0, "-keyboard 2: English");
  o = parse({"-keyboard", "1"});
  CHECK(o.jis_keyboard == 1, "-keyboard 1: Japanese");

  o = parse({"-tapeload", "a.t88", "-resumefile", "s.sta"});
  CHECK(o.tape_load == "a.t88" && o.resume_file == "s.sta", "file arguments");
  o = parse({"-tapeload"});
  CHECK(o.tape_load.empty() && !o.messages.empty(), "missing argument");

  o = parse({"-help"});
  CHECK(o.help, "-help");
  o = parse({"-noconfig", "-resume", "-ro"});
  CHECK(o.no_config && o.resume && o.readonly == 1, "-noconfig -resume -ro");
}

static void test_unknown() {
  printf("unknown options\n");
  CliOptions o = parse({"-frameskip", "a.d88"});
  CHECK(drives(o, "a.d88", 0, "", 0) && o.messages.size() == 1,
        "a QUASI88 option BubiC lacks is an unknown option");
  o = parse({"-bogus", "a.d88"});
  CHECK(drives(o, "a.d88", 0, "", 0) && o.messages.size() == 1,
        "an unknown option is skipped alone");
  o = parse({"-psn_0_12345", "-NSDocumentRevisionsDebugMode", "YES", "a.d88"});
  CHECK(drives(o, "a.d88", 0, "", 0) && o.messages.empty(),
        "arguments added by macOS are skipped silently");
  o = parse({"-psn_0_12345"});
  CHECK(!o.any, "arguments added by macOS keep resume on");
}

int main() {
  test_images();
  test_options();
  test_unknown();
  if (failures) {
    printf("%d failure(s)\n", failures);
    return 1;
  }
  printf("all passed\n");
  return 0;
}
