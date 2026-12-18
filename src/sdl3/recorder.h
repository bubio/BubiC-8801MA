// 録画: VM 画面の生フレームを外部の ffmpeg の stdin に流して H.264 にし、
// 音声は WAV に書いておき、停止時に ffmpeg で MP4 にまとめる。
// 映像は「VM が生成した音声サンプル数」を基準に複製・間引きして同期する。
// 詳細は docs/dev/RecordingPlan.md。
#ifndef BUBIC_RECORDER_H
#define BUBIC_RECORDER_H

#include "wav_writer.h"

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

struct SDL_Process;

// ffmpeg を探す。configured が空でなければそれだけを試す。
// 見つからなければ空文字列を返す。
std::string find_ffmpeg(const std::string &configured);

class VideoRecorder {
public:
  enum class State { Idle, Recording, Finalizing, Error };

  VideoRecorder() = default;
  ~VideoRecorder();
  VideoRecorder(const VideoRecorder &) = delete;
  VideoRecorder &operator=(const VideoRecorder &) = delete;

  // 以下は main スレッドから呼ぶ
  bool start(const std::string &out_path, const std::string &ffmpeg_path,
             int width, int height, int fps, int sound_rate);
  void push_audio(const int16_t *samples, int frames);
  // pending_audio: EVENT 内で mix 済みだがまだ取り出していないサンプル数
  void push_video_if_due(const uint32_t *buf, int64_t pending_audio);
  // 終了処理をバックグラウンドで始める（待たない）
  void stop();
  // 終了処理が終わるまで待つ
  void wait();
  // 録画中に ffmpeg が異常終了したら一度だけ true を返す
  bool take_failure();

  State state() const { return st.load(); }
  bool is_recording() const { return state() == State::Recording; }
  bool is_finalizing() const { return state() == State::Finalizing; }
  std::string error_message();
  int width() const { return frame_w; }
  int height() const { return frame_h; }
  int sound_rate() const { return rate; }

private:
  struct Frame {
    std::vector<uint32_t> pixels;
    int64_t repeat = 0;
  };

  void worker_main();
  bool write_frame(const Frame &f);
  void set_error(const std::string &msg);
  void remove_part_files();

  SDL_Process *proc = nullptr;
  WavWriter wav;
  std::thread worker;

  std::mutex mtx;
  std::condition_variable cv_space; // キューに空きができた
  std::condition_variable cv_data;  // キューにフレームが入った / 停止要求
  std::deque<Frame> queue;
  std::vector<std::vector<uint32_t>> pool; // 使い終わったフレームの再利用
  bool stopping = false;
  std::atomic<bool> failed{false};
  bool failure_reported = false;
  std::atomic<State> st{State::Idle};
  std::string error_msg;

  std::string out_path, part_video, part_audio, ffmpeg;
  int frame_w = 0, frame_h = 0, fps = 0, rate = 0;
  int64_t audio_frames_written = 0;
  int64_t last_audio_pos = 0;
  int64_t video_frames_written = 0;
};

#endif
