// Command line options, in QUASI88's format (see cli.h).
//
// As in QUASI88: arguments that start with '-' are options, the others are
// disk images; a number after an image picks the image inside it; when an
// option is given twice the last one wins; an unknown option or a bad value
// is reported and skipped, and the rest of the command line still applies.
// Only the QUASI88 options that BubiC has a counterpart for are implemented.

#include "cli.h"
#include <cstdlib>
#include <cstring>

namespace {

enum Kind {
  K_FIX,   // *ivar = value
  K_INT,   // *ivar = argument, within [min, max]
  K_STR,   // *svar = argument
};

struct Option {
  const char *name;
  Kind kind;
  int *ivar;
  int value; // K_FIX: the value; K_INT: the minimum
  int max;
  std::string *svar;
};

const int sample_freqs[] = {44100, 48000, 55467, 88200, 96000};

// QUASI88 caps images at 32 per file; BubiC's D88 scan allows more.
const int MAX_IMAGE_NO = 64;

bool parse_int(const char *s, int &out) {
  char *end;
  long v = strtol(s, &end, 0);
  if (*s == '\0' || *end != '\0') return false;
  out = (int)v;
  return true;
}

// Arguments that macOS adds by itself (-psn_0_123 from old Finders,
// -NSDocumentRevisionsDebugMode YES from Xcode). Returns how many to skip.
int host_argument(const char *arg, const char *next) {
  if (strncmp(arg, "-psn_", 5) == 0) return 1;
  if (strncmp(arg, "-NS", 3) == 0 || strncmp(arg, "-Apple", 6) == 0) {
    return (next && next[0] != '-') ? 2 : 1;
  }
  return 0;
}

} // namespace

void parse_cli(int argc, char *argv[], CliOptions &opt) {
  // Options that take a fixed value share one variable, so the last one wins.
  const Option table[] = {
      {"n", K_FIX, &opt.boot_mode, 3, 0, nullptr},
      {"v1s", K_FIX, &opt.boot_mode, 0, 0, nullptr},
      {"v1h", K_FIX, &opt.boot_mode, 1, 0, nullptr},
      {"v2", K_FIX, &opt.boot_mode, 2, 0, nullptr},
      {"4mhz", K_FIX, &opt.cpu_type, 1, 0, nullptr},
      {"8mhz", K_FIX, &opt.cpu_type, 0, 0, nullptr},
      {"sd", K_FIX, &opt.sound_board2, 0, 0, nullptr},
      {"sd2", K_FIX, &opt.sound_board2, 1, 0, nullptr},
      {"romboot", K_FIX, &opt.boot_from_rom, 1, 0, nullptr},
      {"diskboot", K_FIX, &opt.boot_from_rom, 0, 0, nullptr},
      {"extram", K_INT, &opt.exram_boards, 0, 64, nullptr},
      {"noextram", K_FIX, &opt.exram_boards, 0, 0, nullptr},
      {"nomouse", K_FIX, &opt.mouse, 0, 0, nullptr},
      {"mouse", K_FIX, &opt.mouse, 1, 0, nullptr},
      {"joymouse", K_FIX, &opt.mouse, 2, 0, nullptr},
      {"24k", K_FIX, &opt.monitor_24k, 1, 0, nullptr},
      {"15k", K_FIX, &opt.monitor_24k, 0, 0, nullptr},
      {"pcg", K_FIX, &opt.pcg, 1, 0, nullptr},
      {"nopcg", K_FIX, &opt.pcg, 0, 0, nullptr},
      {"tapeload", K_STR, nullptr, 0, 0, &opt.tape_load},
      {"tapesave", K_STR, nullptr, 0, 0, &opt.tape_save},
      {"mem_wait", K_FIX, &opt.mem_wait, 1, 0, nullptr},
      {"mem_nowait", K_FIX, &opt.mem_wait, 0, 0, nullptr},
      // below x0.25 the emulator runs at x1 (EMU::run)
      {"speed", K_INT, &opt.speed, 25, 5000, nullptr},
      {"nowait", K_FIX, &opt.nowait, 1, 0, nullptr},
      {"wait", K_FIX, &opt.nowait, 0, 0, nullptr},
      {"full", K_FIX, &opt.window_scale, 0, 0, nullptr},
      {"double", K_FIX, &opt.window_scale, 2, 0, nullptr},
      {"fullscreen", K_FIX, &opt.fullscreen, 1, 0, nullptr},
      {"window", K_FIX, &opt.fullscreen, 0, 0, nullptr},
      {"tenkey", K_FIX, &opt.tenkey, 1, 0, nullptr},
      {"notenkey", K_FIX, &opt.tenkey, 0, 0, nullptr},
      {"cursor", K_FIX, &opt.cursor, 1, 0, nullptr},
      {"nocursor", K_FIX, &opt.cursor, 0, 0, nullptr},
      {"keyboard", K_INT, &opt.jis_keyboard, 1, 2, nullptr},
      {"mousespeed", K_INT, &opt.mousespeed, 5, 400, nullptr},
      {"samplefreq", K_INT, &opt.sample_freq, 0, 0x7fffffff, nullptr},
      {"sf", K_INT, &opt.sample_freq, 0, 0x7fffffff, nullptr},
      {"ro", K_FIX, &opt.readonly, 1, 0, nullptr},
      {"rw", K_FIX, &opt.readonly, 0, 0, nullptr},
      {"resumefile", K_STR, nullptr, 0, 0, &opt.resume_file},
      // BubiC checks no version, so "force" is the same as -resumefile.
      {"resumeforce", K_STR, nullptr, 0, 0, &opt.resume_file},
  };

  int drive = 0;
  for (int i = 1; i < argc;) {
    const char *arg = argv[i];
    const char *next = (i + 1 < argc) ? argv[i + 1] : nullptr;

    if (arg[0] != '-') {
      opt.any = true;
      // A disk image, then the image numbers that follow it
      bool taken = false;
      if (drive >= 2) {
        opt.messages.push_back("warning: too many image file");
      } else {
        opt.images[drive].path = arg;
        opt.images[drive].image = 0;
        drive++;
        taken = true;
      }
      int j = 0;
      for (; i + j + 1 < argc; j++) {
        int img;
        if (!parse_int(argv[i + j + 1], img)) break;
        if (!taken) {
          opt.messages.push_back("error: ignored image-number " +
                                 std::to_string(img));
          continue;
        }
        if (j == 0) drive--; // the number belongs to the image just set
        if (drive >= 2) {
          opt.messages.push_back("error: too many image-number");
          continue;
        }
        if (img < 1 || img > MAX_IMAGE_NO) {
          opt.messages.push_back("error: invalid image-number " +
                                 std::to_string(img) +
                                 ". (change image-no to 1)");
          img = 1;
        }
        opt.images[drive].path = arg;
        opt.images[drive].image = img;
        drive++;
      }
      i += j + 1;
      continue;
    }

    if (int skip = host_argument(arg, next)) {
      i += skip;
      continue;
    }
    opt.any = true;

    const char *name = arg + 1;
    if (strcmp(name, "help") == 0 || strcmp(name, "h") == 0 ||
        strcmp(name, "-help") == 0) {
      opt.help = true;
      i++;
      continue;
    }
    if (strcmp(name, "version") == 0 || strcmp(name, "-version") == 0) {
      opt.version = true;
      i++;
      continue;
    }
    if (strcmp(name, "noconfig") == 0) {
      opt.no_config = true;
      i++;
      continue;
    }
    if (strcmp(name, "resume") == 0) {
      opt.resume = true;
      i++;
      continue;
    }
    if (strcmp(name, "diskimage") == 0) {
      // QUASI88: the file goes to drive 1: and drive 2: is cleared
      if (!next) {
        opt.messages.push_back(std::string("error: ") + arg +
                               " requires an argument");
        i++;
        continue;
      }
      opt.images[0].path = next;
      opt.images[0].image = 0;
      opt.images[1] = CliOptions::Image();
      drive = 1;
      i += 2;
      continue;
    }

    const Option *op = nullptr;
    for (const Option &o : table) {
      if (strcmp(name, o.name) == 0) {
        op = &o;
        break;
      }
    }
    if (op) {
      if (op->kind == K_FIX) {
        *op->ivar = op->value;
        i++;
        continue;
      }
      if (!next) {
        opt.messages.push_back(std::string("error: ") + arg +
                               " requires an argument");
        i++;
        continue;
      }
      if (op->kind == K_STR) {
        *op->svar = next;
      } else {
        int v;
        if (parse_int(next, v) && op->value <= v && v <= op->max) {
          *op->ivar = v;
        } else {
          opt.messages.push_back(std::string("error: invalid value ") + arg +
                                 " " + next);
        }
      }
      i += 2;
      continue;
    }

    opt.messages.push_back(std::string("error: unknown option ") + arg);
    i++;
  }

  // Values that the table's range cannot express
  if (opt.exram_boards > 0 && opt.exram_boards != 1 && opt.exram_boards != 2 &&
      opt.exram_boards != 4) {
    opt.messages.push_back("error: invalid value -extram " +
                           std::to_string(opt.exram_boards) +
                           " (0, 1, 2 or 4)");
    opt.exram_boards = -1;
  }
  if (opt.jis_keyboard != -1) {
    // -keyboard 1: Japanese 106 keys, 2: English 101 keys
    opt.jis_keyboard = (opt.jis_keyboard == 1) ? 1 : 0;
  }
  if (opt.sample_freq != -1) {
    bool ok = false;
    for (int f : sample_freqs) ok |= (f == opt.sample_freq);
    if (!ok) {
      opt.messages.push_back(
          "error: invalid value -samplefreq " +
          std::to_string(opt.sample_freq) +
          " (44100, 48000, 55467, 88200 or 96000)");
      opt.sample_freq = -1;
    }
  }
}

const char *cli_usage() {
  return
      "Usage: BubiC-8801MA [-option ...] [image-file [image-No] [image-file "
      "[image-No]]]\n"
      "\n"
      "  The first image goes to drive 1:, the second to drive 2:.\n"
      "  A number after an image file picks the image inside it (1, 2, ...).\n"
      "  One multi-image file with no number: image 1 to drive 1:, image 2 to "
      "drive 2:.\n"
      "  Options given on the command line are not saved to "
      "BubiC-8801MA.ini.\n"
      "  With any argument, resume is off: the state of the last quit is not\n"
      "  restored, and the state at quit is not saved.\n"
      "\n"
      "PC-8801:\n"
      "  -v2 | -v1h | -v1s | -n    boot mode\n"
      "  -4mhz | -8mhz             CPU clock\n"
      "  -sd | -sd2                sound board (OPN) / sound board II (OPNA)\n"
      "  -romboot | -diskboot      boot from ROM BASIC / from disk\n"
      "  -extram <n> | -noextram   extended RAM: n x 128KB (n = 0, 1, 2, 4)\n"
      "  -nomouse | -mouse | -joymouse   mouse mode\n"
      "  -24k | -15k               monitor: high resolution / standard\n"
      "  -pcg | -nopcg             PCG-8100\n"
      "  -tapeload <file>          tape image to load\n"
      "  -tapesave <file>          tape image to save to\n"
      "\n"
      "Emulation:\n"
      "  -speed <rate>             speed in percent (25 - 5000)\n"
      "  -nowait | -wait           full speed / normal speed\n"
      "  -mem_wait | -mem_nowait   memory wait\n"
      "\n"
      "Screen:\n"
      "  -full | -double           window size x1 / x2\n"
      "  -fullscreen | -window     fullscreen / window\n"
      "\n"
      "Sound:\n"
      "  -samplefreq <rate>, -sf <rate>   44100, 48000, 55467, 88200, 96000\n"
      "\n"
      "Input:\n"
      "  -tenkey | -notenkey       0 - 9 keys as the numeric keypad\n"
      "  -cursor | -nocursor       cursor keys as numeric keypad 2,4,6,8\n"
      "  -keyboard <n>             1: Japanese 106 keys, 2: English 101 keys\n"
      "  -mousespeed <rate>        mouse sensitivity in percent (5 - 400)\n"
      "\n"
      "Others:\n"
      "  -diskimage <file>         same as giving the image file alone\n"
      "  -ro | -rw                 open disk images write-protected / "
      "writable\n"
      "  -resume                   load the resume state (it is not saved "
      "at quit)\n"
      "  -resumefile <file>        load the state file\n"
      "  -noconfig                 neither read nor write BubiC-8801MA.ini\n"
      "  -help                     show this help and quit\n"
      "  -version                  show the version and quit\n";
}
