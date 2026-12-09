#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "core/vga.hpp"

namespace turbotoot::image {

struct Rgba {
  std::uint8_t r = 0;
  std::uint8_t g = 0;
  std::uint8_t b = 0;
  std::uint8_t a = 0;

  friend bool operator==(const Rgba&, const Rgba&) = default;
};

struct Image {
  int width = 0;
  int height = 0;
  std::vector<Rgba> pixels;  // Row-major, width * height.

  bool empty() const noexcept { return width <= 0 || height <= 0; }
  const Rgba& at(int x, int y) const { return pixels[std::size_t(y) * std::size_t(width) + std::size_t(x)]; }
};

// Decodes a PNG, JPEG or GIF (first frame) image. On failure returns
// std::nullopt and, if `error` is not null, stores the reason there.
std::optional<Image> decode(std::span<const std::uint8_t> data, std::string* error = nullptr);

// Resamples `image` to exactly `width` x `height` by averaging the area each
// output pixel covers, weighting colours by alpha so transparent pixels do
// not darken edges.
Image resample(const Image& image, int width, int height);

// Scales `image` down, keeping its aspect ratio, so that it fits into
// `maxWidth` x `maxHeight`. Images that already fit are returned unchanged.
Image fit(const Image& image, int maxWidth, int maxHeight);

// A picture drawn with Unicode half blocks: each character cell shows two
// vertically stacked pixels, which are roughly square on a terminal.
class HalfBlockArt {
 public:
  static constexpr int transparent = -1;

  struct Cell {
    std::string_view glyph;  // " ", "▀", "▄" or "█".
    vga::Color foreground;
    vga::Color background;
  };

  HalfBlockArt() = default;
  // `pixels` holds columns x (2 * rows) VGA colour indices or `transparent`.
  HalfBlockArt(int columns, int rows, std::vector<std::int8_t> pixels);

  int columns() const noexcept { return columns_; }
  int rows() const noexcept { return rows_; }
  bool empty() const noexcept { return pixels_.empty(); }

  // Returns the colour index of pixel (x, y), where y counts half rows.
  int pixel(int x, int y) const;

  // Returns how to draw cell (column, row) on top of `background`, which
  // shows through transparent pixels. The brighter colour goes into the
  // foreground so that terminals without bright backgrounds still look right.
  Cell cell(int column, int row, vga::Color background) const;

 private:
  int columns_ = 0;
  int rows_ = 0;
  std::vector<std::int8_t> pixels_;
};

// Converts `image` into `columns` x `rows` cells of half-block art: the image
// is scaled to fit into columns x (2 * rows) pixels keeping its aspect ratio,
// centred, and every pixel that is at least half opaque is mapped to the
// nearest VGA colour. The rest become transparent.
HalfBlockArt rasterize(const Image& image, int columns, int rows);

}  // namespace turbotoot::image
