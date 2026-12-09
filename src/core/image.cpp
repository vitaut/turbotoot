#include "core/image.hpp"

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstring>
#include <memory>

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

HalfBlockArt::HalfBlockArt(int columns, int rows, std::vector<std::int8_t> pixels)
    : columns_(columns), rows_(rows), pixels_(std::move(pixels)) {
  pixels_.resize(std::size_t(columns_) * std::size_t(rows_) * 2, transparent);
}

int HalfBlockArt::pixel(int x, int y) const {
  if (x < 0 || y < 0 || x >= columns_ || y >= rows_ * 2) return transparent;
  return pixels_[std::size_t(y) * std::size_t(columns_) + std::size_t(x)];
}

HalfBlockArt::Cell HalfBlockArt::cell(int column, int row, vga::Color background) const {
  const int top = pixel(column, row * 2), bottom = pixel(column, row * 2 + 1);
  if (top == transparent && bottom == transparent) return {" ", background, background};
  if (top == transparent) return {"\u2584", vga::Color(bottom), background};
  if (bottom == transparent) return {"\u2580", vga::Color(top), background};
  if (top == bottom) return {"\u2588", vga::Color(top), vga::Color(top)};
  if (vga::isBright(vga::Color(bottom)) && !vga::isBright(vga::Color(top)))
    return {"\u2584", vga::Color(bottom), vga::Color(top)};
  return {"\u2580", vga::Color(top), vga::Color(bottom)};
}

HalfBlockArt rasterize(const Image& image, int columns, int rows) {
  if (image.empty() || columns <= 0 || rows <= 0) return {};
  const int boxWidth = columns, boxHeight = rows * 2;
  const double scale = std::min(double(boxWidth) / image.width, double(boxHeight) / image.height);
  const int width = std::clamp(int(std::lround(image.width * scale)), 1, boxWidth);
  const int height = std::clamp(int(std::lround(image.height * scale)), 1, boxHeight);
  const Image scaled = resample(image, width, height);
  std::vector<std::int8_t> pixels(std::size_t(boxWidth) * std::size_t(boxHeight),
                                  HalfBlockArt::transparent);
  const int left = (boxWidth - width) / 2, top = (boxHeight - height) / 2;
  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      const Rgba& p = scaled.at(x, y);
      if (p.a >= 128)
        pixels[std::size_t(top + y) * std::size_t(boxWidth) + std::size_t(left + x)] =
            static_cast<std::int8_t>(vga::nearest({p.r, p.g, p.b}));
    }
  }
  return HalfBlockArt(columns, rows, std::move(pixels));
}

}  // namespace turbotoot::image
