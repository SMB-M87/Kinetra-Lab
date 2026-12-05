#pragma once

#include <cstdint>
#include <ostream>
#include <span>
#include <vector>

namespace evo::film {

/// Writes an animated GIF, frame by frame, to a stream the caller owns.
///
/// Every frame gets a color table of its own, 255 colors, and each pixel the nearest of
/// them: all of the frame's colors when they fit, otherwise the ones it uses most and, for
/// the rest of the table, colors spread over the others. A pixel that shows the same color
/// as in the frame before is written as transparent, so a still background costs almost
/// nothing. A frame of at most 255 colors whose colors differ in their upper five bits per
/// channel comes back exactly. The same frames give the same file. The file loops forever.
/// Not copyable; the stream must outlive the writer.
class GifWriter {
  public:
    /// Starts a GIF of `width` by `height` pixels, each 1 to 65535, whose frames each show
    /// for `delay_hundredths` hundredths of a second, 1 to 65535. Writes the header. Throws
    /// std::invalid_argument for a value outside those ranges.
    GifWriter(std::ostream &out, int width, int height, int delay_hundredths);
    GifWriter(const GifWriter &) = delete;
    GifWriter &operator=(const GifWriter &) = delete;

    /// Appends a frame: `rgba` holds `width * height * 4` bytes, rows from the top left, four
    /// bytes per pixel; alpha is ignored. Throws std::invalid_argument for another size and
    /// std::logic_error after finish().
    void frame(std::span<const std::uint8_t> rgba);
    /// Writes the trailer; the file is complete then. A second call does nothing.
    void finish();
    /// Frames written so far.
    std::size_t frames() const { return frames_; }

  private:
    std::ostream &out_;
    int width_, height_, delay_;
    std::size_t frames_{};
    bool finished_{};
    /// What the file shows after the last frame: one packed color (red, green, blue) per pixel.
    std::vector<std::uint32_t> canvas_;
};

/// `rgba`, an image of `width` by `height` pixels, made `factor` times smaller on both axes:
/// each pixel of the result is the mean of a `factor` by `factor` block, and the columns and
/// rows that fill no whole block are dropped. `width` and `height` of the result are the
/// source's divided by `factor`, rounded down. Throws std::invalid_argument for a factor
/// below one, a size below `factor` or a byte count other than `width * height * 4`.
std::vector<std::uint8_t> shrunk(std::span<const std::uint8_t> rgba, int width, int height, int factor);

} // namespace evo::film
