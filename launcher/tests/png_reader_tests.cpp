// Window-free tests of the launcher's own PNG reader (launcher/png_reader.h) on PNG files built
// here byte by byte: a zlib stream of stored blocks or of fixed-Huffman blocks with back
// references, every row filter on RGB and RGBA, the image data split over IDAT chunks,
// ancillary chunks, and the files it must refuse. Also the stills (launcher/stills.h): their
// names and one shared image per still. Part of kinetra_menu_tests.
#include "launcher/png_reader.h"
#include "launcher/stills.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <initializer_list>
#include <memory>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <variant>
#include <vector>

namespace {
using Bytes = std::vector<std::uint8_t>;

std::uint32_t crc32(std::span<const std::uint8_t> bytes) {
    std::uint32_t c = 0xffffffffu;
    for (const auto byte : bytes) {
        c ^= byte;
        for (int k = 0; k < 8; ++k)
            c = (c & 1u) != 0 ? 0xedb88320u ^ (c >> 1u) : c >> 1u;
    }
    return c ^ 0xffffffffu;
}

std::uint32_t adler32(std::span<const std::uint8_t> bytes) {
    std::uint32_t low = 1, high = 0;
    for (const auto byte : bytes) {
        low = (low + byte) % 65521;
        high = (high + low) % 65521;
    }
    return (high << 16u) | low;
}

void put32(Bytes &out, std::uint32_t value) {
    for (int shift = 24; shift >= 0; shift -= 8)
        out.push_back(static_cast<std::uint8_t>(value >> static_cast<unsigned>(shift)));
}

/// A chunk: its length, type, data and CRC.
Bytes chunk(std::string_view type, const Bytes &data) {
    Bytes typed(type.begin(), type.end());
    typed.insert(typed.end(), data.begin(), data.end());
    Bytes out;
    put32(out, static_cast<std::uint32_t>(data.size()));
    out.insert(out.end(), typed.begin(), typed.end());
    put32(out, crc32(typed));
    return out;
}

Bytes ihdr(std::size_t width, std::size_t height, std::uint8_t color = 2, std::uint8_t depth = 8,
           std::uint8_t interlace = 0) {
    Bytes data;
    put32(data, static_cast<std::uint32_t>(width));
    put32(data, static_cast<std::uint32_t>(height));
    data.insert(data.end(), {depth, color, 0, 0, interlace});
    return chunk("IHDR", data);
}

/// A PNG file of the signature and `chunks`, in order.
Bytes file(std::initializer_list<Bytes> chunks) {
    Bytes out{0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n'};
    for (const auto &part : chunks)
        out.insert(out.end(), part.begin(), part.end());
    return out;
}

/// Appends the Adler-32 of `raw` to the zlib stream `stream`.
Bytes with_adler(Bytes stream, std::span<const std::uint8_t> raw) {
    put32(stream, adler32(raw));
    return stream;
}

/// A zlib stream of `raw` in stored blocks of at most `block` bytes (at least one block).
Bytes stored(const Bytes &raw, std::size_t block = 65535) {
    Bytes out{0x78, 0x01};
    std::size_t at = 0;
    do {
        const std::size_t length = std::min(block, raw.size() - at);
        const bool last = at + length == raw.size();
        out.push_back(last ? 1 : 0);
        out.push_back(static_cast<std::uint8_t>(length));
        out.push_back(static_cast<std::uint8_t>(length >> 8u));
        out.push_back(static_cast<std::uint8_t>(~length));
        out.push_back(static_cast<std::uint8_t>(~length >> 8u));
        out.insert(out.end(), raw.begin() + static_cast<std::ptrdiff_t>(at),
                   raw.begin() + static_cast<std::ptrdiff_t>(at + length));
        at += length;
    } while (at < raw.size());
    return with_adler(out, raw);
}

/// Writes bits least significant first, as DEFLATE does (RFC 1951).
class BitWriter {
  public:
    void bits(unsigned value, int count) {
        for (int i = 0; i < count; ++i)
            bit((value >> static_cast<unsigned>(i)) & 1u);
    }
    /// A Huffman code, its most significant bit first.
    void code(unsigned value, int length) {
        for (int i = length - 1; i >= 0; --i)
            bit((value >> static_cast<unsigned>(i)) & 1u);
    }
    Bytes finish() {
        if (used_ != 0)
            out_.push_back(current_);
        return out_;
    }

  private:
    void bit(unsigned value) {
        current_ = static_cast<std::uint8_t>(current_ | (value << used_));
        if (++used_ == 8) {
            out_.push_back(current_);
            current_ = 0;
            used_ = 0;
        }
    }
    Bytes out_;
    std::uint8_t current_{};
    unsigned used_{};
};

struct Match {
    unsigned length;
    unsigned distance;
};
using Token = std::variant<std::uint8_t, Match>;

void fixed_symbol(BitWriter &out, unsigned symbol) {
    if (symbol < 144)
        out.code(0x30 + symbol, 8);
    else if (symbol < 256)
        out.code(0x190 + symbol - 144, 9);
    else if (symbol < 280)
        out.code(symbol - 256, 7);
    else
        out.code(0xc0 + symbol - 280, 8);
}

/// One final fixed-Huffman block of `tokens` (without the zlib header and Adler-32).
void fixed_block(BitWriter &out, const std::vector<Token> &tokens, bool last = true) {
    constexpr std::array<unsigned, 29> length_base{3,  4,  5,  6,   7,   8,   9,   10,  11, 13,
                                                   15, 17, 19, 23,  27,  31,  35,  43,  51, 59,
                                                   67, 83, 99, 115, 131, 163, 195, 227, 258};
    constexpr std::array<int, 29> length_extra{0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2,
                                               2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
    constexpr std::array<unsigned, 30> distance_base{
        1,   2,   3,   4,   5,   7,    9,    13,   17,   25,   33,   49,   65,    97,    129,
        193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
    constexpr std::array<int, 30> distance_extra{0, 0, 0, 0, 1, 1, 2, 2,  3,  3,  4,  4,  5,  5,  6,
                                                 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
    out.bits(last ? 1 : 0, 1);
    out.bits(1, 2);
    for (const auto &token : tokens) {
        if (const auto *literal = std::get_if<std::uint8_t>(&token)) {
            fixed_symbol(out, *literal);
            continue;
        }
        const auto match = std::get<Match>(token);
        std::size_t l = length_base.size() - 1;
        while (length_base[l] > match.length)
            --l;
        fixed_symbol(out, static_cast<unsigned>(257 + l));
        out.bits(match.length - length_base[l], length_extra[l]);
        std::size_t d = distance_base.size() - 1;
        while (distance_base[d] > match.distance)
            --d;
        out.code(static_cast<unsigned>(d), 5);
        out.bits(match.distance - distance_base[d], distance_extra[d]);
    }
    fixed_symbol(out, 256);
}

/// A zlib stream of one fixed-Huffman block of `tokens`, whose Adler-32 is that of `raw`.
Bytes fixed(const std::vector<Token> &tokens, const Bytes &raw) {
    BitWriter bits;
    fixed_block(bits, tokens);
    Bytes out{0x78, 0x01};
    const auto body = bits.finish();
    out.insert(out.end(), body.begin(), body.end());
    return with_adler(out, raw);
}

/// The Paeth predictor, as the PNG specification writes it.
int paeth(int a, int b, int c) {
    const int p = a + b - c, pa = std::abs(p - a), pb = std::abs(p - b), pc = std::abs(p - c);
    if (pa <= pb && pa <= pc)
        return a;
    return pb <= pc ? b : c;
}

/// The filtered scanlines of `pixels` (`width` × rows of `channels` bytes), row y with filter
/// `filters[y % filters.size()]`.
Bytes filter_rows(const Bytes &pixels, std::size_t width, std::size_t channels,
                  const std::vector<int> &filters) {
    const std::size_t stride = width * channels, height = pixels.size() / stride;
    Bytes out;
    for (std::size_t y = 0; y < height; ++y) {
        const int filter = filters[y % filters.size()];
        out.push_back(static_cast<std::uint8_t>(filter));
        for (std::size_t x = 0; x < stride; ++x) {
            const int value = pixels[(y * stride) + x];
            const int a = x >= channels ? pixels[(y * stride) + x - channels] : 0;
            const int b = y > 0 ? pixels[((y - 1) * stride) + x] : 0;
            const int c = x >= channels && y > 0 ? pixels[((y - 1) * stride) + x - channels] : 0;
            const int predicted = filter == 1   ? a
                                  : filter == 2 ? b
                                  : filter == 3 ? (a + b) / 2
                                  : filter == 4 ? paeth(a, b, c)
                                                : 0;
            out.push_back(static_cast<std::uint8_t>(value - predicted));
        }
    }
    return out;
}

/// `width` × `height` pixels of `channels` bytes that vary in every channel, many of whose
/// neighbours sum above 255.
Bytes pattern(std::size_t width, std::size_t height, std::size_t channels) {
    Bytes pixels;
    std::uint32_t state = 12345;
    for (std::size_t i = 0; i < width * height * channels; ++i) {
        state = (state * 1103515245u) + 12345u;
        pixels.push_back(static_cast<std::uint8_t>(state >> 16u));
    }
    return pixels;
}

/// `pixels` of `channels` bytes as the reader returns them: RGBA, RGB made opaque.
Bytes as_rgba(const Bytes &pixels, std::size_t channels) {
    if (channels == 4)
        return pixels;
    Bytes out;
    for (std::size_t i = 0; i < pixels.size(); i += 3)
        out.insert(out.end(), {pixels[i], pixels[i + 1], pixels[i + 2], 255});
    return out;
}

/// An RGB `width` × `height` file whose image data is the zlib stream `zlib`.
Bytes rgb_file(std::size_t width, std::size_t height, const Bytes &zlib) {
    return file({ihdr(width, height), chunk("IDAT", zlib), chunk("IEND", {})});
}

/// A valid 2 × 2 RGB file, its scanlines unfiltered.
Bytes small_file() {
    const Bytes raw{0, 1, 2, 3, 4, 5, 6, 0, 7, 8, 9, 10, 11, 12};
    return rgb_file(2, 2, stored(raw));
}

void check_refused(const Bytes &bytes) {
    try {
        static_cast<void>(launcher::read_png(bytes));
        FAIL("read_png read a file it must refuse");
    } catch (const std::invalid_argument &error) {
        CHECK(std::string_view(error.what()).starts_with("PNG: "));
    }
}
} // namespace

TEST_CASE("the PNG reader reads every row filter on RGB and RGBA") {
    for (const std::size_t channels : {3u, 4u}) {
        for (const int filter : {0, 1, 2, 3, 4}) {
            CAPTURE(channels);
            CAPTURE(filter);
            const std::size_t width = 7, height = 5;
            const auto pixels = pattern(width, height, channels);
            const auto raw = filter_rows(pixels, width, channels, {filter});
            const auto png = launcher::read_png(file(
                {ihdr(width, height, channels == 3 ? 2 : 6), chunk("IDAT", stored(raw)), chunk("IEND", {})}));
            CHECK(png.width == 7);
            CHECK(png.height == 5);
            CHECK(png.rgba == as_rgba(pixels, channels));
        }
    }
    SUBCASE("a filter per row, each after each") {
        const auto pixels = pattern(9, 11, 4);
        const auto raw = filter_rows(pixels, 9, 4, {4, 3, 0, 2, 1, 4, 4, 2, 3, 1, 0});
        CHECK(
            launcher::read_png(file({ihdr(9, 11, 6), chunk("IDAT", stored(raw)), chunk("IEND", {})})).rgba ==
            pixels);
    }
}

TEST_CASE("the PNG reader breaks Paeth's ties as the specification does") {
    // Row 0 unfiltered: (50, 50, 0) and (30, 60, 0). Row 1 Paeth: its first pixel predicts from
    // above, (10, -20) + 50 = (60, 30); its second pixel's red has left 60, up 30, up-left 50,
    // so up and up-left tie at 10 and up (30) wins; its green has left 30, up 60, up-left 50,
    // so left and up-left tie at 10 and left (30) wins. Both get 70 added: (100, 100).
    const Bytes raw{0, 50, 50, 0, 30, 60, 0, 4, 10, 236, 0, 70, 70, 0};
    const auto png = launcher::read_png(rgb_file(2, 2, stored(raw)));
    CHECK(png.rgba == Bytes{50, 50, 0, 255, 30, 60, 0, 255, 60, 30, 0, 255, 100, 100, 0, 255});
}

TEST_CASE("the PNG reader's average filter does not wrap a sum above 255") {
    // Row 0 unfiltered: (0, 0, 0) and (100, 100, 100). Row 1 average: its first pixel has left
    // and up 0, so it is 200; its second has left 200 and up 100, so it predicts 150, not
    // (300 - 256) / 2 = 22, and is 151.
    const Bytes raw{0, 0, 0, 0, 100, 100, 100, 3, 200, 200, 200, 1, 1, 1};
    const auto png = launcher::read_png(rgb_file(2, 2, stored(raw)));
    CHECK(png.rgba == Bytes{0, 0, 0, 255, 100, 100, 100, 255, 200, 200, 200, 255, 151, 151, 151, 255});
}

TEST_CASE("the PNG reader inflates stored blocks of any split and fixed-Huffman back references") {
    const std::size_t width = 6, height = 4;
    const auto pixels = pattern(width, height, 3);
    const auto raw = filter_rows(pixels, width, 3, {0});
    for (const std::size_t block : {std::size_t{1}, std::size_t{7}, std::size_t{19}, raw.size()}) {
        CAPTURE(block);
        CHECK(launcher::read_png(rgb_file(width, height, stored(raw, block))).rgba == as_rgba(pixels, 3));
    }
    SUBCASE("a fixed-Huffman block of literals") {
        std::vector<Token> tokens(raw.begin(), raw.end());
        CHECK(launcher::read_png(rgb_file(width, height, fixed(tokens, raw))).rgba == as_rgba(pixels, 3));
    }
    SUBCASE("a fixed-Huffman block whose copies overlap what they write") {
        // 40 × 30 pixels of one grey: each row's first pixel as literals, then the rest of the
        // row a copy at distance 3, the overlap that a run makes; then each row a copy of the
        // row above at distance 121, in matches of up to 258 bytes.
        const unsigned w = 40, h = 30, stride = (w * 3) + 1, copied = stride * (h - 1);
        Bytes flat;
        // All tokens are reserved up front: four literals, the run, the short copy and the full
        // ones. Growing a vector built from a braced list made g++ 16 at -O2 (MSYS2 UCRT64) report
        // a write past that list's array, which the code never does (#970).
        std::vector<Token> tokens;
        tokens.reserve(6 + (copied / 258));
        for (const std::uint8_t literal :
             {std::uint8_t{0}, std::uint8_t{77}, std::uint8_t{77}, std::uint8_t{77}})
            tokens.emplace_back(literal);
        tokens.emplace_back(Match{stride - 4, 3});
        tokens.emplace_back(Match{copied % 258, stride});
        for (unsigned left = copied - (copied % 258); left > 0; left -= 258)
            tokens.emplace_back(Match{258, stride});
        for (std::size_t y = 0; y < h; ++y) {
            flat.push_back(0);
            flat.insert(flat.end(), std::size_t{w} * 3, 77);
        }
        const auto png = launcher::read_png(rgb_file(w, h, fixed(tokens, flat)));
        REQUIRE(png.rgba.size() == w * h * 4);
        for (std::size_t i = 0; i < png.rgba.size(); ++i)
            REQUIRE(png.rgba[i] == (i % 4 == 3 ? 255 : 77));
    }
    SUBCASE("a stored block, then a fixed-Huffman block that copies from it") {
        // 3 × 4 pixels: rows 0 and 1 stored (20 bytes), rows 2 and 3 a copy of them.
        const auto top = pattern(3, 2, 3);
        Bytes twice = top;
        twice.insert(twice.end(), top.begin(), top.end());
        const auto filtered = filter_rows(twice, 3, 3, {0});
        Bytes zlib{0x78, 0x01, 0, 20, 0, 0xeb, 0xff};
        zlib.insert(zlib.end(), filtered.begin(), filtered.begin() + 20);
        BitWriter bits;
        fixed_block(bits, {Match{20, 20}});
        const auto body = bits.finish();
        zlib.insert(zlib.end(), body.begin(), body.end());
        CHECK(launcher::read_png(rgb_file(3, 4, with_adler(zlib, filtered))).rgba == as_rgba(twice, 3));
    }
}

TEST_CASE("the PNG reader joins the image data of several IDAT chunks and skips ancillary chunks") {
    const auto pixels = pattern(5, 6, 4);
    const auto zlib = stored(filter_rows(pixels, 5, 4, {1, 2}));
    const auto part = [&zlib](std::size_t from, std::size_t to) {
        return chunk("IDAT", Bytes(zlib.begin() + static_cast<std::ptrdiff_t>(from),
                                   zlib.begin() + static_cast<std::ptrdiff_t>(to)));
    };
    const std::size_t third = zlib.size() / 3;
    const auto png = launcher::read_png(file(
        {ihdr(5, 6, 6), chunk("tEXt", {'a', 0, 'b'}), part(0, 1), chunk("IDAT", {}), part(1, third),
         chunk("pHYs", Bytes(9, 0)), part(third, zlib.size()), chunk("zzZz", {1, 2}), chunk("IEND", {})}));
    CHECK(png.width == 5);
    CHECK(png.height == 6);
    CHECK(png.rgba == pixels);
}

TEST_CASE("the PNG reader skips a truecolor image's suggested palette") {
    CHECK(launcher::read_png(file({ihdr(1, 1), chunk("PLTE", {1, 2, 3}), chunk("IDAT", stored({0, 7, 8, 9})),
                                   chunk("IEND", {})}))
              .rgba == Bytes{7, 8, 9, 255});
}

TEST_CASE("the PNG reader reads a 1 x 1 image and the largest side") {
    CHECK(launcher::read_png(rgb_file(1, 1, stored({0, 200, 100, 50}))).rgba == Bytes{200, 100, 50, 255});
    CHECK(launcher::read_png(file({ihdr(1, 1, 6), chunk("IDAT", stored({2, 1, 2, 3, 0})), chunk("IEND", {})}))
              .rgba == Bytes{1, 2, 3, 0});
    Bytes wide(1 + (8192 * 3), 9);
    wide[0] = 0;
    const auto png = launcher::read_png(rgb_file(8192, 1, stored(wide)));
    CHECK(png.width == 8192);
    CHECK(png.rgba.size() == std::size_t{8192} * 4);
}

TEST_CASE("the PNG reader refuses what it does not read") {
    const Bytes one{0, 1, 2, 3};
    SUBCASE("another bit depth") {
        check_refused(
            file({ihdr(1, 1, 2, 16), chunk("IDAT", stored({0, 1, 2, 3, 4, 5, 6})), chunk("IEND", {})}));
    }
    SUBCASE("another color type") {
        for (const int color : {0, 3, 4, 7})
            check_refused(file({ihdr(1, 1, static_cast<std::uint8_t>(color)), chunk("IDAT", stored(one)),
                                chunk("IEND", {})}));
    }
    SUBCASE("interlacing") {
        check_refused(file({ihdr(1, 1, 2, 8, 1), chunk("IDAT", stored(one)), chunk("IEND", {})}));
    }
    SUBCASE("a size above 8192 or of zero") {
        check_refused(rgb_file(8193, 1, stored(Bytes(1 + (8193 * 3), 0))));
        check_refused(rgb_file(1, 8193, stored(Bytes(std::size_t{8193} * 4, 0))));
        check_refused(rgb_file(0, 1, stored({0})));
        check_refused(rgb_file(0x80000001u, 1, stored(one)));
    }
    SUBCASE("an unknown critical chunk") {
        check_refused(file({ihdr(1, 1), chunk("ABCD", {}), chunk("IDAT", stored(one)), chunk("IEND", {})}));
    }
    SUBCASE("an unknown row filter") {
        check_refused(rgb_file(1, 1, stored({5, 1, 2, 3})));
    }
}

TEST_CASE("the PNG reader refuses a broken file") {
    const Bytes raw{0, 1, 2, 3, 4, 5, 6, 0, 7, 8, 9, 10, 11, 12};
    SUBCASE("image data that inflates longer than the image") {
        auto longer = raw;
        longer.push_back(13);
        check_refused(rgb_file(2, 2, stored(longer)));
        // Reserved up front, as in the overlap subcase above, so g++ 16 sees no growth (#970).
        std::vector<Token> tokens;
        tokens.reserve(raw.size() + 1);
        tokens.assign(raw.begin(), raw.end());
        tokens.emplace_back(Match{3, 3});
        check_refused(rgb_file(2, 2, fixed(tokens, raw)));
    }
    SUBCASE("image data that inflates shorter than the image") {
        const Bytes shorter(raw.begin(), raw.end() - 1);
        check_refused(rgb_file(2, 2, stored(shorter)));
    }
    SUBCASE("image data that ends inside its stream") {
        auto zlib = stored(raw);
        zlib.resize(zlib.size() - 6);
        check_refused(rgb_file(2, 2, zlib));
    }
    SUBCASE("a back reference before the start") {
        check_refused(rgb_file(2, 2, fixed({std::uint8_t{0}, Match{13, 2}}, raw)));
        check_refused(rgb_file(2, 2, fixed({Match{14, 1}}, raw)));
    }
    SUBCASE("a wrong Adler-32") {
        auto zlib = stored(raw);
        zlib.back() ^= 1;
        check_refused(rgb_file(2, 2, zlib));
    }
    SUBCASE("a corrupt stored length") {
        auto zlib = stored(raw);
        zlib[5] ^= 1;
        check_refused(rgb_file(2, 2, zlib));
    }
    SUBCASE("a block of the reserved type") {
        Bytes zlib{0x78, 0x01, 0x07, 0, 0, 0, 0};
        check_refused(rgb_file(2, 2, zlib));
    }
    SUBCASE("no zlib header") {
        auto zlib = stored(raw);
        zlib[0] = 0x79;
        check_refused(rgb_file(2, 2, zlib));
        // A preset dictionary: 0x7820 is a multiple of 31 with FDICT set.
        zlib[0] = 0x78;
        zlib[1] = 0x20;
        check_refused(rgb_file(2, 2, zlib));
    }
    SUBCASE("no IEND") {
        check_refused(file({ihdr(2, 2), chunk("IDAT", stored(raw))}));
    }
    SUBCASE("no IHDR") {
        check_refused(file({chunk("IDAT", stored(raw)), chunk("IEND", {})}));
        check_refused(
            file({chunk("tEXt", {'a', 0}), ihdr(2, 2), chunk("IDAT", stored(raw)), chunk("IEND", {})}));
    }
    SUBCASE("a second IHDR") {
        check_refused(file({ihdr(2, 2), ihdr(2, 2), chunk("IDAT", stored(raw)), chunk("IEND", {})}));
    }
    SUBCASE("no image data") {
        check_refused(file({ihdr(2, 2), chunk("IEND", {})}));
    }
    SUBCASE("a chunk longer than the file") {
        auto bytes = small_file();
        // The top byte of IDAT's length, after the signature and IHDR: a length of about 4 GB.
        bytes[8 + 25] = 0xff;
        check_refused(bytes);
    }
    SUBCASE("every cut of a valid file") {
        const auto bytes = small_file();
        REQUIRE(launcher::read_png(bytes).width == 2);
        for (std::size_t size = 0; size < bytes.size(); ++size) {
            CAPTURE(size);
            check_refused(Bytes(bytes.begin(), bytes.begin() + static_cast<std::ptrdiff_t>(size)));
        }
    }
}

TEST_CASE("a still's name keeps letters and digits and names only a closing sign") {
    CHECK(launcher::still_name("demo", "") == "demo");
    CHECK(launcher::still_name("DEMO", "Doorway") == "demo-doorway");
    CHECK(launcher::still_name("i4sim", "3840x2400") == "i4sim-3840x2400");
    CHECK(launcher::still_name("evo", "MEADOW_WITH__CAMPS") == "evo-meadow-with-camps");
    CHECK(launcher::still_name("i4sim", "a+b-c") == "i4sim-a-b-c");
    CHECK(launcher::still_name("i4sim", "+") == "i4sim-plus");
    CHECK(launcher::still_name("i4sim", "1680x960++") == "i4sim-1680x960-plus");
    CHECK(launcher::still_name("i4sim", "1680x960-!") == "i4sim-1680x960-minus");
    CHECK(launcher::still_name("i4sim", "1680x960!") == "i4sim-1680x960");
    CHECK(launcher::still_name("i4sim", "-1680x960") == "i4sim-1680x960");
    CHECK(launcher::still_name("evo", "Caf\xc3\xa9 ZONE") == "evo-caf-zone");
}

TEST_CASE("each embedded still decodes once into one image that every caller shares") {
    const auto names = launcher::still_names();
    REQUIRE_FALSE(names.empty());
    CHECK(std::is_sorted(names.begin(), names.end()));
    CHECK(launcher::still("") == nullptr);
    CHECK(launcher::still("no-such-still") == nullptr);
    // The name of a still, not its file name.
    CHECK(launcher::still(std::string(names.front()) + ".png") == nullptr);
    for (const auto name : names) {
        CAPTURE(name);
        const auto image = launcher::still(name);
        REQUIRE(image);
        CHECK(image->width() == 480);
        CHECK(image->height() == 270);
        // A copy of the name finds the same image.
        CHECK(launcher::still(std::string(name)) == image);
    }
    // Threads that ask at once get the same image.
    const auto last = names.back();
    std::array<std::shared_ptr<const kinetra::RgbaImage>, 4> seen{};
    {
        std::array<std::thread, 4> threads;
        for (std::size_t i = 0; i < threads.size(); ++i)
            threads[i] = std::thread([&seen, i, last] { seen[i] = launcher::still(last); });
        for (auto &thread : threads)
            thread.join();
    }
    for (const auto &image : seen)
        CHECK(image == launcher::still(last));
}
