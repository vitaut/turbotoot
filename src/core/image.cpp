#include "core/image.h"

#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <cstring>
#include <memory>
#include <numeric>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_ONLY_GIF
#define STBI_NO_STDIO
#define STBI_FAILURE_USERMSG
#include <stb_image.h>
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STBI_WRITE_NO_STDIO
#include <stb_image_write.h>

namespace turbotoot::image {
namespace {

// Linear light by sRGB channel value.
const std::array<double, 256>& linearTable() {
  static const auto table = [] {
    std::array<double, 256> result{};
    for (std::size_t i = 0; i < result.size(); ++i) {
      const double v = double(i) / 255;
      result[i] = v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4);
    }
    return result;
  }();
  return table;
}

std::uint8_t fromLinear(double v) {
  v = std::clamp(v, 0.0, 1.0);
  const double s = v <= 0.0031308 ? v * 12.92 : 1.055 * std::pow(v, 1 / 2.4) - 0.055;
  return std::uint8_t(std::lround(s * 255));
}

Image sampleNearest(const Image& image, int width, int height) {
  Image result{width, height, std::vector<Rgba>(std::size_t(width) * std::size_t(height))};
  for (int y = 0; y < height; ++y) {
    const int sourceY = int((y + 0.5) * image.height / height);
    for (int x = 0; x < width; ++x)
      result.pixels[std::size_t(y) * std::size_t(width) + std::size_t(x)] =
          image.at(int((x + 0.5) * image.width / width), sourceY);
  }
  return result;
}

// Unsharp masking against the 3x3 neighbourhood, which brings back some of
// the detail that shrinking blurs. Transparent pixels are left out.
void sharpen(Image& image) {
  const Image source = image;
  for (int y = 0; y < image.height; ++y) {
    for (int x = 0; x < image.width; ++x) {
      const Rgba& p = source.at(x, y);
      if (p.a < 128) continue;
      int r = 0, g = 0, b = 0, count = 0;
      for (int ny = std::max(y - 1, 0); ny <= std::min(y + 1, image.height - 1); ++ny) {
        for (int nx = std::max(x - 1, 0); nx <= std::min(x + 1, image.width - 1); ++nx) {
          const Rgba& q = source.at(nx, ny);
          if (q.a < 128) continue;
          r += q.r;
          g += q.g;
          b += q.b;
          ++count;
        }
      }
      auto channel = [&](int value, int sum) {
        const double blurred = double(sum) / count;
        return std::uint8_t(std::clamp(std::lround(value + 0.5 * (value - blurred)), 0L, 255L));
      };
      image.pixels[std::size_t(y) * std::size_t(image.width) + std::size_t(x)] = {
          channel(p.r, r), channel(p.g, g), channel(p.b, b), p.a};
    }
  }
}

std::string utf8(char32_t c) {
  std::string result;
  if (c < 0x80) {
    result += char(c);
  } else if (c < 0x800) {
    result += char(0xC0 | (c >> 6));
    result += char(0x80 | (c & 0x3F));
  } else if (c < 0x10000) {
    result += char(0xE0 | (c >> 12));
    result += char(0x80 | ((c >> 6) & 0x3F));
    result += char(0x80 | (c & 0x3F));
  } else {
    result += char(0xF0 | (c >> 18));
    result += char(0x80 | ((c >> 12) & 0x3F));
    result += char(0x80 | ((c >> 6) & 0x3F));
    result += char(0x80 | (c & 0x3F));
  }
  return result;
}

// Glyphs by pattern, for every kind of Blocks.
const std::array<std::vector<std::string>, 4>& glyphTables() {
  static const auto tables = [] {
    std::array<std::vector<std::string>, 4> result;
    result[std::size_t(Blocks::Halves)] = {" ", "\u2580", "\u2584", "\u2588"};
    result[std::size_t(Blocks::Quadrants)] = {
        " ",      "\u2598", "\u259D", "\u2580", "\u2596", "\u258C", "\u259E", "\u259B",
        "\u2597", "\u259A", "\u2590", "\u259C", "\u2584", "\u2599", "\u259F", "\u2588"};
    // Sextants are encoded in pattern order, except for the four patterns
    // that older characters already show.
    auto& sextants = result[std::size_t(Blocks::Sextants)];
    for (unsigned p = 0; p < 64; ++p) {
      sextants.push_back(p == 0    ? " "
                         : p == 21 ? "\u258C"
                         : p == 42 ? "\u2590"
                         : p == 63 ? "\u2588"
                                   : utf8(char32_t(0x1FB00 + p - 1 - (p > 21) - (p > 42))));
    }
    // So are octants, but more patterns are left out: those of older block
    // characters, and a few that only the Symbols for Legacy Computing
    // blocks have, which are drawn as their complements instead.
    constexpr std::pair<unsigned, char32_t> elsewhere[] = {
        {0x00, U' '},    {0xFF, 0x2588}, {0x0F, 0x2580}, {0xF0, 0x2584}, {0x55, 0x258C},
        {0xAA, 0x2590},  {0x05, 0x2598}, {0x0A, 0x259D}, {0x50, 0x2596}, {0xA0, 0x2597},
        {0xA5, 0x259A},  {0x5A, 0x259E}, {0x5F, 0x259B}, {0xAF, 0x259C}, {0xF5, 0x2599},
        {0xFA, 0x259F},  {0xC0, 0x2582}, {0xFC, 0x2586}, {0x03, 0},      {0x3F, 0},
        {0x01, 0},       {0x02, 0},      {0x40, 0},      {0x80, 0},      {0x14, 0},
        {0x28, 0},
    };
    auto& octants = result[std::size_t(Blocks::Octants)];
    char32_t next = 0x1CD00;
    for (unsigned p = 0; p < 256; ++p) {
      const auto* it = std::find_if(std::begin(elsewhere), std::end(elsewhere),
                                    [&](const auto& entry) { return entry.first == p; });
      if (it == std::end(elsewhere)) octants.push_back(utf8(next++));
      else octants.push_back(it->second ? utf8(it->second) : "");
    }
    return result;
  }();
  return tables;
}

}  // namespace

std::optional<Image> decode(std::span<const std::uint8_t> data, std::string* error) {
  auto fail = [&](const char* reason) -> std::optional<Image> {
    if (error) *error = reason;
    return std::nullopt;
  };
  if (data.empty() || data.size() > std::size_t(INT_MAX)) return fail("invalid image size");
  int width = 0, height = 0, channels = 0;
  const std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> pixels(
      stbi_load_from_memory(data.data(), static_cast<int>(data.size()), &width, &height,
                            &channels, STBI_rgb_alpha),
      &stbi_image_free);
  if (!pixels) return fail(stbi_failure_reason());
  Image result{width, height, std::vector<Rgba>(std::size_t(width) * std::size_t(height))};
  static_assert(sizeof(Rgba) == 4);
  std::memcpy(result.pixels.data(), pixels.get(), result.pixels.size() * sizeof(Rgba));
  return result;
}

Image resample(const Image& image, int width, int height) {
  Image result{width, height, std::vector<Rgba>(std::size_t(std::max(width, 0)) *
                                                std::size_t(std::max(height, 0)))};
  if (image.empty() || result.empty()) return result;
  const auto& linear = linearTable();
  const double scaleX = double(image.width) / width, scaleY = double(image.height) / height;
  for (int ty = 0; ty < height; ++ty) {
    const double y0 = ty * scaleY, y1 = y0 + scaleY;
    const int yEnd = std::min(int(std::ceil(y1)), image.height);
    for (int tx = 0; tx < width; ++tx) {
      const double x0 = tx * scaleX, x1 = x0 + scaleX;
      const int xEnd = std::min(int(std::ceil(x1)), image.width);
      double r = 0, g = 0, b = 0, alpha = 0, area = 0;
      for (int y = int(y0); y < yEnd; ++y) {
        const double coverY = std::min(y1, y + 1.0) - std::max(y0, double(y));
        for (int x = int(x0); x < xEnd; ++x) {
          const double weight = coverY * (std::min(x1, x + 1.0) - std::max(x0, double(x)));
          const Rgba& p = image.at(x, y);
          const double a = p.a / 255.0 * weight;
          r += linear[p.r] * a;
          g += linear[p.g] * a;
          b += linear[p.b] * a;
          alpha += a;
          area += weight;
        }
      }
      Rgba& out = result.pixels[std::size_t(ty) * std::size_t(width) + std::size_t(tx)];
      if (alpha > 0) {
        out = {fromLinear(r / alpha), fromLinear(g / alpha), fromLinear(b / alpha),
               std::uint8_t(std::clamp(std::lround(255 * alpha / area), 0L, 255L))};
      }
    }
  }
  return result;
}

Image fit(const Image& image, int maxWidth, int maxHeight) {
  if (image.empty() || (image.width <= maxWidth && image.height <= maxHeight)) return image;
  const double scale = std::min(double(maxWidth) / image.width, double(maxHeight) / image.height);
  return resample(image, std::max(1, int(std::lround(image.width * scale))),
                  std::max(1, int(std::lround(image.height * scale))));
}

Image fitInto(const Image& image, int width, int height) {
  if (image.empty() || width <= 0 || height <= 0) return {};
  if (const int artScale = pixelArtScale(image); artScale > 1) {
    const int artWidth = image.width / artScale, artHeight = image.height / artScale;
    const int factor = std::min(width / artWidth, height / artHeight);
    if (factor >= 1) return sampleNearest(image, artWidth * factor, artHeight * factor);
  }
  return fit(image, width, height);
}

std::vector<std::uint8_t> encodePng(const Image& image) {
  std::vector<std::uint8_t> result;
  if (image.empty()) return result;
  const bool opaque = std::all_of(image.pixels.begin(), image.pixels.end(), [](const Rgba& p) { return p.a == 255; });
  std::vector<std::uint8_t> rgb;
  if (opaque) {
    rgb.reserve(image.pixels.size() * 3);
    for (const Rgba& p : image.pixels) rgb.insert(rgb.end(), {p.r, p.g, p.b});
  }
  const int channels = opaque ? 3 : 4;
  const void* data = opaque ? static_cast<const void*>(rgb.data()) : static_cast<const void*>(image.pixels.data());
  auto append = [](void* context, void* bytes, int size) {
    auto& out = *static_cast<std::vector<std::uint8_t>*>(context);
    const auto* begin = static_cast<const std::uint8_t*>(bytes);
    out.insert(out.end(), begin, begin + size);
  };
  if (!stbi_write_png_to_func(append, &result, image.width, image.height, channels, data, image.width * channels))
    result.clear();
  return result;
}

CellPixels pixelsPerCell(Blocks blocks) noexcept {
  switch (blocks) {
    case Blocks::Halves: return {1, 2};
    case Blocks::Quadrants: return {2, 2};
    case Blocks::Sextants: return {2, 3};
    case Blocks::Octants: return {2, 4};
  }
  return {1, 2};
}

std::string_view blockGlyph(Blocks blocks, unsigned pattern) {
  const auto& table = glyphTables()[std::size_t(blocks)];
  return pattern < table.size() ? std::string_view(table[pattern]) : std::string_view();
}

int pixelArtScale(const Image& image) {
  for (int scale = std::gcd(image.width, image.height); scale > 1; --scale) {
    if (image.width % scale != 0 || image.height % scale != 0) continue;
    bool blocky = true;
    for (int y = 0; y < image.height && blocky; ++y)
      for (int x = 0; x < image.width && blocky; ++x)
        blocky = image.at(x, y) == image.at(x - x % scale, y - y % scale);
    if (blocky) return scale;
  }
  return 1;
}

Pixels fitPixels(const Image& image, int columns, int rows, Blocks blocks) {
  if (image.empty() || columns <= 0 || rows <= 0) return {};
  const auto [cellColumns, cellRows] = pixelsPerCell(blocks);
  const int boxWidth = columns * cellColumns, boxHeight = rows * cellRows;
  // Measured in cell widths, the box is columns x (2 * rows) and a pixel is
  // 1 / cellColumns wide and 2 / cellRows tall.
  const double scale = std::min(double(columns) / image.width, 2.0 * rows / image.height);
  int width = std::clamp(int(std::lround(image.width * scale * cellColumns)), 1, boxWidth);
  int height = std::clamp(int(std::lround(image.height * scale * cellRows / 2)), 1, boxHeight);
  Image scaled;
  if (const int artScale = pixelArtScale(image); artScale > 1) {
    // Every art pixel becomes stepX x stepY pixels, which keeps it square.
    const int artWidth = image.width / artScale, artHeight = image.height / artScale;
    const int common = std::gcd(cellRows, 2 * cellColumns);
    const int stepX = 2 * cellColumns / common, stepY = cellRows / common;
    const int factor = std::min(boxWidth / (artWidth * stepX), boxHeight / (artHeight * stepY));
    if (factor >= 1) {
      width = artWidth * stepX * factor;
      height = artHeight * stepY * factor;
      scaled = resample(image, width, height);
    } else if (width >= artWidth && height >= artHeight) {
      // Enlarging by a fraction: uneven pixels look better than blurred ones.
      scaled = sampleNearest(image, width, height);
    }
  }
  if (scaled.empty()) {
    scaled = resample(image, width, height);
    if (width < image.width || height < image.height) sharpen(scaled);
  }
  Pixels result{boxWidth, boxHeight,
                std::vector<std::optional<vga::Rgb>>(std::size_t(boxWidth) * std::size_t(boxHeight))};
  const int left = (boxWidth - width) / 2, top = (boxHeight - height) / 2;
  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      const Rgba& p = scaled.at(x, y);
      if (p.a >= 128)
        result.colors[std::size_t(top + y) * std::size_t(boxWidth) + std::size_t(left + x)] =
            vga::Rgb{p.r, p.g, p.b};
    }
  }
  return result;
}

BlockArt::BlockArt(int columns, int rows, std::vector<Cell> cells)
    : columns_(columns), rows_(rows), cells_(std::move(cells)) {
  cells_.resize(std::size_t(columns_) * std::size_t(rows_), Cell{" ", {}, {}});
}

const BlockArt::Cell& BlockArt::cell(int column, int row) const {
  return cells_[std::size_t(row) * std::size_t(columns_) + std::size_t(column)];
}

BlockArt drawBlocks(const Pixels& pixels, Blocks blocks, Palette palette, vga::Rgb background) {
  const auto [cellColumns, cellRows] = pixelsPerCell(blocks);
  const int columns = pixels.width / cellColumns, rows = pixels.height / cellRows;
  const int count = cellColumns * cellRows;
  const unsigned full = (1u << count) - 1;
  auto quantize = [&](vga::Rgb color) {
    return palette == Palette::Text ? vga::palette[vga::nearest(color)] : vga::dac(color);
  };
  auto bright = [](vga::Rgb color) { return vga::isBright(vga::nearest(color)); };
  std::vector<BlockArt::Cell> cells;
  cells.reserve(std::size_t(columns) * std::size_t(rows));
  std::array<vga::Rgb, 8> colors;
  for (int row = 0; row < rows; ++row) {
    for (int column = 0; column < columns; ++column) {
      unsigned transparent = 0;
      for (int i = 0; i < count; ++i) {
        const auto& pixel = pixels.at(column * cellColumns + i % cellColumns, row * cellRows + i / cellColumns);
        colors[std::size_t(i)] = pixel.value_or(background);
        if (!pixel) transparent |= 1u << i;
      }
      if (transparent == full) {
        cells.push_back({" ", background, background});
        continue;
      }
      // Transparent pixels must show the background, so the colour of a group
      // that has any is the background.
      auto groupColor = [&](unsigned group) {
        if (group & transparent) return background;
        int r = 0, g = 0, b = 0, n = 0;
        for (int i = 0; i < count; ++i) {
          if (!(group >> i & 1)) continue;
          r += colors[std::size_t(i)].r;
          g += colors[std::size_t(i)].g;
          b += colors[std::size_t(i)].b;
          ++n;
        }
        return quantize({std::uint8_t((r + n / 2) / n), std::uint8_t((g + n / 2) / n),
                         std::uint8_t((b + n / 2) / n)});
      };
      auto error = [&](unsigned group, vga::Rgb color) {
        long sum = 0;
        for (int i = 0; i < count; ++i)
          if (group >> i & 1) sum += vga::distance(colors[std::size_t(i)], color);
        return sum;
      };
      // Every split of the pixels into two groups, with pixel 0 in the first,
      // starting with a single group so that ties keep one colour.
      unsigned bestPattern = full;
      vga::Rgb first = groupColor(full), second = first;
      long bestError = error(full, first);
      for (unsigned pattern = 1; pattern < full && bestError > 0; pattern += 2) {
        const vga::Rgb a = groupColor(pattern);
        const long errorA = error(pattern, a);
        if (errorA >= bestError) continue;
        const vga::Rgb b = groupColor(full & ~pattern);
        if (const long total = errorA + error(full & ~pattern, b); total < bestError) {
          bestError = total;
          bestPattern = pattern;
          first = a;
          second = b;
        }
      }
      if (bestPattern == full || first == second) {
        cells.push_back({blockGlyph(blocks, full), first, first});
        continue;
      }
      unsigned pattern = bestPattern;
      vga::Rgb foreground = first, back = second;
      auto flip = [&] {
        pattern = full & ~pattern;
        std::swap(foreground, back);
      };
      if (pattern & transparent) flip();
      if (palette == Palette::Text && bright(back) && !bright(foreground)) flip();
      if (blockGlyph(blocks, pattern).empty()) flip();
      cells.push_back({blockGlyph(blocks, pattern), foreground, back});
    }
  }
  return BlockArt(columns, rows, std::move(cells));
}

BlockArt rasterize(const Image& image, int columns, int rows, Blocks blocks, Palette palette,
                   vga::Rgb background) {
  if (image.empty() || columns <= 0 || rows <= 0) return {};
  return drawBlocks(fitPixels(image, columns, rows, blocks), blocks, palette, background);
}

}  // namespace turbotoot::image
