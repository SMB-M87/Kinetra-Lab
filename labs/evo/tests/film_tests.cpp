#include "evo/film/gif.h"

#include <doctest/doctest.h>

#include <cstdint>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
/// What a GIF shows, read back by a decoder written for this test, independent of the writer.
struct Decoded {
    int width{}, height{};
    std::vector<int> delays;
    bool loops{};
    /// Per frame the canvas after it: red, green, blue per pixel.
    std::vector<std::vector<std::uint8_t>> frames;
};

Decoded decode(const std::string &file) {
    std::size_t at = 0;
    const auto byte = [&] { return static_cast<std::uint8_t>(file.at(at++)); };
    const auto word = [&] {
        const int low = byte();
        return low | byte() << 8;
    };
    Decoded gif;
    REQUIRE(file.substr(0, 6) == "GIF89a");
    at = 6;
    gif.width = word();
    gif.height = word();
    REQUIRE((byte() & 0x80) == 0);
    at += 2;
    std::vector<std::uint8_t> canvas(static_cast<std::size_t>(gif.width * gif.height) * 3);
    int transparent = -1;
    for (;;) {
        const auto introducer = byte();
        if (introducer == 0x3b)
            break;
        if (introducer == 0x21) {
            const auto label = byte();
            if (label == 0xf9) {
                REQUIRE(byte() == 4);
                const auto flags = byte();
                gif.delays.push_back(word());
                const auto index = byte();
                transparent = (flags & 1) ? index : -1;
                REQUIRE(byte() == 0);
            } else {
                gif.loops |= label == 0xff;
                for (auto size = byte(); size != 0; size = byte())
                    at += size;
            }
            continue;
        }
        REQUIRE(introducer == 0x2c);
        REQUIRE(word() == 0);
        REQUIRE(word() == 0);
        REQUIRE(word() == gif.width);
        REQUIRE(word() == gif.height);
        REQUIRE(byte() == 0x87);
        const auto table = at;
        at += 768;
        const int symbol_bits = byte();
        std::vector<std::uint8_t> data;
        for (auto size = byte(); size != 0; size = byte())
            for (int i = 0; i < size; ++i)
                data.push_back(byte());
        // LZW: codes of growing width, lowest bit first.
        const int clear = 1 << symbol_bits, end = clear + 1;
        std::vector<std::vector<std::uint8_t>> strings;
        const auto reset = [&] {
            strings.assign(static_cast<std::size_t>(end) + 1, {});
            for (int symbol = 0; symbol < clear; ++symbol)
                strings[static_cast<std::size_t>(symbol)] = {static_cast<std::uint8_t>(symbol)};
        };
        reset();
        int width = symbol_bits + 1, previous = -1;
        std::uint32_t bits = 0;
        int count = 0;
        std::size_t read = 0;
        std::vector<std::uint8_t> indices;
        for (;;) {
            while (count < width) {
                bits |= static_cast<std::uint32_t>(data.at(read++)) << count;
                count += 8;
            }
            const int code = static_cast<int>(bits & ((1u << width) - 1));
            bits >>= width;
            count -= width;
            if (code == end)
                break;
            if (code == clear) {
                reset();
                width = symbol_bits + 1;
                previous = -1;
                continue;
            }
            std::vector<std::uint8_t> entry;
            if (static_cast<std::size_t>(code) < strings.size()) {
                entry = strings[static_cast<std::size_t>(code)];
            } else {
                REQUIRE(previous >= 0);
                REQUIRE(static_cast<std::size_t>(code) == strings.size());
                entry = strings[static_cast<std::size_t>(previous)];
                entry.push_back(entry.front());
            }
            indices.insert(indices.end(), entry.begin(), entry.end());
            if (previous >= 0 && strings.size() < 4096) {
                auto added = strings[static_cast<std::size_t>(previous)];
                added.push_back(entry.front());
                strings.push_back(added);
                if (strings.size() == (1u << width) && width < 12)
                    ++width;
            }
            previous = code;
        }
        REQUIRE(indices.size() == static_cast<std::size_t>(gif.width * gif.height));
        for (std::size_t pixel = 0; pixel < indices.size(); ++pixel) {
            if (indices[pixel] == transparent)
                continue;
            for (std::size_t channel = 0; channel < 3; ++channel)
                canvas[pixel * 3 + channel] =
                    static_cast<std::uint8_t>(file.at(table + std::size_t{indices[pixel]} * 3 + channel));
        }
        gif.frames.push_back(canvas);
    }
    return gif;
}

/// A frame of `width` by `height` pixels whose pixel (x, y) is `color(x, y)`, packed as red,
/// green, blue.
template <class Color> std::vector<std::uint8_t> image(int width, int height, Color color) {
    std::vector<std::uint8_t> rgba;
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x) {
            const std::uint32_t packed = color(x, y);
            rgba.insert(rgba.end(),
                        {static_cast<std::uint8_t>(packed >> 16), static_cast<std::uint8_t>(packed >> 8),
                         static_cast<std::uint8_t>(packed), 255});
        }
    return rgba;
}

void check_shows(const std::vector<std::uint8_t> &canvas, const std::vector<std::uint8_t> &rgba) {
    REQUIRE(canvas.size() * 4 == rgba.size() * 3);
    std::size_t different = 0;
    for (std::size_t pixel = 0; pixel < canvas.size() / 3; ++pixel)
        for (std::size_t channel = 0; channel < 3; ++channel)
            different += canvas[pixel * 3 + channel] != rgba[pixel * 4 + channel];
    CHECK(different == 0);
}
} // namespace

TEST_CASE("a GIF of frames with few colors reads back exactly, frame after frame") {
    std::ostringstream out;
    evo::film::GifWriter gif(out, 40, 25, 5);
    // A dark field with a block that moves, and a second color that appears later.
    const auto scene = [](int step) {
        return image(40, 25, [step](int x, int y) -> std::uint32_t {
            if (x >= step && x < step + 6 && y >= 8 && y < 14)
                return 0xf07030;
            if (step >= 2 && x > 30 && y > 20)
                return 0x3070f0;
            return 0x101820;
        });
    };
    std::vector<std::vector<std::uint8_t>> frames;
    for (int step = 0; step < 4; ++step) {
        frames.push_back(scene(step * 5));
        gif.frame(frames.back());
    }
    CHECK(gif.frames() == 4);
    gif.finish();
    gif.finish();
    const auto decoded = decode(out.str());
    CHECK(decoded.width == 40);
    CHECK(decoded.height == 25);
    CHECK(decoded.loops);
    REQUIRE(decoded.frames.size() == 4);
    CHECK(decoded.delays == std::vector<int>{5, 5, 5, 5});
    for (std::size_t frame = 0; frame < 4; ++frame)
        check_shows(decoded.frames[frame], frames[frame]);
    CHECK_THROWS_AS(gif.frame(frames[0]), std::logic_error);
}

TEST_CASE("a still frame costs little, and the writer gives the same file twice") {
    const auto noise = image(64, 64, [](int x, int y) -> std::uint32_t {
        return static_cast<std::uint32_t>((x * 37 + y * 101) % 200) << 16 |
               static_cast<std::uint32_t>((x * 13) % 256) << 8 | static_cast<std::uint32_t>((y * 7) % 256);
    });
    const auto write = [&](int frames) {
        std::ostringstream out;
        evo::film::GifWriter gif(out, 64, 64, 4);
        for (int frame = 0; frame < frames; ++frame)
            gif.frame(noise);
        gif.finish();
        return out.str();
    };
    const auto one = write(1), three = write(3);
    CHECK(three == write(3));
    // Two more frames of the same picture add their tables and little else.
    CHECK(three.size() < one.size() + 2200);
    const auto decoded = decode(three);
    REQUIRE(decoded.frames.size() == 3);
    CHECK(decoded.frames[2] == decoded.frames[0]);
}

TEST_CASE("a frame with more colors than a table holds shows each pixel in a color close to its own") {
    // 4096 colors: every pixel its own.
    const auto many = image(64, 64, [](int x, int y) -> std::uint32_t {
        return static_cast<std::uint32_t>(x * 4) << 16 | static_cast<std::uint32_t>(y * 4) << 8 | 0x80;
    });
    std::ostringstream out;
    evo::film::GifWriter gif(out, 64, 64, 10);
    gif.frame(many);
    gif.finish();
    const auto decoded = decode(out.str());
    REQUIRE(decoded.frames.size() == 1);
    for (std::size_t pixel = 0; pixel < 4096; ++pixel)
        for (std::size_t channel = 0; channel < 3; ++channel) {
            const int shown = decoded.frames[0][pixel * 3 + channel], wanted = many[pixel * 4 + channel];
            CHECK(std::abs(shown - wanted) <= 40);
        }
}

TEST_CASE("a long run of codes fills the dictionary and starts it again") {
    // Noise that never repeats a string for long: more than 4096 codes in one frame.
    std::uint32_t state = 12345;
    const auto noise = image(200, 120, [&state](int, int) -> std::uint32_t {
        state = state * 1664525u + 1013904223u;
        return ((state >> 24) & 7) * 0x202020u;
    });
    std::ostringstream out;
    evo::film::GifWriter gif(out, 200, 120, 10);
    gif.frame(noise);
    gif.finish();
    const auto decoded = decode(out.str());
    REQUIRE(decoded.frames.size() == 1);
    check_shows(decoded.frames[0], noise);
}

TEST_CASE("invalid sizes, delays and frames are refused") {
    std::ostringstream out;
    CHECK_THROWS_AS(evo::film::GifWriter(out, 0, 10, 5), std::invalid_argument);
    CHECK_THROWS_AS(evo::film::GifWriter(out, 10, 70000, 5), std::invalid_argument);
    CHECK_THROWS_AS(evo::film::GifWriter(out, 10, 10, 0), std::invalid_argument);
    evo::film::GifWriter gif(out, 10, 10, 5);
    const std::vector<std::uint8_t> small(360);
    CHECK_THROWS_AS(gif.frame(small), std::invalid_argument);
}

TEST_CASE("shrinking an image averages its blocks") {
    // Two by two blocks of 0, 40, 80 and 120 average to 60; a third column and row are dropped.
    std::vector<std::uint8_t> rgba(100, 9);
    const auto set = [&](std::size_t x, std::size_t y, std::uint8_t value) {
        for (std::size_t channel = 0; channel < 4; ++channel)
            rgba[(y * 5 + x) * 4 + channel] = value;
    };
    set(0, 0, 0);
    set(1, 0, 40);
    set(0, 1, 80);
    set(1, 1, 120);
    const auto half = evo::film::shrunk(rgba, 5, 5, 2);
    REQUIRE(half.size() == 2 * 2 * 4);
    CHECK(half[0] == 60);
    CHECK(half[3] == 60);
    CHECK(half[4] == 9);
    CHECK(evo::film::shrunk(rgba, 5, 5, 1) == rgba);
    CHECK_THROWS_AS(evo::film::shrunk(rgba, 5, 5, 0), std::invalid_argument);
    CHECK_THROWS_AS(evo::film::shrunk(rgba, 5, 5, 6), std::invalid_argument);
    CHECK_THROWS_AS(evo::film::shrunk(rgba, 4, 5, 2), std::invalid_argument);
}
