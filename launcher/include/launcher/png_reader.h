#pragma once

#include <cstdint>
#include <span>
#include <vector>

namespace launcher {
/// A decoded image: `width` × `height` pixels of four bytes (red, green, blue, alpha) with
/// straight alpha, row by row from the top, without padding.
struct DecodedPng {
    int width{};
    int height{};
    std::vector<std::uint8_t> rgba{};
};

/// Decodes the PNG file `bytes`, as the launcher's stills are stored (`launcher/previews`).
///
/// Reads eight-bit truecolor images, RGB or RGBA, without interlacing, with any of the five
/// row filters; an RGB image gets opaque alpha. The image data is inflated by the launcher's
/// own decoder, so the launcher needs no zlib: the Windows zip ships only SDL2.dll beside
/// its executables. Checks every chunk's CRC and the data's Adler-32, and skips the
/// ancillary chunks and a suggested palette (PLTE). Throws std::invalid_argument, its message starting with
/// "PNG: ", for anything else: another bit depth or color type, interlacing, a corrupt or truncated file, or
/// a width or height above 8192.
DecodedPng read_png(std::span<const std::uint8_t> bytes);
} // namespace launcher
