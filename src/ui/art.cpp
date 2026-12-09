#include "ui/art.h"

#include <tvision/internal/conctl.h>

#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <string_view>
#include <vector>

#include "core/kitty.h"
#include "ui/theme.h"

namespace turbotoot::ui {
namespace {

bool imagesEnabled = true;
PictureStyle styleInUse = PictureStyle::Halves;

// TDrawBuffer keeps its cells to itself. Pictures are written straight into
// them because moveStr draws "\uFFFD" for characters that the C library does
// not know yet, like the octants of Unicode 16, which terminals that draw
// octants show one column wide.
struct DrawBufferCells : TDrawBuffer {
  static constexpr TScreenCell* TDrawBuffer::*cells = &DrawBufferCells::data;
  static constexpr std::size_t TDrawBuffer::*size = &DrawBufferCells::capacity;
};

TScreenCell* cellAt(TDrawBuffer& buffer, int x) {
  if (x < 0 || std::size_t(x) >= buffer.*DrawBufferCells::size) return nullptr;
  return &(buffer.*DrawBufferCells::cells)[x];
}

std::string_view variable(const char* name) {
  const char* value = std::getenv(name);
  return value ? value : "";
}

// The size of a character cell in pixels, guessed if the terminal does not
// say.
TPoint cellPixels() {
  const TPoint size = tvision::ConsoleCtl::getInstance().getFontSize();
  return size.x > 0 && size.y > 0 ? size : TPoint{10, 20};
}

// Writes `commands` to the terminal. Turbo Vision has written all of its
// output by the time the UI thread runs anything else, so the two never mix.
void writeToTerminal(std::string_view commands) {
  tvision::ConsoleCtl::getInstance().write(commands.data(), commands.size());
}

image::Palette palette() {
  // Terminal colours cannot show the rest of the DAC's.
  return colorMode() == ColorMode::Terminal ? image::Palette::Text : image::Palette::Dac;
}

image::Blocks blocksOf(PictureStyle style) {
  switch (style) {
    case PictureStyle::Halves: return image::Blocks::Halves;
    case PictureStyle::Quadrants: return image::Blocks::Quadrants;
    case PictureStyle::Sextants: return image::Blocks::Sextants;
    case PictureStyle::Octants: return image::Blocks::Octants;
    case PictureStyle::Pixels: break;
  }
  return image::Blocks::Halves;
}

// Puts `glyph` into column `x` of `buffer`.
void putGlyph(TDrawBuffer& buffer, int x, std::string_view glyph, TColorAttr color) {
  if (TScreenCell* cell = cellAt(buffer, x)) {
    cell->character.initWithMultiByteChar(glyph);
    cell->attribute = color;
  }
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

}  // namespace

bool showImages() { return imagesEnabled; }

void setShowImages(bool show) { imagesEnabled = show; }

PictureStyle pictureStyle() { return styleInUse; }

void setPictureStyle(PictureStyle style) { styleInUse = style; }

bool terminalShowsPixels() {
  static const bool shows = kitty::showsPlaceholders(
      {variable("TERM"), variable("TERM_PROGRAM"), variable("COLORTERM"),
       std::getenv("TMUX") != nullptr || std::getenv("STY") != nullptr});
  return shows;
}

int pixelImageSize() {
  // Avatars, 10 x 5 cells, are the largest pictures there are many of; the
  // terminal enlarges the few larger ones.
  const TPoint cell = cellPixels();
  return std::clamp(std::max(10 * cell.x, 5 * cell.y), Session::defaultImageSize, 512);
}

void drawPictureRow(TDrawBuffer& buffer, int x, const Picture& picture, int row) {
  if (picture.imageId == 0) {
    if (row < picture.blocks.rows()) drawArtRow(buffer, x, picture.blocks, row);
    return;
  }
  if (row >= picture.rows) return;
  const vga::Rgb id = kitty::imageColor(picture.imageId);
  TColorAttr color = attr(vga::White, picture.background);
  color.setForeground(TColorRGB(id.r, id.g, id.b));
  for (int column = 0; column < picture.columns; ++column) {
    if (TScreenCell* cell = cellAt(buffer, x + column)) {
      cell->character.initWithMultiByteChar(kitty::placeholder);
      cell->character.appendZeroWidthChar(kitty::diacritic(row));
      cell->character.appendZeroWidthChar(kitty::diacritic(column));
      cell->attribute = color;
    }
  }
}

ArtCache::ArtCache(Session& session, AsyncRunner& runner, std::function<void()> changed)
    : session_(session), runner_(runner), changed_(std::move(changed)) {}

const Picture* ArtCache::get(const std::string& url, int columns, int rows, vga::Color background) {
  if (!imagesEnabled || url.empty()) return nullptr;
  const image::Image* picture = session_.image(url);
  if (!picture) return nullptr;
  return get(url, *picture, columns, rows, background, styleInUse);
}

const Picture* ArtCache::get(const std::string& name, const image::Image& image, int columns, int rows,
                             vga::Color background, PictureStyle style) {
  Key key(name, columns, rows, style, palette(), background);
  if (const auto it = cache_.find(key); it != cache_.end()) return &it->second;
  Picture picture{{}, 0, columns, rows, background};
  switch (style) {
    case PictureStyle::Halves:
    case PictureStyle::Quadrants:
    case PictureStyle::Sextants:
    case PictureStyle::Octants:
      picture.blocks = image::rasterize(image, columns, rows, blocksOf(style), palette(), vga::palette[background]);
      break;
    case PictureStyle::Pixels: {
      const TerminalImage id = terminalImage(name, image, columns, rows);
      if (!id) return nullptr;
      picture.imageId = *id;
      break;
    }
  }
  return &cache_.emplace(std::move(key), std::move(picture)).first->second;
}

ArtCache::TerminalImage ArtCache::terminalImage(const std::string& name, const image::Image& image,
                                                int columns, int rows) {
  const auto [it, inserted] = terminalImages_.try_emplace(ImageKey(name, columns, rows));
  if (inserted) {
    // The terminal shows the image pixel for pixel if it fills the box.
    const TPoint cell = cellPixels();
    runner_.submit(
        [image, width = columns * cell.x, height = rows * cell.y] {
          return image::encodePng(image::fitInto(image, width, height));
        },
        [this, key = it->first, generation = generation_](Result<std::vector<std::uint8_t>> png) {
          if (generation != generation_ || !png || png.value().empty()) return;
          lastImageId_ = lastImageId_ % kitty::maxImageId + 1;
          writeToTerminal(kitty::transmit(lastImageId_, png.value(), std::get<1>(key), std::get<2>(key)));
          terminalImages_[key] = lastImageId_;
          if (changed_) changed_();
        },
        Priority::Background);
  }
  return it->second;
}

void ArtCache::clear() {
  std::string commands;
  for (const auto& [key, id] : terminalImages_)
    if (id) commands += kitty::erase(*id);
  if (!commands.empty()) writeToTerminal(commands);
  terminalImages_.clear();
  cache_.clear();
  ++generation_;
}

}  // namespace turbotoot::ui
