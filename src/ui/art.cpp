#include "ui/art.h"

#include <cstddef>

#include "ui/theme.h"

namespace turbotoot::ui {
namespace {

bool imagesEnabled = true;
image::Blocks blocksInUse = image::Blocks::Halves;

// TDrawBuffer keeps its cells to itself. Pictures are written straight into
// them because moveStr draws "\uFFFD" for characters that the C library does
// not know yet, like the octants of Unicode 16, which terminals that draw
// octants show one column wide.
struct DrawBufferCells : TDrawBuffer {
  static constexpr TScreenCell* TDrawBuffer::*cells = &DrawBufferCells::data;
  static constexpr std::size_t TDrawBuffer::*size = &DrawBufferCells::capacity;
};

}  // namespace

bool showImages() { return imagesEnabled; }

void setShowImages(bool show) { imagesEnabled = show; }

image::Blocks pictureBlocks() { return blocksInUse; }

void setPictureBlocks(image::Blocks blocks) { blocksInUse = blocks; }

void putGlyph(TDrawBuffer& buffer, int x, std::string_view glyph, TColorAttr color) {
  if (x < 0 || std::size_t(x) >= buffer.*DrawBufferCells::size) return;
  TScreenCell& cell = (buffer.*DrawBufferCells::cells)[x];
  cell.character.initWithMultiByteChar(glyph);
  cell.attribute = color;
}

void drawArtRow(TDrawBuffer& buffer, int x, const image::BlockArt& art, int row) {
  for (int column = 0; column < art.columns(); ++column) {
    const auto& cell = art.cell(column, row);
    // Turbo Vision treats the BIOS attribute 0 (black on black) as "keep the
    // current colour", so solid black is drawn as a space instead.
    const bool solidBlack = cell.foreground == vga::Rgb{} && cell.background == vga::Rgb{};
    putGlyph(buffer, x + column, solidBlack ? " " : cell.glyph,
             solidBlack ? attr(vga::White, vga::Black) : pictureAttr(cell.foreground, cell.background));
  }
}

const image::BlockArt* ArtCache::get(const std::string& url, int columns, int rows, vga::Color background) {
  if (!imagesEnabled || url.empty()) return nullptr;
  // Terminal colours cannot show the rest of the DAC's.
  const image::Palette palette =
      colorMode() == ColorMode::Terminal ? image::Palette::Text : image::Palette::Dac;
  Key key(url, columns, rows, blocksInUse, palette, background);
  if (const auto it = cache_.find(key); it != cache_.end()) return &it->second;
  const image::Image* picture = session_.image(url);
  if (!picture) return nullptr;
  auto art = image::rasterize(*picture, columns, rows, blocksInUse, palette, vga::palette[background]);
  return &cache_.emplace(std::move(key), std::move(art)).first->second;
}

}  // namespace turbotoot::ui
