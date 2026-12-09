#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "core/vga.h"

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
// output pixel covers in linear light, weighting colours by alpha so that
// transparent pixels do not darken edges.
Image resample(const Image& image, int width, int height);

// Scales `image` down, keeping its aspect ratio, so that it fits into
// `maxWidth` x `maxHeight`. Images that already fit are returned unchanged.
Image fit(const Image& image, int maxWidth, int maxHeight);

// Fits `image` into `width` x `height` pixels for a terminal that shows real
// pixels: larger images are shrunk like fit() does, and pixel art is scaled
// to a whole multiple of its pixels so that it stays sharp.
Image fitInto(const Image& image, int width, int height);

// Encodes `image` as a PNG file, without an alpha channel if it is opaque.
// Returns an empty vector for an empty image.
std::vector<std::uint8_t> encodePng(const Image& image);

// The characters pictures are drawn with. Each character cell shows a few
// pixels in at most two colours.
enum class Blocks {
  Halves,     // 1x2 pixels: ▀ and ▄, which every VGA font has.
  Quadrants,  // 2x2 pixels: ▘, ▚, ▟ and so on.
  Sextants,   // 2x3 pixels: the Teletext mosaics of Unicode 13.
  Octants,    // 2x4 pixels, from Unicode 16.
};

struct CellPixels {
  int columns = 0;
  int rows = 0;
};
CellPixels pixelsPerCell(Blocks blocks) noexcept;

// Returns the character whose pattern of foreground pixels is `pattern`: bit
// y * columns + x stands for pixel (x, y) of the cell, as laid out by
// pixelsPerCell. Returns an empty string for the few octant patterns Unicode
// has no character for; their complements have one.
std::string_view blockGlyph(Blocks blocks, unsigned pattern);

enum class Palette {
  Text,  // The 16 text mode colours.
  Dac,   // Any colour of the VGA DAC (vga::dac).
};

// A picture fitted into a box of pixels. Missing colours are transparent.
struct Pixels {
  int width = 0;
  int height = 0;
  std::vector<std::optional<vga::Rgb>> colors;  // Row-major, width * height.

  const std::optional<vga::Rgb>& at(int x, int y) const {
    return colors[std::size_t(y) * std::size_t(width) + std::size_t(x)];
  }
};

// Returns how many times larger than its own pixels `image` is drawn if it is
// pixel art enlarged by repeating every pixel in square blocks, and 1 if not.
int pixelArtScale(const Image& image);

// Scales `image` to fit into `columns` x `rows` cells of `blocks`, keeping its
// aspect ratio on a terminal whose cells are twice as tall as they are wide,
// and centres it. Pixels that are at least half opaque keep their colour, the
// rest become transparent. Photos are sharpened a little after shrinking;
// pixel art is scaled by whole numbers if it fits, so that it stays sharp.
Pixels fitPixels(const Image& image, int columns, int rows, Blocks blocks);

// A picture drawn with block characters.
class BlockArt {
 public:
  struct Cell {
    std::string_view glyph;
    vga::Rgb foreground;
    vga::Rgb background;
  };

  BlockArt() = default;
  BlockArt(int columns, int rows, std::vector<Cell> cells);

  int columns() const noexcept { return columns_; }
  int rows() const noexcept { return rows_; }
  bool empty() const noexcept { return cells_.empty(); }
  const Cell& cell(int column, int row) const;

 private:
  int columns_ = 0;
  int rows_ = 0;
  std::vector<Cell> cells_;
};

// Draws `pixels`, which fitPixels made for `blocks`, choosing for every cell
// the pattern and the two colours of `palette` closest to its pixels.
// Transparent pixels show `background`, a text mode colour. With the text
// palette, of a bright and a dark colour the bright one goes into the
// foreground so that terminals without bright backgrounds still look right.
BlockArt drawBlocks(const Pixels& pixels, Blocks blocks, Palette palette, vga::Rgb background);

// fitPixels followed by drawBlocks.
BlockArt rasterize(const Image& image, int columns, int rows, Blocks blocks, Palette palette,
                   vga::Rgb background);

}  // namespace turbotoot::image
