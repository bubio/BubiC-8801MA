// Command line options, in QUASI88's format:
//   BubiC-8801MA [-option ...] [image-file [image-No] [image-file [image-No]]]
// Parsing only: it touches neither config nor EMU, so it can be tested alone.
// main.cpp applies the result.

#ifndef _SDL3_CLI_H_
#define _SDL3_CLI_H_

#include <string>
#include <vector>

struct CliOptions {
  // -1: not given on the command line
  int boot_mode = -1;     // MODE_PC88_V1S / V1H / V2 / N
  int cpu_type = -1;      // config.cpu_type: 0 = 8MHz, 1 = 4MHz
  int sound_board2 = -1;  // 1: -sd2 (OPNA), 0: -sd (OPN)
  int boot_from_rom = -1; // 1: -romboot, 0: -diskboot
  int exram_boards = -1;  // 128KB boards: 0, 1, 2 or 4
  int mouse = -1;         // 0: -nomouse, 1: -mouse, 2: -joymouse
  int monitor_24k = -1;   // 1: -24k, 0: -15k
  int pcg = -1;
  int mem_wait = -1;
  int speed = -1;         // percent, 25 - 5000
  int nowait = -1;
  int fullscreen = -1;
  int window_scale = -1;  // config.window_scale_idx: 0 = -full, 2 = -double
  int tenkey = -1;
  int cursor = -1;
  int jis_keyboard = -1;  // -keyboard 1: 1, -keyboard 2: 0
  int mousespeed = -1;    // percent, 5 - 400
  int sample_freq = -1;   // Hz
  int readonly = -1;      // 1: -ro, 0: -rw
  bool no_config = false;
  bool resume = false;
  std::string resume_file;
  std::string tape_load;
  std::string tape_save;
  // Not an option: a CD image opened from Finder at launch (see main.cpp)
  std::string cd_image;

  // Drive 1: and 2:. image is 1-based; 0 means not given.
  struct Image {
    std::string path;
    int image = 0;
  } images[2];

  // Any argument given (but those macOS adds). Resume is then off for the
  // run: neither restored on launch nor saved on quit.
  bool any = false;

  bool help = false;
  bool version = false;

  // "error: ..." / "warning: ..." lines, in QUASI88's wording
  std::vector<std::string> messages;
};

void parse_cli(int argc, char *argv[], CliOptions &opt);
const char *cli_usage();

#endif
