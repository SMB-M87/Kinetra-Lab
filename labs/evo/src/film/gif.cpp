#include "evo/film/gif.h"

#include <algorithm>
#include <array>
#include <stdexcept>
#include <utility>

namespace evo::film {
namespace {
/// Colors of a frame's table besides the transparent one, and the transparent index.
constexpr std::size_t palette_colors = 255;
constexpr std::uint8_t transparent = 255;
/// A color's bin: the upper five bits of each channel.
constexpr std::size_t bins = 32768;
/// LZW with eight-bit symbols: the clear code, the end code and the first free code.
constexpr int symbol_bits = 8, clear_code = 256, end_code = 257, first_code = 258, most_codes = 4096;

std::size_t bin_of(std::uint32_t color) {
    return ((color >> 19) & 31) << 10 | ((color >> 11) & 31) << 5 | ((color >> 3) & 31);
}

void put16(std::ostream &out, int value) {
    out.put(static_cast<char>(value & 0xff));
    out.put(static_cast<char>((value >> 8) & 0xff));
}

/// Packs LZW codes into GIF's sub-blocks of at most 255 bytes, lowest bit first.
class CodeStream {
  public:
    explicit CodeStream(std::ostream &out) : out_(out) {}
    void put(int code, int width) {
        bits_ |= static_cast<std::uint32_t>(code) << count_;
        count_ += width;
        while (count_ >= 8) {
            block_[size_++] = static_cast<char>(bits_ & 0xff);
            bits_ >>= 8;
            count_ -= 8;
            if (size_ == block_.size())
                flush();
        }
    }
    void finish() {
        if (count_ > 0)
            block_[size_++] = static_cast<char>(bits_ & 0xff);
        flush();
        out_.put(0);
    }

  private:
    void flush() {
        if (size_ == 0)
            return;
        out_.put(static_cast<char>(size_));
        out_.write(block_.data(), static_cast<std::streamsize>(size_));
        size_ = 0;
    }
    std::ostream &out_;
    std::uint32_t bits_{};
    int count_{};
    std::array<char, 255> block_{};
    std::size_t size_{};
};

/// Writes `indices` as GIF's LZW data: the code size, the packed codes and the terminator.
void write_lzw(std::ostream &out, std::span<const std::uint8_t> indices) {
    out.put(static_cast<char>(symbol_bits));
    CodeStream codes(out);
    // The dictionary as a table: per code and next symbol, the code of the longer string.
    std::vector<std::int16_t> next(static_cast<std::size_t>(most_codes) * 256, -1);
    int width = symbol_bits + 1, free_code = first_code;
    codes.put(clear_code, width);
    int current = -1;
    for (const auto symbol : indices) {
        if (current < 0) {
            current = symbol;
            continue;
        }
        auto &entry = next[static_cast<std::size_t>(current) * 256 + symbol];
        if (entry >= 0) {
            current = entry;
            continue;
        }
        codes.put(current, width);
        if (free_code < most_codes) {
            entry = static_cast<std::int16_t>(free_code++);
            // A decoder widens its codes one code later than the table grows.
            if (free_code > (1 << width) && width < 12)
                ++width;
        } else {
            codes.put(clear_code, width);
            std::fill(next.begin(), next.end(), std::int16_t{-1});
            width = symbol_bits + 1;
            free_code = first_code;
        }
        current = symbol;
    }
    if (current >= 0)
        codes.put(current, width);
    codes.put(end_code, width);
    codes.finish();
}
} // namespace

GifWriter::GifWriter(std::ostream &out, int width, int height, int delay_hundredths)
    : out_(out), width_(width), height_(height), delay_(delay_hundredths) {
    const auto valid = [](int value) { return value >= 1 && value <= 65535; };
    if (!valid(width) || !valid(height) || !valid(delay_hundredths))
        throw std::invalid_argument("A GIF needs a size and a delay from 1 to 65535");
    out_.write("GIF89a", 6);
    put16(out_, width_);
    put16(out_, height_);
    // No global color table; background index and aspect ratio unused.
    out_.put(0x70);
    out_.put(0);
    out_.put(0);
    // The Netscape extension: loop forever.
    out_.write("\x21\xff\x0bNETSCAPE2.0\x03\x01", 16);
    put16(out_, 0);
    out_.put(0);
}

void GifWriter::frame(std::span<const std::uint8_t> rgba) {
    if (finished_)
        throw std::logic_error("The GIF is finished");
    const auto pixels = static_cast<std::size_t>(width_) * static_cast<std::size_t>(height_);
    if (rgba.size() != pixels * 4)
        throw std::invalid_argument("A frame needs four bytes per pixel of the GIF");
    // The frame's colors by bin: how often each occurs, and the first color seen in it.
    std::vector<std::uint32_t> count(bins), sample(bins);
    std::vector<std::uint32_t> colors(pixels);
    for (std::size_t pixel = 0; pixel < pixels; ++pixel) {
        const auto color = static_cast<std::uint32_t>(rgba[pixel * 4]) << 16 |
                           static_cast<std::uint32_t>(rgba[pixel * 4 + 1]) << 8 | rgba[pixel * 4 + 2];
        colors[pixel] = color;
        const auto bin = bin_of(color);
        if (count[bin]++ == 0)
            sample[bin] = color;
    }
    std::vector<std::uint32_t> used;
    for (std::uint32_t bin = 0; bin < bins; ++bin)
        if (count[bin] > 0)
            used.push_back(bin);
    // The most frequent bins come first; ties go to the lower bin, so a frame always gives the
    // same file.
    std::stable_sort(used.begin(), used.end(),
                     [&](std::uint32_t a, std::uint32_t b) { return count[a] > count[b]; });
    if (used.size() > palette_colors) {
        // More colors than a table holds: the most frequent take half of it, and the other half
        // goes, one by one, to the color farthest from every color chosen so far, so that a rare
        // color still finds one near it.
        const auto gap = [&](std::uint32_t a, std::uint32_t b) {
            long sum = 0;
            for (const int shift : {16, 8, 0}) {
                const long channel = static_cast<long>((sample[a] >> shift) & 0xff) -
                                     static_cast<long>((sample[b] >> shift) & 0xff);
                sum += channel * channel;
            }
            return sum;
        };
        const std::size_t frequent = palette_colors / 2;
        std::vector<long> farthest(used.size());
        for (std::size_t candidate = frequent; candidate < used.size(); ++candidate) {
            farthest[candidate] = gap(used[candidate], used[0]);
            for (std::size_t chosen = 1; chosen < frequent; ++chosen)
                farthest[candidate] = std::min(farthest[candidate], gap(used[candidate], used[chosen]));
        }
        for (std::size_t chosen = frequent; chosen < palette_colors; ++chosen) {
            std::size_t pick = chosen;
            for (std::size_t candidate = chosen + 1; candidate < used.size(); ++candidate)
                if (farthest[candidate] > farthest[pick])
                    pick = candidate;
            std::swap(used[chosen], used[pick]);
            std::swap(farthest[chosen], farthest[pick]);
            for (std::size_t candidate = chosen + 1; candidate < used.size(); ++candidate)
                farthest[candidate] = std::min(farthest[candidate], gap(used[candidate], used[chosen]));
        }
        used.resize(palette_colors);
    }
    std::array<std::uint32_t, palette_colors> palette{};
    for (std::size_t entry = 0; entry < used.size(); ++entry)
        palette[entry] = sample[used[entry]];
    // Each bin's table entry: its own when it has one, otherwise the nearest, found once.
    std::vector<std::int16_t> entry_of(bins, -1);
    for (std::size_t entry = 0; entry < used.size(); ++entry)
        entry_of[used[entry]] = static_cast<std::int16_t>(entry);
    const auto nearest = [&](std::uint32_t color) {
        std::size_t best = 0;
        long best_distance = -1;
        for (std::size_t entry = 0; entry < used.size(); ++entry) {
            const long red =
                static_cast<long>((color >> 16) & 0xff) - static_cast<long>((palette[entry] >> 16) & 0xff);
            const long green =
                static_cast<long>((color >> 8) & 0xff) - static_cast<long>((palette[entry] >> 8) & 0xff);
            const long blue = static_cast<long>(color & 0xff) - static_cast<long>(palette[entry] & 0xff);
            const long distance = red * red + green * green + blue * blue;
            if (best_distance < 0 || distance < best_distance) {
                best = entry;
                best_distance = distance;
            }
        }
        return static_cast<std::int16_t>(best);
    };
    std::vector<std::uint8_t> indices(pixels);
    const bool first = frames_ == 0;
    if (first)
        canvas_.assign(pixels, 0);
    for (std::size_t pixel = 0; pixel < pixels; ++pixel) {
        auto &entry = entry_of[bin_of(colors[pixel])];
        if (entry < 0)
            entry = nearest(colors[pixel]);
        const auto shown = palette[static_cast<std::size_t>(entry)];
        if (!first && canvas_[pixel] == shown) {
            indices[pixel] = transparent;
        } else {
            indices[pixel] = static_cast<std::uint8_t>(entry);
            canvas_[pixel] = shown;
        }
    }
    // Graphic control: leave the frame in place, a delay, and the transparent index.
    out_.write("\x21\xf9\x04", 3);
    out_.put(first ? 0x04 : 0x05);
    put16(out_, delay_);
    out_.put(static_cast<char>(transparent));
    out_.put(0);
    // Image descriptor: the whole canvas, with a local table of 256 colors.
    out_.put(0x2c);
    put16(out_, 0);
    put16(out_, 0);
    put16(out_, width_);
    put16(out_, height_);
    out_.put(static_cast<char>(0x87));
    for (std::size_t entry = 0; entry < 256; ++entry) {
        const auto color = entry < palette_colors ? palette[entry] : 0;
        out_.put(static_cast<char>((color >> 16) & 0xff));
        out_.put(static_cast<char>((color >> 8) & 0xff));
        out_.put(static_cast<char>(color & 0xff));
    }
    write_lzw(out_, indices);
    ++frames_;
}

void GifWriter::finish() {
    if (std::exchange(finished_, true))
        return;
    out_.put(0x3b);
    out_.flush();
}

std::vector<std::uint8_t> shrunk(std::span<const std::uint8_t> rgba, int width, int height, int factor) {
    if (factor < 1 || width < factor || height < factor ||
        rgba.size() != static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4)
        throw std::invalid_argument("Invalid image or factor to shrink it by");
    const auto wide = static_cast<std::size_t>(width / factor),
               high = static_cast<std::size_t>(height / factor);
    const auto step = static_cast<std::size_t>(factor), block = step * step;
    std::vector<std::uint8_t> out(wide * high * 4);
    for (std::size_t y = 0; y < high; ++y)
        for (std::size_t x = 0; x < wide; ++x)
            for (std::size_t channel = 0; channel < 4; ++channel) {
                std::size_t sum = 0;
                for (std::size_t row = 0; row < step; ++row)
                    for (std::size_t column = 0; column < step; ++column)
                        sum += rgba[((y * step + row) * static_cast<std::size_t>(width) + x * step + column) *
                                        4 +
                                    channel];
                out[(y * wide + x) * 4 + channel] = static_cast<std::uint8_t>((sum + block / 2) / block);
            }
    return out;
}

} // namespace evo::film
