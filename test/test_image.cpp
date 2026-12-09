#include "core/image.h"

#include <doctest.h>

#include <cstdint>
#include <optional>
#include <tuple>
#include <vector>

using namespace turbotoot;
using namespace turbotoot::image;

namespace {

// 2x2 RGBA PNG: red, blue / half-transparent green, fully transparent.
constexpr std::uint8_t tinyPng[] = {
    0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A, 0x00, 0x00, 0x00, 0x0D, 0x49, 0x48, 0x44,
    0x52, 0x00, 0x00, 0x00, 0x02, 0x00, 0x00, 0x00, 0x02, 0x08, 0x06, 0x00, 0x00, 0x00, 0x72,
    0xB6, 0x0D, 0x24, 0x00, 0x00, 0x00, 0x12, 0x49, 0x44, 0x41, 0x54, 0x78, 0xDA, 0x63, 0xF8,
    0xCF, 0xC0, 0x00, 0x42, 0x60, 0xAA, 0x81, 0x01, 0x08, 0x00, 0x3D, 0x57, 0x05, 0x7C, 0x7B,
    0xCF, 0xBC, 0x57, 0x00, 0x00, 0x00, 0x00, 0x49, 0x45, 0x4E, 0x44, 0xAE, 0x42, 0x60, 0x82};

Image solid(int width, int height, Rgba color) {
  return {width, height, std::vector<Rgba>(std::size_t(width * height), color)};
}

}  // namespace

TEST_CASE("nearest maps colours onto the VGA palette") {
  for (std::size_t i = 0; i < vga::palette.size(); ++i)
    CHECK(vga::nearest(vga::palette[i]) == vga::Color(i));
  CHECK(vga::nearest({250, 250, 90}) == vga::Yellow);
  CHECK(vga::nearest({10, 10, 150}) == vga::Blue);
  CHECK(vga::nearest({160, 90, 20}) == vga::Brown);
  CHECK(vga::nearest({100, 100, 100}) == vga::DarkGray);
  CHECK(vga::nearest({180, 180, 180}) == vga::LightGray);
}

TEST_CASE("dac keeps 6 bits per channel") {
  for (const vga::Rgb& color : vga::palette) CHECK(vga::dac(color) == color);
  CHECK(vga::dac({1, 2, 3}) == vga::Rgb{0, 0, 4});
  CHECK(vga::dac({250, 128, 5}) == vga::Rgb{251, 130, 4});
  int levels = 0;
  for (int v = 0; v < 256; ++v) {
    const vga::Rgb once = vga::dac({std::uint8_t(v), 0, 0});
    CHECK(vga::dac(once) == once);
    if (v == 0 || once != vga::dac({std::uint8_t(v - 1), 0, 0})) ++levels;
  }
  CHECK(levels == 64);
}

TEST_CASE("decode reads PNG pixels as RGBA") {
  std::string error;
  const auto image = decode(tinyPng, &error);
  REQUIRE(image);
  CHECK(image->width == 2);
  CHECK(image->height == 2);
  CHECK(image->at(0, 0) == Rgba{255, 0, 0, 255});
  CHECK(image->at(1, 0) == Rgba{0, 0, 255, 255});
  CHECK(image->at(0, 1) == Rgba{0, 255, 0, 128});
  CHECK(image->at(1, 1).a == 0);
}

TEST_CASE("decode reports invalid data") {
  const std::uint8_t garbage[] = {1, 2, 3, 4};
  std::string error;
  CHECK_FALSE(decode(garbage, &error));
  CHECK_FALSE(error.empty());
  CHECK_FALSE(decode({}));
}

TEST_CASE("encodePng writes what decode reads") {
  const auto image = decode(tinyPng);
  REQUIRE(image);
  const std::vector<std::uint8_t> png = encodePng(*image);
  const auto again = decode(png);
  REQUIRE(again);
  CHECK(again->width == 2);
  CHECK(again->pixels == image->pixels);

  const Image opaque = solid(3, 2, {1, 2, 3, 255});
  const std::vector<std::uint8_t> rgb = encodePng(opaque);
  REQUIRE(rgb.size() > 26);
  CHECK(rgb[25] == 2);  // The IHDR colour type: RGB without alpha.
  CHECK(decode(rgb)->pixels == opaque.pixels);

  CHECK(encodePng(Image{}).empty());
}

TEST_CASE("fitInto shrinks photos and enlarges pixel art by whole numbers") {
  const Image photo = fitInto(solid(400, 200, {9, 9, 9, 255}), 100, 100);
  CHECK(photo.width == 100);
  CHECK(photo.height == 50);
  // A gradient is no pixel art, so it is left to the terminal to enlarge.
  Image gradient = solid(30, 20, {});
  for (std::size_t i = 0; i < gradient.pixels.size(); ++i) gradient.pixels[i] = {std::uint8_t(i), 0, 0, 255};
  const Image small = fitInto(gradient, 100, 100);
  CHECK(small.width == 30);
  CHECK(small.height == 20);

  // A 2x2 checkerboard drawn at 4x: 8x8 pixels.
  Image art = solid(8, 8, {0, 0, 0, 255});
  for (int y = 0; y < 8; ++y)
    for (int x = 0; x < 8; ++x)
      if ((x / 4 + y / 4) % 2) art.pixels[std::size_t(y * 8 + x)] = {255, 255, 255, 255};
  const Image sharp = fitInto(art, 50, 30);
  CHECK(sharp.width == 30);
  CHECK(sharp.height == 30);
  CHECK(sharp.at(14, 0) == Rgba{0, 0, 0, 255});
  CHECK(sharp.at(15, 0) == Rgba{255, 255, 255, 255});
  CHECK(sharp.at(15, 15) == Rgba{0, 0, 0, 255});

  CHECK(fitInto(art, 0, 10).empty());
}

TEST_CASE("resample averages by covered area and ignores transparent colour") {
  Image checker = solid(2, 1, {});
  checker.pixels[0] = {255, 255, 255, 255};
  checker.pixels[1] = {0, 0, 0, 0};  // Transparent black must not darken the result.
  const Image one = resample(checker, 1, 1);
  CHECK(one.at(0, 0) == Rgba{255, 255, 255, 128});

  const Image big = resample(solid(4, 4, {10, 20, 30, 255}), 8, 2);
  CHECK(big.width == 8);
  CHECK(big.height == 2);
  CHECK(big.at(7, 1) == Rgba{10, 20, 30, 255});
}

TEST_CASE("resample averages in linear light") {
  Image stripes = solid(2, 1, {255, 255, 255, 255});
  stripes.pixels[1] = {0, 0, 0, 255};
  // Half the light of white, which is brighter than sRGB 128.
  CHECK(resample(stripes, 1, 1).at(0, 0) == Rgba{188, 188, 188, 255});
}

TEST_CASE("fit keeps the aspect ratio and never upscales") {
  const Image wide = fit(solid(400, 200, {1, 2, 3, 255}), 32, 32);
  CHECK(wide.width == 32);
  CHECK(wide.height == 16);
  const Image small = fit(solid(8, 8, {1, 2, 3, 255}), 32, 32);
  CHECK(small.width == 8);
}

TEST_CASE("block glyphs") {
  CHECK(blockGlyph(Blocks::Halves, 1) == "\u2580");
  CHECK(blockGlyph(Blocks::Halves, 2) == "\u2584");
  CHECK(blockGlyph(Blocks::Quadrants, 9) == "\u259A");
  CHECK(blockGlyph(Blocks::Quadrants, 14) == "\u259F");
  CHECK(blockGlyph(Blocks::Sextants, 1) == "\U0001FB00");
  CHECK(blockGlyph(Blocks::Sextants, 21) == "\u258C");
  CHECK(blockGlyph(Blocks::Sextants, 22) == "\U0001FB14");
  CHECK(blockGlyph(Blocks::Sextants, 62) == "\U0001FB3B");
  CHECK(blockGlyph(Blocks::Octants, 4) == "\U0001CD00");
  CHECK(blockGlyph(Blocks::Octants, 0x0F) == "\u2580");
  CHECK(blockGlyph(Blocks::Octants, 0xC0) == "\u2582");
  CHECK(blockGlyph(Blocks::Octants, 254) == "\U0001CDE5");
  CHECK(blockGlyph(Blocks::Octants, 0x01).empty());
  for (const Blocks blocks : {Blocks::Halves, Blocks::Quadrants, Blocks::Sextants, Blocks::Octants}) {
    const auto [columns, rows] = pixelsPerCell(blocks);
    const unsigned full = (1u << (columns * rows)) - 1;
    CHECK(blockGlyph(blocks, full + 1).empty());
    for (unsigned pattern = 0; pattern <= full; ++pattern)
      CHECK((!blockGlyph(blocks, pattern).empty() || !blockGlyph(blocks, full & ~pattern).empty()));
  }
}

TEST_CASE("rasterize turns pixel pairs into half blocks") {
  Image art = solid(2, 4, {});
  art.pixels[0] = {255, 255, 85, 255};  // (0,0) yellow
  art.pixels[2] = {0, 0, 170, 255};     // (0,1) blue
  art.pixels[3] = {255, 255, 255, 255}; // (1,1) white
  art.pixels[4] = {170, 0, 0, 255};     // (0,2) red
  art.pixels[6] = {170, 0, 0, 255};     // (0,3) red
  const vga::Rgb cyan = vga::palette[vga::Cyan];
  const BlockArt cells = rasterize(art, 2, 2, Blocks::Halves, Palette::Text, cyan);
  REQUIRE(cells.columns() == 2);
  REQUIRE(cells.rows() == 2);

  const auto& topLeft = cells.cell(0, 0);
  CHECK(topLeft.glyph == "\u2580");
  CHECK(topLeft.foreground == vga::palette[vga::Yellow]);
  CHECK(topLeft.background == vga::palette[vga::Blue]);

  const auto& topRight = cells.cell(1, 0);
  CHECK(topRight.glyph == "\u2584");
  CHECK(topRight.foreground == vga::palette[vga::White]);
  CHECK(topRight.background == cyan);

  const auto& bottomLeft = cells.cell(0, 1);
  CHECK(bottomLeft.glyph == "\u2588");
  CHECK(bottomLeft.foreground == vga::palette[vga::Red]);

  const auto& empty = cells.cell(1, 1);
  CHECK(empty.glyph == " ");
  CHECK(empty.background == cyan);
}

TEST_CASE("rasterize puts the brighter colour in the foreground") {
  Image art = solid(1, 2, {});
  art.pixels[0] = {0, 0, 170, 255};    // Dark blue on top.
  art.pixels[1] = {255, 255, 85, 255};  // Yellow below.
  const auto cell = rasterize(art, 1, 1, Blocks::Halves, Palette::Text, {}).cell(0, 0);
  CHECK(cell.glyph == "\u2584");
  CHECK(cell.foreground == vga::palette[vga::Yellow]);
  CHECK(cell.background == vga::palette[vga::Blue]);
}

TEST_CASE("fitPixels centres images that do not fill the box") {
  const Pixels pixels = fitPixels(solid(16, 16, {255, 255, 255, 255}), 8, 2, Blocks::Halves);
  // A square image in an 8x4 pixel box becomes 4x4 pixels starting at column 2.
  REQUIRE(pixels.width == 8);
  REQUIRE(pixels.height == 4);
  CHECK_FALSE(pixels.at(1, 0));
  CHECK(pixels.at(2, 0) == vga::Rgb{255, 255, 255});
  CHECK(pixels.at(5, 3) == vga::Rgb{255, 255, 255});
  CHECK_FALSE(pixels.at(6, 3));
  CHECK(rasterize(Image{}, 8, 4, Blocks::Halves, Palette::Dac, {}).empty());
}

TEST_CASE("fitPixels keeps pictures square with every kind of block") {
  // Square pictures in a 10x5 cell box, whose cells are twice as tall as wide.
  const Image photo = solid(30, 30, {1, 2, 3, 255});
  for (const auto& [blocks, width, height] : {std::tuple{Blocks::Halves, 10, 10},
                                              std::tuple{Blocks::Quadrants, 20, 10},
                                              std::tuple{Blocks::Sextants, 20, 15},
                                              std::tuple{Blocks::Octants, 20, 20}}) {
    const Pixels pixels = fitPixels(photo, 10, 5, blocks);
    CHECK(pixels.width == width);
    CHECK(pixels.height == height);
    CHECK(pixels.at(0, 0));
    CHECK(pixels.at(width - 1, height - 1));
  }
}

TEST_CASE("pictures use the colours of the DAC") {
  Image art = solid(1, 2, {});
  art.pixels[0] = {250, 128, 5, 255};   // Orange, which text mode lacks.
  art.pixels[1] = {255, 255, 85, 255};  // Yellow.
  const auto cell = rasterize(art, 1, 1, Blocks::Halves, Palette::Dac, {}).cell(0, 0);
  CHECK(cell.glyph == "\u2580");
  CHECK(cell.foreground == vga::dac({250, 128, 5}));
  CHECK(cell.background == vga::palette[vga::Yellow]);
  const auto text = rasterize(art, 1, 1, Blocks::Halves, Palette::Text, {}).cell(0, 0);
  CHECK(vga::palette[vga::nearest(text.foreground)] == text.foreground);
}

TEST_CASE("drawBlocks picks the closest pattern and pair of colours") {
  const vga::Rgb white = vga::palette[vga::White], blue = vga::palette[vga::Blue];
  const vga::Rgb yellow = vga::palette[vga::Yellow], red{200, 30, 30};
  Pixels quadrants{2, 2, {white, blue, blue, white}};
  auto cell = drawBlocks(quadrants, Blocks::Quadrants, Palette::Dac, {}).cell(0, 0);
  CHECK(cell.glyph == "\u259A");
  CHECK(cell.foreground == white);
  CHECK(cell.background == blue);

  // Three colours: the two reds share one, close to both.
  quadrants.colors = {white, red, vga::Rgb{220, 30, 30}, red};
  cell = drawBlocks(quadrants, Blocks::Quadrants, Palette::Dac, {}).cell(0, 0);
  CHECK(cell.glyph == "\u2598");
  CHECK(cell.foreground == white);
  CHECK(cell.background.r > 190);
  CHECK(cell.background.r < 230);

  // Transparent pixels show the background, behind the picture.
  quadrants.colors = {std::nullopt, yellow, yellow, yellow};
  cell = drawBlocks(quadrants, Blocks::Quadrants, Palette::Text, blue).cell(0, 0);
  CHECK(cell.glyph == "\u259F");
  CHECK(cell.foreground == yellow);
  CHECK(cell.background == blue);

  // Unicode has no octant for the top-left pixel alone, but has one for the rest.
  Pixels octants{2, 4, std::vector<std::optional<vga::Rgb>>(8, vga::Rgb{})};
  octants.colors[0] = white;
  cell = drawBlocks(octants, Blocks::Octants, Palette::Dac, {}).cell(0, 0);
  CHECK(cell.glyph == blockGlyph(Blocks::Octants, 0xFE));
  CHECK(cell.foreground == vga::Rgb{});
  CHECK(cell.background == white);
}

TEST_CASE("pixel art stays sharp") {
  // A 2x2 checkerboard drawn 4 times larger, as the demo's pictures are.
  const Rgba white{255, 255, 255, 255}, blue{0, 0, 170, 255};
  Image art = solid(8, 8, white);
  for (int y = 0; y < 8; ++y)
    for (int x = 0; x < 8; ++x)
      if ((x / 4 + y / 4) % 2 == 1) art.pixels[std::size_t(y * 8 + x)] = blue;
  CHECK(pixelArtScale(art) == 4);
  CHECK(pixelArtScale(solid(6, 4, {1, 2, 3, 255})) == 2);
  Image photo = art;
  photo.pixels[1] = {254, 255, 255, 255};
  CHECK(pixelArtScale(photo) == 1);

  auto checker = [&](const Pixels& pixels, int left, int top, int stepX, int stepY) {
    for (int y = 0; y < pixels.height; ++y) {
      for (int x = 0; x < pixels.width; ++x) {
        const int ax = x - left, ay = y - top;
        if (ax < 0 || ay < 0 || ax >= 2 * stepX || ay >= 2 * stepY) {
          CHECK_FALSE(pixels.at(x, y));
        } else {
          const bool isBlue = (ax / stepX + ay / stepY) % 2 == 1;
          CHECK(pixels.at(x, y) == (isBlue ? vga::Rgb{0, 0, 170} : vga::Rgb{255, 255, 255}));
        }
      }
    }
  };
  // In a 5x6 pixel box, scaling by 2.5 would blur it; it is drawn twice as large.
  checker(fitPixels(art, 5, 3, Blocks::Halves), 0, 1, 2, 2);
  // Quadrant pixels are twice as tall as wide, so art pixels become 4x2 of them.
  checker(fitPixels(art, 5, 3, Blocks::Quadrants), 1, 1, 4, 2);

  // Sextant pixels are 3:4, so 8x8 art would need 32x24 of them to stay
  // square. It is enlarged unevenly instead, but without blending colours.
  Image fine = solid(32, 32, white);
  for (int y = 0; y < 32; ++y)
    for (int x = 0; x < 32; ++x)
      if ((x / 4 + y / 4) % 2 == 1) fine.pixels[std::size_t(y * 32 + x)] = blue;
  const Pixels sextants = fitPixels(fine, 10, 5, Blocks::Sextants);
  CHECK(sextants.width == 20);
  CHECK(sextants.height == 15);
  for (const auto& color : sextants.colors)
    CHECK((color == vga::Rgb{0, 0, 170} || color == vga::Rgb{255, 255, 255}));
}

TEST_CASE("photos are sharpened after shrinking") {
  // A dark square in a gray photo, not aligned to anything.
  Image photo = solid(40, 40, {160, 160, 160, 255});
  for (int y = 17; y < 23; ++y)
    for (int x = 17; x < 23; ++x) photo.pixels[std::size_t(y * 40 + x)] = {20, 20, 20, 255};
  CHECK(pixelArtScale(photo) == 1);
  const Image blurred = resample(photo, 10, 10);
  const Pixels pixels = fitPixels(photo, 10, 5, Blocks::Halves);
  CHECK(pixels.at(4, 4)->r < blurred.at(4, 4).r);
  CHECK(pixels.at(0, 0)->r == 160);
}
