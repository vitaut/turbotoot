#include "core/image.h"

#include <algorithm>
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

namespace turbotoot::image {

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
          r += p.r * a;
          g += p.g * a;
          b += p.b * a;
          alpha += a;
          area += weight;
        }
      }
      Rgba& out = result.pixels[std::size_t(ty) * std::size_t(width) + std::size_t(tx)];
      if (alpha > 0) {
        auto channel = [](double v) { return std::uint8_t(std::clamp(std::lround(v), 0L, 255L)); };
        out = {channel(r / alpha), channel(g / alpha), channel(b / alpha),
               channel(255 * alpha / area)};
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

HalfBlockArt::HalfBlockArt(int columns, int rows, std::vector<std::int16_t> pixels)
    : columns_(columns), rows_(rows), pixels_(std::move(pixels)) {
  pixels_.resize(std::size_t(columns_) * std::size_t(rows_) * 2, transparent);
}

int HalfBlockArt::pixel(int x, int y) const {
  if (x < 0 || y < 0 || x >= columns_ || y >= rows_ * 2) return transparent;
  return pixels_[std::size_t(y) * std::size_t(columns_) + std::size_t(x)];
}

HalfBlockArt::Cell HalfBlockArt::cell(int column, int row, vga::Index background) const {
  const int top = pixel(column, row * 2), bottom = pixel(column, row * 2 + 1);
  if (top == transparent && bottom == transparent) return {" ", background, background};
  if (top == transparent) return {"\u2584", vga::Index(bottom), background};
  if (bottom == transparent) return {"\u2580", vga::Index(top), background};
  if (top == bottom) return {"\u2588", vga::Index(top), vga::Index(top)};
  auto bright = [](int index) { return index < 16 && vga::isBright(vga::Color(index)); };
  auto dark = [](int index) { return index < 16 && !vga::isBright(vga::Color(index)); };
  if (bright(bottom) && dark(top)) return {"\u2584", vga::Index(bottom), vga::Index(top)};
  return {"\u2580", vga::Index(top), vga::Index(bottom)};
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

HalfBlockArt rasterize(const Image& image, int columns, int rows, Palette palette) {
  if (image.empty() || columns <= 0 || rows <= 0) return {};
  const int boxWidth = columns, boxHeight = rows * 2;
  const double scale = std::min(double(boxWidth) / image.width, double(boxHeight) / image.height);
  int width = std::clamp(int(std::lround(image.width * scale)), 1, boxWidth);
  int height = std::clamp(int(std::lround(image.height * scale)), 1, boxHeight);
  // Pixel art is only scaled by whole numbers, which keeps it sharp.
  const int artScale = pixelArtScale(image);
  const int artWidth = image.width / artScale, artHeight = image.height / artScale;
  if (artScale > 1 && artWidth <= boxWidth && artHeight <= boxHeight) {
    const int factor = std::min(boxWidth / artWidth, boxHeight / artHeight);
    width = artWidth * factor;
    height = artHeight * factor;
  }
  const Image scaled = resample(image, width, height);
  std::vector<std::int16_t> pixels(std::size_t(boxWidth) * std::size_t(boxHeight),
                                  HalfBlockArt::transparent);
  const int left = (boxWidth - width) / 2, top = (boxHeight - height) / 2;
  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      const Rgba& p = scaled.at(x, y);
      if (p.a < 128) continue;
      const vga::Rgb color{p.r, p.g, p.b};
      pixels[std::size_t(top + y) * std::size_t(boxWidth) + std::size_t(left + x)] =
          palette == Palette::Text ? vga::Index(vga::nearest(color)) : vga::nearest256(color);
    }
  }
  return HalfBlockArt(columns, rows, std::move(pixels));
}

}  // namespace turbotoot::image
