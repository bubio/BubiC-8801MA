#include "recorder.h"

#include <SDL3/SDL.h>

#include <csignal>
#include <cstdio>
#include <cstring>

#if defined(_WIN32)
#include <windows.h>
#else
#include <poll.h>
#endif

// 書き込み待ちのキューの上限。640x400 なら約 1MB/フレーム。
static const size_t MAX_QUEUED_FRAMES = 30;
// ffmpeg がこの時間 stdin を読まなければ、止まったとみなす
static const uint64_t WRITE_STALL_TIMEOUT_MS = 10000;

static void log_rec(const char *fmt, const std::string &arg) {
  fprintf(stderr, "Recorder: ");
  fprintf(stderr, fmt, arg.c_str());
  fprintf(stderr, "\n");
  fflush(stderr);
}

static bool remove_utf8(const std::string &path) {
#if defined(_WIN32)
  int n = MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, NULL, 0);
  if (n <= 0) return false;
  std::wstring w(n, L'\0');
  MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, &w[0], n);
  return _wremove(w.c_str()) == 0;
#else
  return remove(path.c_str()) == 0;
#endif
}

static bool file_exists_utf8(const std::string &path) {
  FILE *fp = fopen_utf8(path, "rb");
  if (!fp) return false;
  fclose(fp);
  return true;
}

// 子プロセスを起動する。stdin は app_stdin なら書き込み用のパイプ、そうでなければ NULL。
// stdout は捨て、stderr はログ用に引き継ぐ。
static SDL_Process *spawn(const std::vector<std::string> &args, bool app_stdin,
                          bool quiet) {
  std::vector<const char *> argv;
  for (const auto &a : args) argv.push_back(a.c_str());
  argv.push_back(NULL);

  SDL_PropertiesID props = SDL_CreateProperties();
  if (!props) return NULL;
  SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ARGS_POINTER,
                         (void *)argv.data());
  SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDIN_NUMBER,
                        app_stdin ? SDL_PROCESS_STDIO_APP : SDL_PROCESS_STDIO_NULL);
  SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER,
                        SDL_PROCESS_STDIO_NULL);
  SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDERR_NUMBER,
                        quiet ? SDL_PROCESS_STDIO_NULL : SDL_PROCESS_STDIO_INHERITED);
  SDL_Process *p = SDL_CreateProcessWithProperties(props);
  SDL_DestroyProperties(props);
  return p;
}

// 子プロセスを起動して終了を待ち、終了コードを返す（起動に失敗したら -1）
static int run_and_wait(const std::vector<std::string> &args, bool quiet) {
  SDL_Process *p = spawn(args, false, quiet);
  if (!p) return -1;
  int code = -1;
  if (!SDL_WaitProcess(p, true, &code)) code = -1;
  SDL_DestroyProcess(p);
  return code;
}

static bool ffmpeg_works(const std::string &path) {
  return run_and_wait({path, "-hide_banner", "-version"}, true) == 0;
}

std::string find_ffmpeg(const std::string &configured) {
  if (!configured.empty()) {
    return ffmpeg_works(configured) ? configured : std::string();
  }

  std::vector<std::string> candidates;
#if defined(_WIN32)
  const char *exe_name = "ffmpeg.exe";
#else
  const char *exe_name = "ffmpeg";
#endif
  if (const char *base = SDL_GetBasePath()) {
    std::string p = std::string(base) + exe_name;
    if (file_exists_utf8(p)) candidates.push_back(p);
  }
  candidates.push_back(exe_name); // PATH から探す
#if defined(__APPLE__)
  // Finder から起動した .app はシェルの PATH を引き継がないので直接見る
  candidates.push_back("/opt/homebrew/bin/ffmpeg"); // Homebrew (Apple Silicon)
  candidates.push_back("/usr/local/bin/ffmpeg");    // Homebrew (Intel)
  candidates.push_back("/opt/local/bin/ffmpeg");    // MacPorts
#endif

  for (const auto &c : candidates) {
    if (ffmpeg_works(c)) {
      log_rec("ffmpeg found: %s", c);
      return c;
    }
  }
  log_rec("ffmpeg not found%s", "");
  return std::string();
}

VideoRecorder::~VideoRecorder() {
  if (is_recording()) stop();
  wait();
}

bool VideoRecorder::start(const std::string &out, const std::string &ffmpeg_path,
                          int width, int height, int fps_, int sound_rate) {
  if (is_recording() || is_finalizing()) return false;
  wait(); // 前回の終了処理のスレッドを片付ける
  if (width <= 0 || height <= 0 || fps_ <= 0 || sound_rate <= 0 ||
      ffmpeg_path.empty()) {
    return false;
  }

#if !defined(_WIN32)
  // ffmpeg が先に死んだとき、パイプへの書き込みでプロセスごと落ちないようにする
  signal(SIGPIPE, SIG_IGN);
#endif

  out_path = out;
  part_video = out + ".part.mp4";
  part_audio = out + ".part.wav";
  ffmpeg = ffmpeg_path;
  frame_w = width;
  frame_h = height;
  fps = fps_;
  rate = sound_rate;
  audio_frames_written = 0;
  last_audio_pos = 0;
  video_frames_written = 0;
  stopping = false;
  failed = false;
  failure_reported = false;
  {
    std::lock_guard<std::mutex> lock(mtx);
    error_msg.clear();
    queue.clear();
  }

  if (!wav.open(part_audio, rate)) {
    set_error("cannot create " + part_audio);
    return false;
  }

  char size[32], rate_s[16];
  snprintf(size, sizeof(size), "%dx%d", width, height);
  snprintf(rate_s, sizeof(rate_s), "%d", fps);
  // 2倍の nearest 拡大: yuv420p は色差を半分の解像度に落とすので、
  // 等倍だとドット絵の色境界がにじむ
  std::vector<std::string> args = {
      ffmpeg, "-hide_banner", "-loglevel", "error", "-y",
      "-f", "rawvideo", "-pix_fmt", "bgr0", "-s", size, "-framerate", rate_s,
      "-i", "-",
      "-vf", "scale=iw*2:ih*2:flags=neighbor",
      "-c:v", "libx264", "-preset", "veryfast", "-crf", "18",
      "-pix_fmt", "yuv420p", "-f", "mp4", part_video};
  proc = spawn(args, true, false);
  if (!proc) {
    std::string err = SDL_GetError();
    wav.close();
    remove_utf8(part_audio);
    set_error("cannot start ffmpeg: " + err);
    return false;
  }

  st = State::Recording;
  worker = std::thread(&VideoRecorder::worker_main, this);
  log_rec("recording started: %s", out_path);
  return true;
}

void VideoRecorder::push_audio(const int16_t *samples, int frames) {
  if (!is_recording() || frames <= 0) return;
  if (wav.would_overflow(frames)) {
    // 一時 WAV が 4GB に達した: ここまでを MP4 にして正常に終える
    log_rec("temporary WAV reached 4GB; stopping: %s", out_path);
    stop();
    return;
  }
  if (!wav.write(samples, frames)) {
    set_error("cannot write " + part_audio);
    {
      std::lock_guard<std::mutex> lock(mtx);
      failed = true;
    }
    cv_data.notify_all();
    return;
  }
  audio_frames_written += frames;
}

void VideoRecorder::push_video_if_due(const uint32_t *buf, int64_t pending_audio) {
  if (!is_recording() || !buf || failed) return;

  int64_t audio_pos = audio_frames_written + (pending_audio > 0 ? pending_audio : 0);
  // create_sound() の直後などで後戻りしないようにする
  if (audio_pos < last_audio_pos) audio_pos = last_audio_pos;
  last_audio_pos = audio_pos;

  int64_t expected = expected_video_frames(audio_pos, fps, rate);
  int64_t due = expected - video_frames_written;
  if (due <= 0) return; // 進みすぎ: 間引く

  const size_t pixels = (size_t)frame_w * (size_t)frame_h;
  std::unique_lock<std::mutex> lock(mtx);
  // キューが満杯なら待つ。フレームは落とさない（同期を崩さないため）
  cv_space.wait(lock, [&] { return queue.size() < MAX_QUEUED_FRAMES || failed; });
  if (failed) return;

  Frame f;
  if (!pool.empty()) {
    f.pixels = std::move(pool.back());
    pool.pop_back();
  }
  f.pixels.resize(pixels);
  memcpy(f.pixels.data(), buf, pixels * sizeof(uint32_t));
  f.repeat = due; // 遅れている分は同じフレームを複製する
  queue.push_back(std::move(f));
  video_frames_written = expected;
  lock.unlock();
  cv_data.notify_one();
}

bool VideoRecorder::write_frame(const Frame &f) {
  SDL_IOStream *io = SDL_GetProcessInput(proc);
  if (!io) return false;
  const uint8_t *data = reinterpret_cast<const uint8_t *>(f.pixels.data());
  const size_t len = f.pixels.size() * sizeof(uint32_t);
#if !defined(_WIN32)
  // パイプの空き待ちに使う。SDL はこの fd を O_NONBLOCK にしている
  const int fd = (int)SDL_GetNumberProperty(
      SDL_GetIOProperties(io), SDL_PROP_IOSTREAM_FILE_DESCRIPTOR_NUMBER, -1);
#endif
  for (int64_t r = 0; r < f.repeat; r++) {
    size_t off = 0;
    uint64_t last_progress = SDL_GetTicks();
    while (off < len) {
      // パイプはノンブロッキングなので、要求より少ないバイト数で返ることがある
      size_t n = SDL_WriteIO(io, data + off, len - off);
      off += n;
      if (off >= len) break;
      if (n > 0) {
        last_progress = SDL_GetTicks();
      } else if (SDL_GetTicks() - last_progress > WRITE_STALL_TIMEOUT_MS) {
        return false; // ffmpeg は生きているが読まない（ディスク満杯など）
      }
      SDL_IOStatus s = SDL_GetIOStatus(io);
      if (s == SDL_IO_STATUS_ERROR || s == SDL_IO_STATUS_EOF ||
          s == SDL_IO_STATUS_READONLY) {
        return false;
      }
      if (n == 0) {
        // ffmpeg が終了していたら待ち続けない
        int code = 0;
        if (SDL_WaitProcess(proc, false, &code)) return false;
        // パイプ（macOS は 16〜64KB）は 1 フレーム（約 1MB）より小さいので、
        // 1 フレームで何十回も空き待ちになる。SDL_Delay(1) で待つと 1 回ごとに
        // 1ms 以上眠り、書き込みが 60fps に追いつかずエミュレータまで遅くなる。
        // 空いたらすぐ起きられるよう poll で待つ
#if !defined(_WIN32)
        if (fd >= 0) {
          struct pollfd pfd = {fd, POLLOUT, 0};
          poll(&pfd, 1, 100);
          continue;
        }
#endif
        SDL_Delay(1);
      }
    }
  }
  return true;
}

void VideoRecorder::worker_main() {
  bool write_ok = true;
  for (;;) {
    Frame f;
    {
      std::unique_lock<std::mutex> lock(mtx);
      cv_data.wait(lock, [&] { return !queue.empty() || stopping || failed; });
      if (failed) break;
      if (queue.empty()) break; // stopping で、書くものが残っていない
      f = std::move(queue.front());
      queue.pop_front();
    }
    cv_space.notify_one();
    if (!write_frame(f)) {
      write_ok = false;
      break;
    }
    std::lock_guard<std::mutex> lock(mtx);
    pool.push_back(std::move(f.pixels));
  }

  if (!write_ok) {
    set_error("ffmpeg stopped while recording");
    {
      std::lock_guard<std::mutex> lock(mtx);
      failed = true;
    }
    cv_space.notify_all();
  }

  // stdin を閉じて EOF を通知し、ffmpeg の終了を待つ
  SDL_CloseIO(SDL_GetProcessInput(proc));
  int code = -1;
  if (failed) {
    // 止まった ffmpeg を待ち続けないよう、強制終了する
    SDL_KillProcess(proc, true);
  }
  if (!SDL_WaitProcess(proc, true, &code)) code = -1;
  SDL_DestroyProcess(proc);
  proc = nullptr;
  {
    std::lock_guard<std::mutex> lock(mtx);
    queue.clear();
    pool.clear();
  }

  if (failed) {
    // 途中までの一時ファイルは MP4 にできないので消す
    remove_part_files();
    st = State::Error;
    return;
  }
  if (code != 0) {
    set_error("ffmpeg exited with code " + std::to_string(code) +
              " while encoding video");
    remove_part_files();
    st = State::Error;
    return;
  }
  if (video_frames_written == 0 || audio_frames_written == 0) {
    // 何も録れていない
    remove_part_files();
    st = State::Idle;
    return;
  }

  // 映像と音声を MP4 にまとめる。内蔵の aac は 55467Hz などの非標準レートを
  // 受け付けないので 48000Hz に変換する
  std::vector<std::string> mux = {
      ffmpeg, "-hide_banner", "-loglevel", "error", "-y",
      "-i", part_video, "-i", part_audio,
      "-c:v", "copy", "-c:a", "aac", "-ar", "48000", "-b:a", "192k",
      "-shortest", "-movflags", "+faststart", "-f", "mp4", out_path};
  code = run_and_wait(mux, false);
  if (code != 0) {
    set_error("ffmpeg failed to mux (code " + std::to_string(code) +
              "). Temporary files were kept: " + part_video + ", " + part_audio);
    st = State::Error;
    return;
  }
  remove_part_files();
  log_rec("recording saved: %s", out_path);
  st = State::Idle;
}

void VideoRecorder::stop() {
  if (!is_recording()) return;
  // WAV は main スレッドで書いているので、ここで閉じる
  wav.close();
  {
    std::lock_guard<std::mutex> lock(mtx);
    stopping = true;
  }
  st = State::Finalizing;
  cv_data.notify_all();
  cv_space.notify_all();
}

void VideoRecorder::wait() {
  if (worker.joinable()) worker.join();
  if (wav.is_open()) wav.close();
}

bool VideoRecorder::take_failure() {
  if (!failed || failure_reported) return false;
  if (st.load() == State::Recording) {
    // push_audio で書き込みに失敗した場合など、worker がまだ止まっていない
    cv_data.notify_all();
  }
  failure_reported = true;
  wav.close();
  return true;
}

std::string VideoRecorder::error_message() {
  std::lock_guard<std::mutex> lock(mtx);
  return error_msg;
}

void VideoRecorder::set_error(const std::string &msg) {
  {
    std::lock_guard<std::mutex> lock(mtx);
    error_msg = msg;
  }
  log_rec("%s", msg);
}

void VideoRecorder::remove_part_files() {
  remove_utf8(part_video);
  remove_utf8(part_audio);
}
