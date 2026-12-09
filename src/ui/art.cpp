#include "ui/art.h"

#include "ui/theme.h"

namespace turbotoot::ui {
namespace {

bool imagesEnabled = true;

}  // namespace

bool showImages() { return imagesEnabled; }

void setShowImages(bool show) { imagesEnabled = show; }

void drawArtRow(TDrawBuffer& buffer, int x, const image::HalfBlockArt& art, int row,
                vga::Color background) {
  for (int column = 0; column < art.columns(); ++column) {
    const auto cell = art.cell(column, row, background);
    // Turbo Vision treats the BIOS attribute 0 (black on black) as "keep the
    // current colour", so solid black is drawn as a space instead.
    const vga::Rgb black{};
    const bool solidBlack =
        vga::palette256[cell.foreground] == black && vga::palette256[cell.background] == black;
    buffer.moveStr(static_cast<ushort>(x + column), solidBlack ? " " : cell.glyph,
                   solidBlack ? attr(vga::White, vga::Black) : paletteAttr(cell.foreground, cell.background));
  }
}

const image::HalfBlockArt* ArtCache::get(const std::string& url, int columns, int rows) {
  if (!imagesEnabled || url.empty()) return nullptr;
  // Terminal colours cannot show the rest of the 256.
  const image::Palette palette =
      colorMode() == ColorMode::Terminal ? image::Palette::Text : image::Palette::Mode13h;
  const auto key = std::make_tuple(url, columns, rows, palette);
  if (const auto it = cache_.find(key); it != cache_.end()) return &it->second;
  const image::Image* picture = session_.image(url);
  if (!picture) return nullptr;
  return &cache_.emplace(key, image::rasterize(*picture, columns, rows, palette)).first->second;
}

}  // namespace turbotoot::ui
