#pragma once

#include <kinetra/view/color_vision.h>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <span>

namespace capture {
/// Writes an eight-bit RGB image as a PNG file, replacing `path` if it exists.
///
/// `rgb` holds `width * height` pixels of three bytes, row by row from the top, without
/// padding. The image data is one zlib stream at the default compression level, with the
/// filter that suits each row (none or up), so flat-colored frames stay small.
/// Throws std::invalid_argument when a dimension is zero or `rgb` has the wrong size, and
/// std::runtime_error when the file cannot be written or zlib fails.
void write_png(const std::filesystem::path &path, std::uint32_t width, std::uint32_t height,
               std::span<const std::uint8_t> rgb);

/// Replaces every pixel of the eight-bit RGB image `rgb` by what `vision` sees of it
/// (kinetra::simulate), for `kinetra_capture --color-vision`. Normal vision leaves the image
/// as it is; a channel rounds to the nearest byte.
void simulate_vision(std::span<std::uint8_t> rgb, kinetra::ColorVision vision);
} // namespace capture
