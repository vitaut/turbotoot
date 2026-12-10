#include "core/logo.h"

#include <doctest.h>

using namespace turbotoot;

TEST_CASE("the logo is opaque pixel art in VGA colours") {
  const image::Image small = logo::picture();
  REQUIRE(small.width == logo::width);
  REQUIRE(small.height == logo::height);
  for (const image::Rgba& pixel : small.pixels) {
    CHECK(pixel.a == 255);
    const vga::Rgb color{pixel.r, pixel.g, pixel.b};
    CHECK((color == vga::palette[vga::Blue] || color == vga::palette[vga::White] ||
           color == vga::palette[vga::Yellow] || color == vga::palette[vga::LightCyan]));
  }

  const image::Image large = logo::picture(4);
  REQUIRE(large.width == 4 * logo::width);
  REQUIRE(large.height == 4 * logo::height);
  CHECK(image::pixelArtScale(large) == 4);
  bool enlarged = true;
  for (int y = 0; y < large.height; ++y)
    for (int x = 0; x < large.width; ++x) enlarged = enlarged && large.at(x, y) == small.at(x / 4, y / 4);
  CHECK(enlarged);
}

TEST_CASE("half blocks show the logo pixel for pixel") {
  const image::Image small = logo::picture();
  const image::BlockArt art = image::rasterize(logo::picture(8), logo::width, logo::height / 2,
                                               image::Blocks::Halves, image::Palette::Text,
                                               vga::palette[vga::Blue]);
  REQUIRE(art.columns() == logo::width);
  REQUIRE(art.rows() == logo::height / 2);
  auto rgb = [](const image::Rgba& p) { return vga::Rgb{p.r, p.g, p.b}; };
  for (int row = 0; row < art.rows(); ++row) {
    for (int column = 0; column < art.columns(); ++column) {
      const image::BlockArt::Cell& cell = art.cell(column, row);
      const vga::Rgb top = rgb(small.at(column, 2 * row)), bottom = rgb(small.at(column, 2 * row + 1));
      CAPTURE(column);
      CAPTURE(row);
      if (cell.glyph == "▀") {
        CHECK(cell.foreground == top);
        CHECK(cell.background == bottom);
      } else if (cell.glyph == "▄") {
        CHECK(cell.foreground == bottom);
        CHECK(cell.background == top);
      } else {
        CHECK(top == bottom);
        CHECK((cell.glyph == " " ? cell.background : cell.foreground) == top);
      }
    }
  }
}
