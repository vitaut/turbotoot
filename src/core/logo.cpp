#include "core/logo.h"

#include <array>
#include <cstddef>
#include <string_view>

#include "core/vga.h"

namespace turbotoot::logo {
namespace {

// tools/gen_logo.py reads these rows to draw doc/logo.png.
constexpr std::array<std::string_view, height> rows{{
    "...................................",
    "...............................YY..",
    "..............................YY...",
    ".............WWWWWWWW........YY....",
    "............WWWWWWWWWW...WW........",
    ".........WW.WWWWWWWWWW...WW...YYY..",
    "........WWW.WWWWW.WW.WW..WW..YYYY..",
    ".......WWWW.WWWWW.WW.WW..WW........",
    "......WWWWW.WWWWW.WW.WW.WWW..YY....",
    "......WWWWW.WWWWWWWWWWWWWWW...YY...",
    "......WWWWWW...WWWWWWWWWWW.....YY..",
    "...WWWWWWWWWWWWWWWWWWWWWW..........",
    "...W..WWWWWWWWWWWWWWWWWW...........",
    "..WW..WWWWWWWWWWWWWWW..............",
    "......WWWWWWWWWWWWWWW..............",
    "......WWW...WWW...WWW..............",
    "......WWW...WWW...WWW..............",
    "...................................",
    "....C.....C...........C.C.C........",
    "...C.C.C.C.C.C.C.C.C.C.C.C.C.......",
}};

vga::Rgb colorOf(char pixel) {
  switch (pixel) {
    case 'W': return vga::palette[vga::White];
    case 'Y': return vga::palette[vga::Yellow];
    case 'C': return vga::palette[vga::LightCyan];
    default: return vga::palette[vga::Blue];
  }
}

}  // namespace

image::Image picture(int scale) {
  image::Image result{width * scale, height * scale, {}};
  result.pixels.reserve(std::size_t(result.width) * std::size_t(result.height));
  for (int y = 0; y < result.height; ++y) {
    for (int x = 0; x < result.width; ++x) {
      const vga::Rgb color = colorOf(rows[std::size_t(y / scale)][std::size_t(x / scale)]);
      result.pixels.push_back({color.r, color.g, color.b, 255});
    }
  }
  return result;
}

}  // namespace turbotoot::logo
