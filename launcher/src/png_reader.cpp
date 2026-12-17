#include "launcher/png_reader.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdlib>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace launcher {
namespace {
[[noreturn]] void fail(const std::string &what) {
    throw std::invalid_argument("PNG: " + what);
}

/// The largest width or height read_png accepts: four times a 1080p screenshot's width.
constexpr std::uint32_t largest_side = 8192;

/// Reads the bits of a DEFLATE stream (RFC 1951), least significant bit of each byte first.
class Bits {
  public:
    explicit Bits(std::span<const std::uint8_t> data) : data_(data) {}

    /// The next bit.
    unsigned bit() {
        if (byte_ >= data_.size())
            fail("the image data ends early");
        const unsigned value = (data_[byte_] >> shift_) & 1u;
        if (++shift_ == 8) {
            shift_ = 0;
            ++byte_;
        }
        return value;
    }
    /// The next `count` bits (at most 16), the first one least significant.
    unsigned bits(int count) {
        unsigned value = 0;
        for (int i = 0; i < count; ++i)
            value |= bit() << i;
        return value;
    }
    /// Skips to the next whole byte.
    void align() {
        if (shift_ != 0) {
            shift_ = 0;
            ++byte_;
        }
    }
    /// The next two whole bytes, least significant first; call after align(). One read per
    /// statement: the order of two reads in one expression is unspecified.
    unsigned little_endian16() {
        const unsigned low = byte();
        const unsigned high = byte();
        return low | (high << 8u);
    }
    /// The next whole byte; call after align().
    std::uint8_t byte() {
        if (byte_ >= data_.size())
            fail("the image data ends early");
        return data_[byte_++];
    }

  private:
    std::span<const std::uint8_t> data_;
    std::size_t byte_{};
    unsigned shift_{};
};

/// A canonical Huffman code: how many codes each length has, and the symbols in code order.
struct Huffman {
    std::array<std::uint16_t, 16> count{};
    std::vector<std::uint16_t> symbol{};
};

/// The canonical code of the code lengths `lengths`, one per symbol, 0 for an unused one.
/// An incomplete code is allowed (RFC 1951 lets a distance code have one symbol).
Huffman build(std::span<const std::uint8_t> lengths) {
    Huffman code;
    code.symbol.resize(lengths.size());
    for (const auto length : lengths)
        ++code.count[length];
    int left = 1;
    for (std::size_t length = 1; length < code.count.size(); ++length) {
        left = (left * 2) - code.count[length];
        if (left < 0)
            fail("a Huffman code is over-subscribed");
    }
    std::array<std::uint16_t, 16> next{};
    for (std::size_t length = 1; length + 1 < next.size(); ++length)
        next[length + 1] = static_cast<std::uint16_t>(next[length] + code.count[length]);
    for (std::size_t symbol = 0; symbol < lengths.size(); ++symbol)
        if (lengths[symbol] != 0)
            code.symbol[next[lengths[symbol]]++] = static_cast<std::uint16_t>(symbol);
    return code;
}

/// The next symbol of `code`.
unsigned decode(Bits &bits, const Huffman &code) {
    int value = 0, first = 0, index = 0;
    for (std::size_t length = 1; length < code.count.size(); ++length) {
        value |= static_cast<int>(bits.bit());
        const int count = code.count[length];
        if (value - first < count)
            return code.symbol[static_cast<std::size_t>(index + value - first)];
        index += count;
        first = (first + count) * 2;
        value *= 2;
    }
    fail("the image data holds an unknown Huffman code");
}

constexpr std::array<std::uint16_t, 29> length_base{3,  4,  5,  6,   7,   8,   9,   10,  11, 13,
                                                    15, 17, 19, 23,  27,  31,  35,  43,  51, 59,
                                                    67, 83, 99, 115, 131, 163, 195, 227, 258};
constexpr std::array<std::uint8_t, 29> length_extra{0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2,
                                                    2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
constexpr std::array<std::uint16_t, 30> distance_base{
    1,   2,   3,   4,   5,   7,    9,    13,   17,   25,   33,   49,   65,    97,    129,
    193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
constexpr std::array<std::uint8_t, 30> distance_extra{0, 0, 0, 0, 1, 1, 2, 2,  3,  3,  4,  4,  5,  5,  6,
                                                      6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};

/// Inflates one Huffman-coded block into `out`, which may hold at most `limit` bytes.
void inflate_block(Bits &bits, const Huffman &lengths, const Huffman &distances,
                   std::vector<std::uint8_t> &out, std::size_t limit) {
    for (;;) {
        const unsigned symbol = decode(bits, lengths);
        if (symbol < 256) {
            if (out.size() >= limit)
                fail("the image data is longer than the image");
            out.push_back(static_cast<std::uint8_t>(symbol));
            continue;
        }
        if (symbol == 256)
            return;
        const std::size_t length_symbol = symbol - 257;
        if (length_symbol >= length_base.size())
            fail("the image data holds an unknown length");
        const std::size_t length = length_base[length_symbol] + bits.bits(length_extra[length_symbol]);
        const std::size_t distance_symbol = decode(bits, distances);
        if (distance_symbol >= distance_base.size())
            fail("the image data holds an unknown distance");
        const std::size_t distance =
            distance_base[distance_symbol] + bits.bits(distance_extra[distance_symbol]);
        if (distance > out.size())
            fail("the image data reaches back before its start");
        if (out.size() + length > limit)
            fail("the image data is longer than the image");
        // Byte by byte: a copy may overlap what it writes.
        for (std::size_t i = 0; i < length; ++i)
            out.push_back(out[out.size() - distance]);
    }
}

/// The literal and length code and the distance code of a block with dynamic codes.
std::pair<Huffman, Huffman> dynamic_codes(Bits &bits) {
    const unsigned literals = bits.bits(5) + 257, distances = bits.bits(5) + 1,
                   code_lengths = bits.bits(4) + 4;
    if (literals > 286 || distances > 30)
        fail("a block has too many codes");
    constexpr std::array<std::uint8_t, 19> order{16, 17, 18, 0, 8,  7, 9,  6, 10, 5,
                                                 11, 4,  12, 3, 13, 2, 14, 1, 15};
    std::array<std::uint8_t, 19> code_length_lengths{};
    for (unsigned i = 0; i < code_lengths; ++i)
        code_length_lengths[order[i]] = static_cast<std::uint8_t>(bits.bits(3));
    const auto code_length_code = build(code_length_lengths);
    std::vector<std::uint8_t> lengths;
    while (lengths.size() < literals + distances) {
        const unsigned symbol = decode(bits, code_length_code);
        if (symbol < 16) {
            lengths.push_back(static_cast<std::uint8_t>(symbol));
            continue;
        }
        std::uint8_t value = 0;
        unsigned repeat = 0;
        if (symbol == 16) {
            if (lengths.empty())
                fail("a block repeats a code length before the first");
            value = lengths.back();
            repeat = 3 + bits.bits(2);
        } else if (symbol == 17) {
            repeat = 3 + bits.bits(3);
        } else {
            repeat = 11 + bits.bits(7);
        }
        if (lengths.size() + repeat > literals + distances)
            fail("a block has more code lengths than codes");
        lengths.insert(lengths.end(), repeat, value);
    }
    if (lengths[256] == 0)
        fail("a block has no end code");
    const std::span<const std::uint8_t> all(lengths);
    return {build(all.first(literals)), build(all.subspan(literals))};
}

/// The bytes of the zlib stream `data` (RFC 1950), which must inflate to exactly `size` bytes.
std::vector<std::uint8_t> inflate(std::span<const std::uint8_t> data, std::size_t size) {
    if (data.size() < 6)
        fail("the image data ends early");
    const unsigned method = data[0], flags = data[1];
    if ((method & 0x0fu) != 8 || (method >> 4) > 7 || ((method << 8) | flags) % 31 != 0 ||
        (flags & 0x20u) != 0)
        fail("the image data is no zlib stream");
    Bits bits(data.subspan(2));
    std::vector<std::uint8_t> out;
    out.reserve(size);
    bool last = false;
    while (!last) {
        last = bits.bit() != 0;
        const unsigned type = bits.bits(2);
        if (type == 0) {
            bits.align();
            const unsigned length = bits.little_endian16();
            const unsigned complement = bits.little_endian16();
            if ((length ^ 0xffffu) != complement)
                fail("a stored block's length is corrupt");
            if (out.size() + length > size)
                fail("the image data is longer than the image");
            for (unsigned i = 0; i < length; ++i)
                out.push_back(bits.byte());
        } else if (type == 1) {
            static const auto fixed = [] {
                std::array<std::uint8_t, 288 + 30> lengths{};
                for (std::size_t symbol = 0; symbol < 288; ++symbol)
                    lengths[symbol] = symbol < 144 ? 8 : symbol < 256 ? 9 : symbol < 280 ? 7 : 8;
                for (std::size_t symbol = 288; symbol < lengths.size(); ++symbol)
                    lengths[symbol] = 5;
                const std::span<const std::uint8_t> all(lengths);
                return std::pair{build(all.first(288)), build(all.subspan(288))};
            }();
            inflate_block(bits, fixed.first, fixed.second, out, size);
        } else if (type == 2) {
            const auto codes = dynamic_codes(bits);
            inflate_block(bits, codes.first, codes.second, out, size);
        } else {
            fail("the image data has a block of an unknown type");
        }
    }
    if (out.size() != size)
        fail("the image data is shorter than the image");
    bits.align();
    std::uint32_t expected = 0;
    for (int i = 0; i < 4; ++i)
        expected = (expected << 8u) | bits.byte();
    std::uint32_t low = 1, high = 0;
    for (const auto byte : out) {
        low = (low + byte) % 65521;
        high = (high + low) % 65521;
    }
    if (((high << 16u) | low) != expected)
        fail("the image data's checksum does not match");
    return out;
}

/// The CRC-32 of a chunk's type and data (ISO 3309, as PNG uses it).
std::uint32_t crc32(std::span<const std::uint8_t> bytes) {
    static const auto table = [] {
        std::array<std::uint32_t, 256> values{};
        for (std::uint32_t n = 0; n < values.size(); ++n) {
            std::uint32_t c = n;
            for (int k = 0; k < 8; ++k)
                c = (c & 1u) != 0 ? 0xedb88320u ^ (c >> 1u) : c >> 1u;
            values[n] = c;
        }
        return values;
    }();
    std::uint32_t c = 0xffffffffu;
    for (const auto byte : bytes)
        c = table[(c ^ byte) & 0xffu] ^ (c >> 8u);
    return c ^ 0xffffffffu;
}

std::uint32_t big_endian(std::span<const std::uint8_t> bytes, std::size_t at) {
    return (std::uint32_t{bytes[at]} << 24u) | (std::uint32_t{bytes[at + 1]} << 16u) |
           (std::uint32_t{bytes[at + 2]} << 8u) | bytes[at + 3];
}

/// The Paeth predictor of PNG's filter type 4.
std::uint8_t paeth(int left, int up, int up_left) {
    const int estimate = left + up - up_left;
    const int to_left = std::abs(estimate - left), to_up = std::abs(estimate - up),
              to_up_left = std::abs(estimate - up_left);
    if (to_left <= to_up && to_left <= to_up_left)
        return static_cast<std::uint8_t>(left);
    return static_cast<std::uint8_t>(to_up <= to_up_left ? up : up_left);
}
} // namespace

DecodedPng read_png(std::span<const std::uint8_t> bytes) {
    constexpr std::array<std::uint8_t, 8> signature{0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n'};
    if (bytes.size() < signature.size() || !std::equal(signature.begin(), signature.end(), bytes.begin()))
        fail("the file has no PNG signature");
    std::size_t at = signature.size();
    std::uint32_t width = 0, height = 0, channels = 0;
    std::vector<std::uint8_t> data;
    bool header = false, end = false;
    while (!end) {
        if (bytes.size() - at < 12)
            fail("the file ends early");
        const std::uint32_t length = big_endian(bytes, at);
        if (length > bytes.size() - at - 12)
            fail("the file ends early");
        const auto typed = bytes.subspan(at + 4, length + 4);
        const auto chunk = typed.subspan(4);
        if (crc32(typed) != big_endian(bytes, at + 8 + length))
            fail("a chunk's CRC does not match");
        const std::string_view type(reinterpret_cast<const char *>(typed.data()), 4);
        at += 12 + std::size_t{length};
        if (!header && type != "IHDR")
            fail("the file does not start with IHDR");
        if (type == "IHDR") {
            if (header || length != 13)
                fail("the file's IHDR is malformed");
            header = true;
            width = big_endian(chunk, 0);
            height = big_endian(chunk, 4);
            if (width == 0 || height == 0 || width > largest_side || height > largest_side)
                fail("the image is " + std::to_string(width) + " x " + std::to_string(height) + " pixels");
            const unsigned depth = chunk[8], color = chunk[9];
            if (depth != 8 || (color != 2 && color != 6))
                fail("only eight-bit RGB and RGBA images are read");
            if (chunk[10] != 0 || chunk[11] != 0)
                fail("the file names an unknown compression or filter method");
            if (chunk[12] != 0)
                fail("interlaced images are not read");
            channels = color == 2 ? 3 : 4;
        } else if (type == "IDAT") {
            data.insert(data.end(), chunk.begin(), chunk.end());
        } else if (type == "IEND") {
            end = true;
        } else if (type == "PLTE") {
            // A truecolor image may suggest a palette for screens with few colors: not needed.
        } else if ((type[0] & 0x20) == 0) {
            fail("the file has a critical chunk " + std::string(type) + " that is not read");
        }
    }
    const std::size_t stride = std::size_t{width} * channels;
    const auto filtered = inflate(data, (stride + 1) * height);
    DecodedPng image{static_cast<int>(width), static_cast<int>(height),
                     std::vector<std::uint8_t>(std::size_t{width} * height * 4)};
    std::vector<std::uint8_t> previous(stride), row(stride);
    for (std::size_t y = 0; y < height; ++y) {
        const auto *line = filtered.data() + (y * (stride + 1));
        const unsigned filter = line[0];
        if (filter > 4)
            fail("row " + std::to_string(y) + " has an unknown filter");
        for (std::size_t x = 0; x < stride; ++x) {
            const int left = x >= channels ? row[x - channels] : 0;
            const int up = previous[x];
            const int up_left = x >= channels ? previous[x - channels] : 0;
            int predicted = 0;
            switch (filter) {
            case 1:
                predicted = left;
                break;
            case 2:
                predicted = up;
                break;
            case 3:
                predicted = (left + up) / 2;
                break;
            case 4:
                predicted = paeth(left, up, up_left);
                break;
            default:
                break;
            }
            row[x] = static_cast<std::uint8_t>(line[x + 1] + predicted);
        }
        for (std::size_t x = 0; x < width; ++x) {
            auto *pixel = image.rgba.data() + (((y * width) + x) * 4);
            const auto *source = row.data() + (x * channels);
            pixel[0] = source[0];
            pixel[1] = source[1];
            pixel[2] = source[2];
            pixel[3] = channels == 4 ? source[3] : 255;
        }
        previous.swap(row);
    }
    return image;
}
} // namespace launcher
