#pragma once

#include <map>
#include <string>
#include <tuple>

#include "core/image.h"
#include "core/session.h"
#include "ui/tv.h"

namespace turbotoot::ui {

// Whether avatars and custom emojis are drawn as half-block pictures (true)
// or replaced by text, for terminals that cannot show them well.
bool showImages();
void setShowImages(bool show);

// Draws row `row` of `art` into `buffer` starting at column `x`, with
// `background` showing through transparent pixels.
void drawArtRow(TDrawBuffer& buffer, int x, const image::HalfBlockArt& art, int row,
                vga::Color background);

// Half-block renderings of the session's downloaded images, by size.
class ArtCache {
 public:
  explicit ArtCache(Session& session) : session_(session) {}

  // Returns the picture at `url` scaled to `columns` x `rows` cells, starting
  // its download if needed. Returns null until it is available or if images
  // are turned off.
  const image::HalfBlockArt* get(const std::string& url, int columns, int rows);

 private:
  Session& session_;
  std::map<std::tuple<std::string, int, int, image::Palette>, image::HalfBlockArt, std::less<>> cache_;
};

}  // namespace turbotoot::ui
