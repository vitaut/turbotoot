#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <tuple>

#include "core/async_runner.h"
#include "core/image.h"
#include "core/session.h"
#include "ui/tv.h"

namespace turbotoot::ui {

// Whether avatars and custom emojis are drawn as pictures (true) or replaced
// by text, for terminals that cannot show them well.
bool showImages();
void setShowImages(bool show);

// How pictures are drawn: with block characters, finer ones showing more
// detail in terminals that draw them, or with the terminal's own pixels.
enum class PictureStyle { Halves, Quadrants, Sextants, Octants, Pixels };
PictureStyle pictureStyle();
void setPictureStyle(PictureStyle style);

// Whether the terminal shows pixels: it speaks the Kitty graphics protocol
// with Unicode placeholders, as kitty and Ghostty do.
bool terminalShowsPixels();

// The size, in pixels per side, that downloaded images need for the
// terminal to show avatars pixel for pixel.
int pixelImageSize();

// A picture ready to be drawn: block art, or an image in the terminal that
// it shows in place of placeholder characters.
struct Picture {
  image::BlockArt blocks;     // Drawn if imageId is 0.
  std::uint32_t imageId = 0;  // The terminal's image.
  int columns = 0;
  int rows = 0;
  vga::Color background = vga::Black;
};

// Draws row `row` of `picture` into `buffer` starting at column `x`. Unlike
// moveStr, this draws characters that the C library does not know yet.
void drawPictureRow(TDrawBuffer& buffer, int x, const Picture& picture, int row);

// Pictures of the session's downloaded images, by size.
class ArtCache {
 public:
  // `changed` is called when a picture that was missing becomes available.
  ArtCache(Session& session, AsyncRunner& runner, std::function<void()> changed);

  ArtCache(const ArtCache&) = delete;
  ArtCache& operator=(const ArtCache&) = delete;

  // Returns the picture at `url` scaled to `columns` x `rows` cells, with
  // `background` showing through its transparent parts, starting its
  // download if needed. Returns null until it is available or if images are
  // turned off.
  const Picture* get(const std::string& url, int columns, int rows, vga::Color background);

  // Returns `image`, which `name` stands for, drawn in `style`.
  const Picture* get(const std::string& name, const image::Image& image, int columns, int rows,
                     vga::Color background, PictureStyle style);

  // Forgets all pictures and deletes the terminal's images. Call before
  // Turbo Vision restores the screen.
  void clear();

 private:
  using Key = std::tuple<std::string, int, int, PictureStyle, image::Palette, vga::Color>;
  using ImageKey = std::tuple<std::string, int, int>;
  // A terminal image, or none while it is being prepared or if that failed.
  using TerminalImage = std::optional<std::uint32_t>;

  // Returns the terminal's copy of `image` for a box of `columns` x `rows`,
  // starting to prepare it in the background if there is none yet.
  TerminalImage terminalImage(const std::string& name, const image::Image& image, int columns, int rows);

  Session& session_;
  AsyncRunner& runner_;
  std::function<void()> changed_;
  std::map<Key, Picture, std::less<>> cache_;
  std::map<ImageKey, TerminalImage, std::less<>> terminalImages_;
  std::uint32_t lastImageId_ = 0;
  unsigned generation_ = 0;  // Incremented by clear().
};

}  // namespace turbotoot::ui
