#pragma once

#include <cstdint>
#include <ostream>
#include <span>
#include <vector>

namespace evo::film {

class GifWriter {
  public:
    GifWriter(std::ostream &out, int width, int height, int delay_hundredths);
    GifWriter(const GifWriter &) = delete;
    GifWriter &operator=(const GifWriter &) = delete;

    void frame(std::span<const std::uint8_t> rgba);
    void finish();
    std::size_t frames() const { return frames_; }

  private:
    std::ostream &out_;
    int width_, height_, delay_;
    std::size_t frames_{};
    bool finished_{};
    std::vector<std::uint32_t> canvas_;
};

std::vector<std::uint8_t> shrunk(std::span<const std::uint8_t> rgba, int width, int height, int factor);

}
