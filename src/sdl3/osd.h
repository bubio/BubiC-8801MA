/*
    SDL3 OSD Implementation for BubiC-8801MA
*/

#ifndef _SDL3_OSD_H_
#define _SDL3_OSD_H_

#include "../common.h"
#include "../vm/vm.h"
#include <SDL3/SDL.h>
#include "recorder.h"
#include <string>
#include <mutex>
#include <thread>
#include <deque>
#include <vector>
#include <atomic>

// config.filter_type (same values as the original win32 osd.h)
#define SCREEN_FILTER_NONE	0
#define SCREEN_FILTER_RGB	1

struct ImGuiContext;

// SDL3 specific definitions
#define OSD_CONSOLE_BLUE 1
#define OSD_CONSOLE_GREEN 2
#define OSD_CONSOLE_RED 4
#define OSD_CONSOLE_INTENSITY 8
#ifndef VK_ESCAPE
#define VK_ESCAPE 0x1B
#define VK_LSHIFT 0xA0
#define VK_RSHIFT 0xA1
#endif

typedef struct bitmap_s {
  bool initialized() { return texture != NULL; }
  int width, height;
  // SDL3 dependent
  SDL_Texture *texture;
  uint32_t *pixels;
  int pitch;
} bitmap_t;

// Dummy font/pen structs for now if printer is not used
typedef struct font_s {
  bool initialized() { return false; }
} font_t;

typedef struct pen_s {
  bool initialized() { return false; }
} pen_t;

// A UTF-8 path made absolute against the current directory
std::string absolute_utf8_path(const std::string &utf8);
// By extension, as drag & drop sorts files
bool is_tape_file(const std::string &path);
#ifdef USE_COMPACT_DISC
bool is_cd_file(const std::string &path);
#endif

class OSD {
private:
  int lock_count;
  bool terminated;
  std::thread::id main_thread_id;

  // Console
  void initialize_console();
  void release_console();

  // Input
  void initialize_input();
  void release_input();
  uint8_t key_status[256];
  // Which vks the physical keyboard and the gamepad each hold. key_status is
  // what the VM polls, so a key held by both stays down there until neither
  // holds it.
  bool key_physical_held[256];
  bool joykey_held[256];
  // The vk each held physical key went down as, by scancode; 0 if none.
  uint8_t key_pressed_vk[SDL_SCANCODE_COUNT];
  // Whether each vk's currently-held key press is being routed through
  // EMU's romaji-to-kana engine, decided once on the initial key-down and
  // reused for its repeat/key-up events so a mid-hold toggle of
  // config.romaji_to_kana can't split one physical press across both paths.
  bool key_romaji_active[256];
  uint32_t joy_status[4];
  // Joystick-to-Key: a connected gamepad's D-pad, both sticks, and buttons
  // 0-3 are translated into fixed keyboard key presses. There is no
  // configuration for this -- the mapping is not user-editable, except that
  // the D-pad follows the existing "cursor keys to numpad" host setting
  // (config.cursor_as_numpad) the same way the real keyboard's cursor keys
  // do. The left stick is always the numeric keypad and the right stick is
  // always the arrow keys, regardless of that setting.
  void joykey_apply(int vk, bool pressed, bool block_vm_keydown);
  void joykey_update_direction(bool block_vm_keydown);
  uint8_t joykey_hat_dir;    // D-pad; bit0 up, bit1 down, bit2 left, bit3 right
  uint8_t joykey_lstick_dir; // Left stick; same bit layout, always numpad
  uint8_t joykey_rstick_dir; // Right stick; same bit layout, follows cursor_as_numpad
  bool joykey_btn[4];
  int32_t mouse_status[8];
  double mouse_remainder_x;
  double mouse_remainder_y;
  bool mouse_enabled;
  bool key_shift_pressed, key_shift_released;
  bool key_caps_locked;

  // Screen
  void initialize_screen();
  void release_screen();

  SDL_Window *window;
  SDL_Renderer *renderer;
  SDL_Texture *screen_texture;
  scrntype_t *vm_screen_buffer;
  int vm_screen_width, vm_screen_height;
  int window_width, window_height;
  SDL_FRect vm_screen_rect;
  bool vm_screen_rect_valid;
  // RGB filter output, sized to the VM screen times the filter scale.
  SDL_Texture *filter_texture;
  std::vector<scrntype_t> filter_buffer;
  int filter_width, filter_height;
  SDL_Texture *prepare_vm_screen_texture(float pixel_w, float pixel_h);
  SDL_Texture *mouse_icon_texture;

  // Sound
  void initialize_sound(int rate, int samples);
  void release_sound();
  SDL_AudioStream *audio_stream;
  int sound_rate;
  int sound_samples;
  float audio_speed_ratio;
  int audio_src_rate;
  int audio_dst_rate;
  int requested_audio_rate;
  int requested_audio_latency_ms;
  bool audio_paused_by_ui;

  SDL_Joystick *joystick;
  SDL_Mutex *vm_mutex;

  // ImGui
  void initialize_imgui();
  void release_imgui();
  void load_font();
  void draw_menu();
  bool draw_menu_contents();
  void start_paste();
  void stop_paste();
  void draw_status_bar();

  // FPS tracking
  uint64_t last_fps_tick;
  int frame_count;
  float current_fps;
  uint64_t last_emu_fps_tick;
  uint64_t last_emu_progress_tick;
  int emu_frames_accum;
  float emu_fps;
  bool show_menu;
  bool pending_memdump;
  std::string pending_memdump_dir;
  bool native_dialog_open;
  bool prev_native_dialog_open;
  bool imgui_initialized;
  uint64_t last_ui_interaction_tick;
  bool ui_interacting;
  uint32_t ui_interacting_reason;
  bool prev_ui_interacting;
  int applied_vsync_mode;
  int requested_window_w;
  int requested_window_h;
  // Set while a switch to fullscreen is pending, so the intermediate moves
  // of the transition aren't remembered as the windowed position.
  bool window_pos_tracking_suspended;
  bool window_position_supported() const;
  bool is_window_position_on_screen(int x, int y, int w, int h) const;
  void remember_window_position();
  void select_save_file(int drive, int type);
  void select_file(int drive);
  void process_pending_insert();
  void process_pending_dd();
  void process_pending_save();
  void select_tape_file(bool play);
  void process_pending_tape();
  void select_cd_file();
  void process_pending_cd();
  std::string pending_cd_path;
  int pending_blank_type;
  int pending_drive;
  std::string pending_insert_path;
  std::string pending_dd_path;
  std::string pending_save_path;
  std::string pending_tape_path;
  bool pending_tape_play;
  std::string pending_screenshot_path;
  std::mutex screenshot_mutex;
  void show_screenshot_dialog();
  void process_pending_screenshot();
  // 録音・録画
  WavWriter sound_rec;
  VideoRecorder video_rec;
  int record_video_fps = 60;
  bool video_error_shown = false;
  bool ffmpeg_checked = false;
  std::string ffmpeg_exe; // 空なら見つからなかった
  std::string pending_record_sound_path;
  std::string pending_record_video_path;
  std::mutex record_mutex;
  std::string default_capture_path(const char *ext, SDL_Folder folder = SDL_FOLDER_HOME);
  void ensure_ffmpeg_checked();
  void process_pending_record();
  void update_recording_state();
  void record_audio_block(const uint16_t *buffer, int frames);
  void record_video_frame();
  // Save/Load state dialog
  bool show_state_dialog;
  int state_dialog_selected;
  SDL_Texture *state_thumb_tex[10];
  int state_thumb_w[10];
  int state_thumb_h[10];
  void open_state_dialog();
  void close_state_dialog();
  void draw_state_dialog();
  void refresh_state_thumbnails();
  void release_state_thumbnails();
  void save_state_thumbnail_for_slot(int slot);
  std::string thumbnail_path_for_state(const _TCHAR *state_path);
  // About dialog
  bool show_about_dialog;
  void open_about_dialog();
  void close_about_dialog();
  void draw_about_dialog();

  // Debugger console (Debug Main CPU / Debug Sub CPU). This is rendered in
  // its own real OS window (own SDL_Window/SDL_Renderer/ImGui context),
  // separate from the main emulator window, so it can be moved/alt-tabbed
  // independently.
  //
  // write_console()/write_console_char()/open_console()/close_console() are
  // called from the debugger's own background thread (see
  // EMU::open_debugger, src/debugger.cpp). SDL/ImGui window and context
  // creation is not safe to do off the main thread, so those calls only
  // record a request (debugger_window_state) and return immediately;
  // process_debugger_window_requests(), called once per frame from the main
  // thread, does the actual SDL_CreateWindow/DestroyWindow and ImGui
  // CreateContext/DestroyContext work. All other shared state is guarded by
  // debugger_console_mutex.
  struct DebuggerConsoleLine {
    std::string text;
    unsigned short attr;
  };
  enum class DebuggerWindowState { Closed, PendingOpen, Open, PendingClose };
  std::atomic<DebuggerWindowState> debugger_window_state;
  std::mutex debugger_window_request_mutex;
  std::string debugger_window_pending_title;
  SDL_Window *debugger_window;
  SDL_Renderer *debugger_renderer;
  ImGuiContext *debugger_imgui_ctx;
  std::atomic<bool> debugger_console_escape_down;

  std::mutex debugger_console_mutex;
  std::vector<DebuggerConsoleLine> debugger_console_lines;
  std::string debugger_console_pending_line;
  unsigned short debugger_console_cur_attr;
  std::deque<char> debugger_console_input_queue;
  // Touched from both the debugger background thread (write_console(),
  // open_console()) and the main thread (draw_debugger_window()) without a
  // shared lock at every call site -- atomic rather than plain bool.
  std::atomic<bool> debugger_console_scroll_to_bottom;
  void process_debugger_window_requests();
  void destroy_debugger_window_now();
  void draw_debugger_window();
  void push_debugger_console_input(char c);

  _TCHAR fd1_path[_MAX_PATH];
  _TCHAR fd2_path[_MAX_PATH];
  void clear_all_pressed_keys();
  void clear_mouse_state();
  void initialize_mouse_icon();
  void release_mouse_icon();

public:
  OSD();
  ~OSD();

  VM_TEMPLATE *vm;
  class EMU *emu;

  void initialize(int rate, int samples);
  void release();
  void power_off();
  void suspend();
  void restore();
  void lock_vm();
  void unlock_vm();
  bool is_vm_locked() { return lock_count != 0; }
  bool is_terminated() const { return terminated; }
  bool is_ui_interacting() const { return ui_interacting; }
  uint32_t get_ui_interacting_reason() const { return ui_interacting_reason; }
  enum UiInteractingReason : uint32_t {
    UI_REASON_NONE = 0,
    UI_REASON_MENU_TREE = 1u << 0,
    UI_REASON_FILE_BROWSER = 1u << 1,
    UI_REASON_SAVE_BROWSER = 1u << 2,
    UI_REASON_NATIVE_DIALOG = 1u << 3,
  };
  void force_unlock_vm() {}
  void sleep(uint32_t ms);

  // Console (Debug Main CPU / Debug Sub CPU support)
  void open_message_box(const _TCHAR *text);
  void show_resume_failed_message();
  // Media given on the command line, inserted as the UI would.
  // insert_floppy_disk returns the images in the file (1 unless D88), 0 if
  // the file could not be opened, or -(images) if bank is out of range.
  int insert_floppy_disk(int drv, const std::string &full_path, int bank);
  void insert_tape(const std::string &full_path, bool play);
  bool insert_cd(const std::string &full_path);
  // false when the file is missing or could not be loaded
  bool load_state_file(const std::string &full_path);
  void request_fullscreen(bool enable);
  void open_console(int width, int height, const char *title);
  void close_console();
  void write_console(const char *buffer, unsigned int length);
  void write_console_char(const char *buffer, unsigned int length);
  void set_console_text_attribute(unsigned short attr);
  unsigned int get_console_code_page();
  int read_console_input(char *buffer, unsigned int length);
  bool is_console_closed();
  void close_debugger_console();
  void get_console_cursor_position(int *x, int *y) {
    if (x)
      *x = 0;
    if (y)
      *y = 0;
  }
  void set_console_cursor_position(int x, int y) {}
  void write_console_wchar(const wchar_t *buffer, unsigned int length) {}
  bool is_console_key_pressed(int vk) {
    // The debugger console is its own OS window (see debugger_window
    // below); Escape typed there never reaches key_status (the main
    // window's emulated-keyboard state), so it's tracked separately.
    if (vk == VK_ESCAPE)
      return debugger_console_escape_down.load();
    return (vk > 0 && vk < 256) && (key_status[vk] & 0x80) != 0;
  }
  // ... add more if needed

  // Input
  void update_input();
  void key_down(int code, bool extended, bool repeat);
  void key_up(int code, bool extended);
  uint8_t *get_key_buffer() { return key_status; }
  void key_lost_focus() {}
  void enable_mouse();
  void disable_mouse();
  void toggle_mouse();
  bool is_mouse_enabled() { return mouse_enabled; }
  void consume_mouse_delta(int32_t &dx, int32_t &dy);
  int32_t *get_mouse_buffer() { return mouse_status; }
  uint32_t *get_joy_buffer() { return joy_status; }
  // Native key simulation
  void key_down_native(int vk, bool extended);
  void key_up_native(int vk);
  bool now_auto_key = false;

  // Screen
  int draw_screen();
  void set_vm_screen_size(int screen_width, int screen_height, int window_width,
                          int window_height, int window_width_aspect,
                          int window_height_aspect);
  void set_host_window_size(int width, int height, bool window_mode);
  void set_vm_screen_lines(int lines);
  void update_window_scale();
  // Getters
  double get_window_mode_power(int mode) { return 1.0; } // Stub
  int get_window_mode_width(int mode) { return 640; }    // Stub
  int get_window_mode_height(int mode) { return 400; }   // Stub

  int get_vm_window_width() { return window_width; }
  int get_vm_window_height() { return window_height; }
  int get_vm_window_width_aspect() { return window_width; }
  int get_vm_window_height_aspect() { return window_height; }

  // Sound
  void update_sound(int *extra_frames);
  void add_extra_frames(int frames);
  void stop_sound();
  bool reconfigure_sound(int rate, int samples);
  int get_audio_source_rate() const { return audio_src_rate; }
  int get_audio_device_rate() const { return audio_dst_rate; }
  void mute_sound() {}
  // 録音（WAV）。start は保存ダイアログを開く
  void start_record_sound();
  void stop_record_sound();
  void restart_record_sound() {} // リセットなどでも続けて録る
  bool now_record_sound = false;

  // Debugger synchronization. process_waiting_in_debugger() is called
  // repeatedly from the MAIN thread while a debugged CPU is suspended at a
  // breakpoint (Z80::run_one_opecode()'s wait loop, via EMU::
  // process_waiting_in_debugger() -- see src/vm/z80.cpp / src/debugger.cpp).
  // It must keep pumping events and redrawing so the app (including this
  // debugger console window itself) stays responsive instead of freezing
  // until the breakpoint is released.
  void start_waiting_in_debugger() {}
  void finish_waiting_in_debugger() {}
  void process_waiting_in_debugger();

  // 録画（要 ffmpeg）。start は保存ダイアログを開く。fps == -1 は前回の fps
  bool now_record_video = false;
  bool start_record_video(int fps);
  void stop_record_video();
  void restart_record_video() {} // リセットなどでも続けて録る
  void capture_screen() {}
  scrntype_t *get_vm_screen_buffer(int y) {
    if (vm_screen_buffer && y >= 0 && y < vm_screen_height) {
      return vm_screen_buffer + y * vm_screen_width;
    }
    return NULL;
  }
  bool screen_skip_line;

  // Printer (Stub)
  void create_bitmap(bitmap_t *bitmap, int width, int height) {}
  void release_bitmap(bitmap_t *bitmap) {}
  void create_font(font_t *font, const _TCHAR *family, int width, int height,
                   int rotate, bool bold, bool italic) {}
  void release_font(font_t *font) {}
  void create_pen(pen_t *pen, int width, uint8_t r, uint8_t g, uint8_t b) {}
  void release_pen(pen_t *pen) {}
  void clear_bitmap(bitmap_t *bitmap, uint8_t r, uint8_t g, uint8_t b) {}
  int get_text_width(bitmap_t *bitmap, font_t *font, const char *text) {
    return 0;
  }
  void draw_text_to_bitmap(bitmap_t *bitmap, font_t *font, int x, int y,
                           const char *text, uint8_t r, uint8_t g, uint8_t b) {}
  void draw_line_to_bitmap(bitmap_t *bitmap, pen_t *pen, int sx, int sy, int ex,
                           int ey) {}
  void draw_rectangle_to_bitmap(bitmap_t *bitmap, int x, int y, int width,
                                int height, uint8_t r, uint8_t g, uint8_t b) {}
  void draw_point_to_bitmap(bitmap_t *bitmap, int x, int y, uint8_t r,
                            uint8_t g, uint8_t b) {}
  void stretch_bitmap(bitmap_t *dest, int dest_x, int dest_y, int dest_width,
                      int dest_height, bitmap_t *source, int source_x,
                      int source_y, int source_width, int source_height) {}
  void write_bitmap_to_file(bitmap_t *bitmap, const char *path) {}

  // SDL specifics
  void handle_event(const SDL_Event &event, bool block_vm_keydown);
  void set_audio_pause_for_ui(bool pause);
};

#endif
