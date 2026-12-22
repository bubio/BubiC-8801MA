#include "../common.h"
#include "../config.h"
#include "../emu.h"
#include "cli.h"
#include "osd.h"
#include <SDL3/SDL.h>
#include <cstdlib>
#include <cstring>
#include <vector>

#define LOG(fmt, ...) do { fprintf(stderr, "[MAIN] " fmt "\n", ##__VA_ARGS__); fflush(stderr); } while(0)

namespace {

// Command line options last for this run only: before the config is saved,
// each one is put back to the value read from the ini, unless it was changed
// in the menu meanwhile.
struct ConfigOverride {
  size_t offset, size;
  uint32_t mask; // bit fields: the bits the option owns; 0: the whole field
  unsigned char before[8], applied[8];
};
std::vector<ConfigOverride> overrides;

template <typename T> void set_config(T &field, T value) {
  static_assert(sizeof(T) <= 8, "config field too large");
  ConfigOverride o = {};
  o.offset = (size_t)((unsigned char *)&field - (unsigned char *)&config);
  o.size = sizeof(T);
  memcpy(o.before, &field, sizeof(T));
  field = value;
  memcpy(o.applied, &field, sizeof(T));
  overrides.push_back(o);
}

template <typename T> void set_config_bits(T &field, uint32_t mask, uint32_t bits) {
  static_assert(sizeof(T) == 4, "bit field must be 32 bits");
  ConfigOverride o = {};
  o.offset = (size_t)((unsigned char *)&field - (unsigned char *)&config);
  o.size = sizeof(T);
  o.mask = mask;
  memcpy(o.before, &field, sizeof(T));
  field = (T)(((uint32_t)field & ~mask) | (bits & mask));
  memcpy(o.applied, &field, sizeof(T));
  overrides.push_back(o);
}

void restore_overrides() {
#if defined(SUPPORT_PC88_CDROM)
  // Reset turns V2 into V2+CD when booting a CD; load_config turns it back
  // anyway, and -v2 must still match it here.
  if (config.boot_mode == MODE_PC88_V2CD) config.boot_mode = MODE_PC88_V2;
#endif
  unsigned char *base = (unsigned char *)&config;
  for (auto it = overrides.rbegin(); it != overrides.rend(); ++it) {
    unsigned char *p = base + it->offset;
    if (it->mask == 0) {
      if (memcmp(p, it->applied, it->size) == 0) memcpy(p, it->before, it->size);
    } else {
      uint32_t cur, applied, before;
      memcpy(&cur, p, 4);
      memcpy(&applied, it->applied, 4);
      memcpy(&before, it->before, 4);
      if (((cur ^ applied) & it->mask) == 0) {
        cur = (cur & ~it->mask) | (before & it->mask);
        memcpy(p, &cur, 4);
      }
    }
  }
  overrides.clear();
}

void apply_cli_config(const CliOptions &cli) {
  if (cli.boot_mode >= 0) set_config(config.boot_mode, cli.boot_mode);
  if (cli.cpu_type >= 0) set_config(config.cpu_type, cli.cpu_type);
#if defined(_PC8801MA)
  if (cli.sound_board2 >= 0) {
    // Keep a second board already chosen in the menu if the first one fits
    const bool opna = (config.sound_type == 0 || config.sound_type == 4 ||
                       config.sound_type == 5);
    if (cli.sound_board2 != (opna ? 1 : 0)) {
      set_config(config.sound_type, cli.sound_board2 ? 0 : 1);
    }
  }
#endif
  if (cli.boot_from_rom >= 0) {
    set_config_bits(config.dipswitch, DIPSWITCH_BOOT_MASK,
                    cli.boot_from_rom ? DIPSWITCH_BOOT_ROM : DIPSWITCH_BOOT_DISK);
  }
#if defined(USE_EXRAM_BANKS)
  if (cli.exram_boards >= 0) {
    int banks = cli.exram_boards * 4; // a 128KB board is four 32KB banks
    if (banks > PC88_EXRAM_BANKS) banks = PC88_EXRAM_BANKS;
    set_config(config.exram_banks, banks);
  }
#endif
  if (cli.mouse == 0) {
    set_config(config.mouse_enabled, false);
  } else if (cli.mouse > 0) {
    set_config(config.mouse_enabled, true);
    set_config(config.joystick_type, cli.mouse); // 1: mouse, 2: joymouse
  }
  if (cli.monitor_24k >= 0) set_config(config.monitor_type, cli.monitor_24k ? 0 : 1);
  if (cli.pcg >= 0) {
    set_config_bits(config.option_switch, OPTION_SWITCH_PCG8100,
                    cli.pcg ? OPTION_SWITCH_PCG8100 : 0);
  }
  if (cli.mem_wait >= 0) {
    set_config_bits(config.dipswitch, DIPSWITCH_MEMWAIT,
                    cli.mem_wait ? DIPSWITCH_MEMWAIT : 0);
  }
  if (cli.speed >= 0) set_config(config.cpu_power, cli.speed / 100.0f);
  if (cli.nowait >= 0) set_config(config.full_speed, cli.nowait != 0);
  if (cli.window_scale >= 0) set_config(config.window_scale_idx, cli.window_scale);
  if (cli.tenkey >= 0) set_config(config.digit_as_numpad, cli.tenkey != 0);
  if (cli.cursor >= 0) set_config(config.cursor_as_numpad, cli.cursor != 0);
  if (cli.jis_keyboard >= 0) set_config(config.jis_keyboard, cli.jis_keyboard != 0);
  if (cli.mousespeed >= 0) {
    // The menu offers these steps only; take the nearest
    static const int steps[] = {50, 75, 100, 150, 200, 300};
    int best = steps[0];
    for (int s : steps) {
      if (abs(s - cli.mousespeed) < abs(best - cli.mousespeed)) best = s;
    }
    set_config(config.mouse_sensitivity, best);
  }
  if (cli.sample_freq >= 0) {
    // Same order as sound_frequency_table in emu.cpp; cli.cpp checked the value
    static const int freqs[] = {44100, 48000, 55467, 88200, 96000};
    for (int i = 0; i < 5; i++) {
      if (freqs[i] == cli.sample_freq) set_config(config.sound_frequency, i);
    }
  }
}

bool has_cli_media(const CliOptions &cli) {
  return !cli.images[0].path.empty() || !cli.images[1].path.empty() ||
         !cli.tape_load.empty() || !cli.tape_save.empty() ||
         !cli.cd_image.empty();
}

// Files opened from Finder (double-click, Open With, the Dock icon) come as
// Apple Events, not in argv. Those that launched the app are queued as drop
// events with no window while SDL starts (application:openFile: runs before
// applicationDidFinishLaunching:). Take them out of the queue and treat them
// as command line media, so that they boot as image arguments do; files
// opened later stay ordinary drag & drop.
void take_launch_files(CliOptions &cli) {
  SDL_PumpEvents();
  std::vector<std::string> files;
  SDL_Event ev;
  while (SDL_PeepEvents(&ev, 1, SDL_GETEVENT, SDL_EVENT_DROP_FILE,
                        SDL_EVENT_DROP_POSITION) > 0) {
    if (ev.type == SDL_EVENT_DROP_FILE && ev.drop.data) {
      files.push_back(ev.drop.data);
    }
  }
  int drive = cli.images[0].path.empty() ? 0 : (cli.images[1].path.empty() ? 1 : 2);
  for (const std::string &f : files) {
    LOG("Launch file: %s", f.c_str());
    cli.any = true; // resume is off, as with any argument
    if (is_tape_file(f)) {
      if (cli.tape_load.empty() && cli.tape_save.empty()) cli.tape_load = f;
#ifdef USE_COMPACT_DISC
    } else if (is_cd_file(f)) {
      if (cli.cd_image.empty()) cli.cd_image = f;
#endif
    } else if (drive < 2) {
      cli.images[drive].path = f;
      cli.images[drive].image = 0;
      drive++;
    }
  }
}

void open_cli_media(const CliOptions &cli, EMU *emu, OSD *osd) {
  bool inserted = false;
  for (int drv = 0; drv < 2; drv++) {
    const CliOptions::Image &img = cli.images[drv];
    if (img.path.empty()) continue;
    int bank = img.image > 0 ? img.image - 1 : 0;
    int banks = osd->insert_floppy_disk(drv, img.path, bank);
    if (banks < 0) {
      fprintf(stderr, "error: invalid image-number %d. %s has %d image(s)"
              " (change image-no to 1)\n", img.image, img.path.c_str(), -banks);
      banks = osd->insert_floppy_disk(drv, img.path, 0);
    }
    if (banks == 0) {
      fprintf(stderr, "error: cannot open image file %s\n", img.path.c_str());
      continue;
    }
    inserted = true;
    if (cli.readonly == 1) emu->is_floppy_disk_protected(drv, true);
    // One multi-image file and no image number: its 2nd image to drive 2:
    if (drv == 0 && img.image == 0 && cli.images[1].path.empty() && banks >= 2) {
      if (osd->insert_floppy_disk(1, img.path, 1) > 0 && cli.readonly == 1) {
        emu->is_floppy_disk_protected(1, true);
      }
    }
  }

#ifdef USE_COMPACT_DISC
  if (!cli.cd_image.empty()) {
    if (osd->vm && osd->vm->is_compact_disc_connected(0)) {
      inserted |= osd->insert_cd(cli.cd_image);
    } else {
      fprintf(stderr, "error: no CD-ROM drive for %s\n", cli.cd_image.c_str());
    }
  }
#endif

  // The boot device (ROM, disk or CD) is chosen at reset, by what is in the
  // drives; the reset at start-up ran before they were in.
  if (inserted) emu->reset();

  // After the reset: an .n80 is loaded into memory as it is opened
  if (!cli.tape_load.empty()) {
    osd->insert_tape(cli.tape_load, true);
    if (!cli.tape_save.empty()) {
      fprintf(stderr, "warning: -tapesave is ignored with -tapeload"
              " (one tape drive)\n");
    }
  } else if (!cli.tape_save.empty()) {
    osd->insert_tape(cli.tape_save, false);
  }
}

// Options that a state file also holds, and so overrides
bool has_cli_machine_options(const CliOptions &cli) {
  return cli.boot_mode >= 0 || cli.cpu_type >= 0 || cli.sound_board2 >= 0 ||
         cli.boot_from_rom >= 0 || cli.exram_boards >= 0 ||
         cli.monitor_24k >= 0 || cli.pcg >= 0 || cli.mem_wait >= 0;
}

} // namespace

// Entry point
int main(int argc, char *argv[]) {
  setvbuf(stdout, NULL, _IONBF, 0);
  setvbuf(stderr, NULL, _IONBF, 0);

  // -help and -version print only their own text, before the start-up log
  CliOptions cli;
  parse_cli(argc, argv, cli);
  if (cli.help || cli.version) {
    for (const std::string &m : cli.messages) {
      fprintf(stderr, "%s\n", m.c_str());
    }
    if (cli.help) {
      fputs(cli_usage(), stdout);
    } else {
      printf("BubiC-8801MA %s\n", APP_VERSION_STRING);
    }
    return 0;
  }

  LOG("=== BubiC-8801MA starting ===");
  LOG("argc=%d", argc);
  for (int i = 0; i < argc; i++) {
    LOG("argv[%d]=%s", i, argv[i]);
  }
  for (const std::string &m : cli.messages) {
    fprintf(stderr, "%s\n", m.c_str());
  }
  // Paths go into the recent list and states, and a .app started with
  // `open --args` runs in /: make them absolute now.
  for (CliOptions::Image &img : cli.images) img.path = absolute_utf8_path(img.path);
  cli.tape_load = absolute_utf8_path(cli.tape_load);
  cli.tape_save = absolute_utf8_path(cli.tape_save);
  cli.resume_file = absolute_utf8_path(cli.resume_file);

  LOG("Calling common_initialize()...");
  common_initialize();
  LOG("common_initialize() done");

  LOG("Application path: %s", tchar_to_char(get_application_path()));
  LOG("Initial current path: %s", tchar_to_char(get_initial_current_path()));

  if (cli.no_config) {
    LOG("-noconfig: not loading config");
    initialize_config();
  } else {
    LOG("Loading config...");
    load_config(create_local_path(_T("BubiC-8801MA.ini")));
    LOG("Config loaded");
  }
  apply_cli_config(cli);

  LOG("Creating EMU...");
  EMU *emu = new EMU();
  LOG("EMU created");

  LOG("Getting OSD...");
  OSD *osd = emu->get_osd();
  LOG("OSD obtained: %p", (void*)osd);

  take_launch_files(cli);

  if (cli.fullscreen == 1) {
    osd->request_fullscreen(true);
  }

  const bool cli_media = has_cli_media(cli);
  const bool cli_state = cli.resume || !cli.resume_file.empty();
#ifdef USE_STATE
  if (cli_state) {
    if (cli_media) {
      fprintf(stderr, "warning: image files are ignored with -resume"
              " / -resumefile\n");
    }
    if (has_cli_machine_options(cli)) {
      fprintf(stderr, "warning: the state overrides -v2, -8mhz, -sd2 and"
              " other machine options\n");
    }
    if (!cli.resume_file.empty()) {
      if (!osd->load_state_file(cli.resume_file)) {
        fprintf(stderr, "error: cannot load state file %s\n",
                cli.resume_file.c_str());
      }
    } else if (!emu->load_resume_state()) {
      LOG("Failed to restore resume state");
      osd->show_resume_failed_message();
    }
  } else if (config.resume_on_launch && !cli.any) {
    // Any argument turns resume off for the run (see CliOptions::any)
    LOG("Restoring resume state...");
    if (!emu->load_resume_state()) {
      LOG("Failed to restore resume state");
      osd->show_resume_failed_message();
    }
  }
#else
  if (cli_state) {
    fprintf(stderr, "warning: -resume / -resumefile are not supported\n");
  }
#endif
  if (cli_media && !cli_state) {
    open_cli_media(cli, emu, osd);
  }

  LOG("Entering main loop...");
  int frame_count = 0;
  while (!osd->is_terminated()) {
    if (frame_count < 5) {
      LOG("Frame %d: run()", frame_count);
    }
    emu->run();

    if (frame_count < 5) {
      LOG("Frame %d: draw_screen()", frame_count);
    }
    emu->draw_screen();

    if (frame_count < 5) {
      LOG("Frame %d: completed", frame_count);
    }
    frame_count++;
  }

  LOG("Main loop exited after %d frames", frame_count);

#ifdef USE_STATE
  if (!cli.any) {
    emu->save_resume_state();
  }
#endif

  if (cli.no_config) {
    LOG("-noconfig: not saving config");
  } else {
    LOG("Saving config...");
    restore_overrides();
    save_config(create_local_path(_T("BubiC-8801MA.ini")));
    LOG("Config saved");
  }

  LOG("Deleting EMU...");
  delete emu;
  LOG("EMU deleted");

  LOG("=== BubiC-8801MA exiting normally ===");
  return 0;
}
