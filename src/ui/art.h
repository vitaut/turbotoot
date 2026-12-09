#pragma once

#include <map>
#include <string>
#include <string_view>
#include <tuple>

#include "core/image.h"
#include "core/session.h"
#include "ui/tv.h"

namespace turbotoot::ui {

// Whether avatars and custom emojis are drawn as block pictures (true) or
// replaced by text, for terminals that cannot show them well.
bool showImages();
void setShowImages(bool show);

// The characters pictures are drawn with. Finer blocks show more detail but
// need a terminal that draws them.
image::Blocks pictureBlocks();
void setPictureBlocks(image::Blocks blocks);

// Puts the block character `glyph` into column `x` of `buffer`. Unlike
// moveStr, this draws characters that the C library does not know yet.
void putGlyph(TDrawBuffer& buffer, int x, std::string_view glyph, TColorAttr color);

// Draws row `row` of `art` into `buffer` starting at column `x`.
void drawArtRow(TDrawBuffer& buffer, int x, const image::BlockArt& art, int row);

// Block renderings of the session's downloaded images, by size.
class ArtCache {
 public:
  explicit ArtCache(Session& session) : session_(session) {}

  // Returns the picture at `url` scaled to `columns` x `rows` cells, with
  // `background` showing through its transparent parts, starting its
  // download if needed. Returns null until it is available or if images are
  // turned off.
  const image::BlockArt* get(const std::string& url, int columns, int rows, vga::Color background);

 private:
  using Key = std::tuple<std::string, int, int, image::Blocks, image::Palette, vga::Color>;

  Session& session_;
  std::map<Key, image::BlockArt, std::less<>> cache_;
};

}  // namespace turbotoot::ui
