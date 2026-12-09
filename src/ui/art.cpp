#include "ui/art.hpp"

#include "ui/theme.hpp"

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
    buffer.moveStr(static_cast<ushort>(x + column), cell.glyph,
                   attr(cell.foreground, cell.background));
  }
}

const image::HalfBlockArt* ArtCache::get(const std::string& url, int columns, int rows) {
  if (!imagesEnabled || url.empty()) return nullptr;
  const auto key = std::make_tuple(url, columns, rows);
  if (const auto it = cache_.find(key); it != cache_.end()) return &it->second;
  const image::Image* picture = session_.image(url);
  if (!picture) return nullptr;
  return &cache_.emplace(key, image::rasterize(*picture, columns, rows)).first->second;
}

}  // namespace turbotoot::ui
