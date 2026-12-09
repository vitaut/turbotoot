#include "core/image.h"

#include <doctest.h>

#include <cstdint>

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

TEST_CASE("the mode 13h palette") {
  for (std::size_t i = 0; i < vga::palette.size(); ++i) CHECK(vga::palette256[i] == vga::palette[i]);
  CHECK(vga::palette256[16] == vga::Rgb{0, 0, 0});
  CHECK(vga::palette256[31] == vga::Rgb{255, 255, 255});
  CHECK(vga::palette256[32] == vga::Rgb{0, 0, 255});
  CHECK(vga::palette256[40] == vga::Rgb{255, 0, 0});
  CHECK(vga::palette256[42] == vga::Rgb{255, 125, 0});
  CHECK(vga::palette256[44] == vga::Rgb{255, 255, 0});
  CHECK(vga::palette256[48] == vga::Rgb{0, 255, 0});
  CHECK(vga::palette256[52] == vga::Rgb{0, 255, 255});
  CHECK(vga::palette256[104] == vga::Rgb{0, 0, 113});
  CHECK(vga::palette256[112] == vga::Rgb{113, 0, 0});
  CHECK(vga::palette256[247] == vga::Rgb{45, 49, 65});
  for (std::size_t i = 248; i < 256; ++i) CHECK(vga::palette256[i] == vga::Rgb{});
}

TEST_CASE("nearest256 finds colours the text mode palette lacks") {
  for (const vga::Rgb& color : vga::palette256) CHECK(vga::palette256[vga::nearest256(color)] == color);
  CHECK(vga::nearest256(vga::palette[vga::Yellow]) == vga::Yellow);
  CHECK(vga::nearest256({250, 128, 5}) == 42);
  CHECK(vga::nearest256({120, 120, 120}) >= 16);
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

TEST_CASE("fit keeps the aspect ratio and never upscales") {
  const Image wide = fit(solid(400, 200, {1, 2, 3, 255}), 32, 32);
  CHECK(wide.width == 32);
  CHECK(wide.height == 16);
  const Image small = fit(solid(8, 8, {1, 2, 3, 255}), 32, 32);
  CHECK(small.width == 8);
}

TEST_CASE("rasterize turns pixel pairs into half blocks") {
  Image art = solid(2, 4, {});
  art.pixels[0] = {255, 255, 85, 255};  // (0,0) yellow
  art.pixels[2] = {0, 0, 170, 255};     // (0,1) blue
  art.pixels[3] = {255, 255, 255, 255}; // (1,1) white
  art.pixels[4] = {170, 0, 0, 255};     // (0,2) red
  art.pixels[6] = {170, 0, 0, 255};     // (0,3) red
  const HalfBlockArt cells = rasterize(art, 2, 2, Palette::Text);
  REQUIRE(cells.columns() == 2);
  REQUIRE(cells.rows() == 2);

  const auto topLeft = cells.cell(0, 0, vga::Black);
  CHECK(topLeft.glyph == "\u2580");
  CHECK(topLeft.foreground == vga::Yellow);
  CHECK(topLeft.background == vga::Blue);

  const auto topRight = cells.cell(1, 0, vga::Cyan);
  CHECK(topRight.glyph == "\u2584");
  CHECK(topRight.foreground == vga::White);
  CHECK(topRight.background == vga::Cyan);

  const auto bottomLeft = cells.cell(0, 1, vga::Black);
  CHECK(bottomLeft.glyph == "\u2588");
  CHECK(bottomLeft.foreground == vga::Red);

  const auto empty = cells.cell(1, 1, vga::Magenta);
  CHECK(empty.glyph == " ");
  CHECK(empty.background == vga::Magenta);
}

TEST_CASE("rasterize puts the brighter colour in the foreground") {
  Image art = solid(1, 2, {});
  art.pixels[0] = {0, 0, 170, 255};    // Dark blue on top.
  art.pixels[1] = {255, 255, 85, 255};  // Yellow below.
  const auto cell = rasterize(art, 1, 1, Palette::Text).cell(0, 0, vga::Black);
  CHECK(cell.glyph == "\u2584");
  CHECK(cell.foreground == vga::Yellow);
  CHECK(cell.background == vga::Blue);
}

TEST_CASE("rasterize centres images that do not fill the box") {
  const HalfBlockArt cells = rasterize(solid(16, 16, {255, 255, 255, 255}), 8, 2, Palette::Mode13h);
  // A square image in an 8x4 pixel box becomes 4x4 pixels starting at column 2.
  CHECK(cells.pixel(1, 0) == HalfBlockArt::transparent);
  CHECK(cells.pixel(2, 0) == vga::White);
  CHECK(cells.pixel(5, 3) == vga::White);
  CHECK(cells.pixel(6, 3) == HalfBlockArt::transparent);
  CHECK(rasterize(Image{}, 8, 4, Palette::Mode13h).empty());
}

TEST_CASE("rasterize can use all 256 colours") {
  Image art = solid(1, 2, {});
  art.pixels[0] = {250, 128, 5, 255};   // Orange, which text mode lacks.
  art.pixels[1] = {255, 255, 85, 255};  // Yellow.
  const auto cell = rasterize(art, 1, 1, Palette::Mode13h).cell(0, 0, vga::Blue);
  CHECK(cell.glyph == "\u2580");
  CHECK(cell.foreground == 42);
  CHECK(cell.background == vga::Yellow);
  CHECK(rasterize(art, 1, 1, Palette::Text).pixel(0, 0) < 16);
}

TEST_CASE("pixel art stays sharp") {
  // A 2x2 checkerboard drawn 4 times larger, as the demo's pictures are.
  Image art = solid(8, 8, {255, 255, 255, 255});
  for (int y = 0; y < 8; ++y)
    for (int x = 0; x < 8; ++x)
      if ((x / 4 + y / 4) % 2 == 1) art.pixels[std::size_t(y * 8 + x)] = {0, 0, 170, 255};
  CHECK(pixelArtScale(art) == 4);
  CHECK(pixelArtScale(solid(6, 4, {1, 2, 3, 255})) == 2);
  Image photo = art;
  photo.pixels[1] = {254, 255, 255, 255};
  CHECK(pixelArtScale(photo) == 1);

  // In a 5x5 box, scaling by 2.5 would blur it; it is drawn twice as large.
  const HalfBlockArt cells = rasterize(art, 5, 3, Palette::Mode13h);
  CHECK(cells.pixel(0, 0) == HalfBlockArt::transparent);
  for (int y = 0; y < 4; ++y)
    for (int x = 0; x < 4; ++x)
      CHECK(cells.pixel(x, y + 1) == ((x / 2 + y / 2) % 2 == 1 ? vga::Blue : vga::White));
  CHECK(cells.pixel(4, 1) == HalfBlockArt::transparent);
  CHECK(cells.pixel(0, 5) == HalfBlockArt::transparent);
}
