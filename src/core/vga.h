#pragma once

#include <array>
#include <cstdint>

namespace turbotoot::vga {

struct Rgb {
  std::uint8_t r = 0;
  std::uint8_t g = 0;
  std::uint8_t b = 0;

  friend bool operator==(const Rgb&, const Rgb&) = default;
};

// The 16 colours of IBM VGA text mode, in BIOS attribute order.
enum Color : std::uint8_t {
  Black,
  Blue,
  Green,
  Cyan,
  Red,
  Magenta,
  Brown,
  LightGray,
  DarkGray,
  LightBlue,
  LightGreen,
  LightCyan,
  LightRed,
  LightMagenta,
  Yellow,
  White,
};

inline constexpr std::array<Rgb, 16> palette{{
    {0x00, 0x00, 0x00}, {0x00, 0x00, 0xAA}, {0x00, 0xAA, 0x00}, {0x00, 0xAA, 0xAA},
    {0xAA, 0x00, 0x00}, {0xAA, 0x00, 0xAA}, {0xAA, 0x55, 0x00}, {0xAA, 0xAA, 0xAA},
    {0x55, 0x55, 0x55}, {0x55, 0x55, 0xFF}, {0x55, 0xFF, 0x55}, {0x55, 0xFF, 0xFF},
    {0xFF, 0x55, 0x55}, {0xFF, 0x55, 0xFF}, {0xFF, 0xFF, 0x55}, {0xFF, 0xFF, 0xFF},
}};

constexpr bool isBright(Color color) noexcept { return color >= DarkGray; }

// An entry of the 256-colour palette below. The first 16 are the text mode
// colours, so every Color is also an Index.
using Index = std::uint8_t;

// The default palette of VGA mode 13h, in which DOS programs showed pictures:
// the 16 text mode colours, 16 grays, 24 hues in 3 brightnesses times 3
// saturations, and 8 blacks.
inline constexpr std::array<Rgb, 256> palette256 = [] {
  std::array<Rgb, 256> result{};
  std::size_t next = 0;
  for (const Rgb& color : palette) result[next++] = color;
  // The DAC takes 6-bit values.
  auto add = [&](int r, int g, int b) {
    auto scale = [](int v) { return std::uint8_t((v * 255 + 31) / 63); };
    result[next++] = {scale(r), scale(g), scale(b)};
  };
  for (int gray : {0, 5, 8, 11, 14, 17, 20, 24, 28, 32, 36, 40, 45, 50, 56, 63}) add(gray, gray, gray);
  constexpr int levels[9][5] = {
      {0, 16, 31, 47, 63}, {31, 39, 47, 55, 63}, {45, 49, 54, 58, 63},
      {0, 7, 14, 21, 28},  {14, 17, 21, 24, 28}, {20, 22, 24, 26, 28},
      {0, 4, 8, 12, 16},   {8, 10, 12, 14, 16},  {11, 12, 13, 15, 16},
  };
  for (const auto& level : levels) {
    // From blue through magenta, red, yellow, green and cyan.
    const int low = level[0], high = level[4];
    for (int i = 0; i < 4; ++i) add(level[i], low, high);
    for (int i = 4; i > 0; --i) add(high, low, level[i]);
    for (int i = 0; i < 4; ++i) add(high, level[i], low);
    for (int i = 4; i > 0; --i) add(level[i], high, low);
    for (int i = 0; i < 4; ++i) add(low, high, level[i]);
    for (int i = 4; i > 0; --i) add(low, level[i], high);
  }
  return result;
}();

// Returns the text mode colour closest to `color` by a perceptually weighted
// ("redmean") RGB distance.
Color nearest(Rgb color) noexcept;
// Returns the entry of palette256 closest to `color` in the same way.
Index nearest256(Rgb color) noexcept;

}  // namespace turbotoot::vga
