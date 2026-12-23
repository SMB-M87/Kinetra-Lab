#pragma once
#include "capture/walkthrough/canvas.h"

#include <filesystem>

namespace capture {
class ClipRecorder {
  public:
    ClipRecorder(std::filesystem::path directory, int keep_every, int frames_per_second);
    ClipRecorder(const ClipRecorder &) = delete;
    ClipRecorder &operator=(const ClipRecorder &) = delete;

    void start();
    void stop() { recording_ = false; }
    bool recording() const { return recording_; }
    void record(const Canvas &frame);
    int written() const { return written_; }

  private:
    std::filesystem::path directory_;
    int keep_every_;
    bool recording_{};
    int seen_{};
    int written_{};
};
}
