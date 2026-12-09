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

// Returns the closest colour the VGA DAC can show. Its palette registers take
// 6 bits per channel, so programs that loaded their own palette, like picture
// viewers, could pick from 262,144 colours.
constexpr Rgb dac(Rgb color) noexcept {
  auto channel = [](std::uint8_t v) {
    const int six = (v * 63 + 127) / 255;
    return std::uint8_t((six * 255 + 31) / 63);
  };
  return {channel(color.r), channel(color.g), channel(color.b)};
}

// A perceptually weighted ("redmean") squared distance between colours.
long distance(Rgb a, Rgb b) noexcept;

// Returns the text mode colour closest to `color` by distance().
Color nearest(Rgb color) noexcept;

}  // namespace turbotoot::vga
