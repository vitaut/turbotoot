#include "ui/desktop.hpp"

#include <fmt/format.h>

#include <algorithm>

#include "core/text_layout.hpp"
#include "core/unicode.hpp"
#include "ui/theme.hpp"

namespace turbotoot::ui {

Banner::Banner(const TRect& bounds) : TBackground(bounds, ' ') {}

void Banner::draw() {
  TDrawBuffer b;
  b.moveChar(0, ' ', attr(colors::desktop), size.x);
  if (size.y > 1) writeLine(0, 1, size.x, size.y - 1, b);

  if (size.x > 2) b.moveChar(1, '\xC4', attr(colors::bannerLine), size.x - 2);  // ─
  const std::string title = fmt::format(" turbotoot {} ", TURBOTOOT_VERSION);
  const int titleWidth = unicode::displayWidth(title);
  const int titleLeft = std::max(0, (size.x - titleWidth) / 2);
  b.moveStr(ushort(titleLeft), title, attr(colors::bannerTitle));
  if (!message_.empty()) {
    // Messages go to the right of the title, or over it on narrow screens.
    const int room = std::max(size.x - (titleLeft + titleWidth) - 3, 0);
    const int available = room >= 20 ? room : size.x - 4;
    const std::string text = " " + text::truncate(message_, available - 2) + " ";
    const int left = size.x - 2 - unicode::displayWidth(text);
    b.moveStr(ushort(std::max(left, 1)), text, attr(error_ ? colors::bannerError : colors::bannerInfo));
  }
  writeLine(0, 0, size.x, 1, b);
}

void Banner::setMessage(std::string text, bool error) {
  message_ = std::move(text);
  error_ = error;
  drawView();
}

void Banner::clearMessage() {
  message_.clear();
  drawView();
}

Desktop::Desktop(const TRect& bounds) : TDeskInit(&Desktop::createBanner), TDeskTop(bounds) {}

TBackground* Desktop::createBanner(TRect bounds) { return new Banner(bounds); }

}  // namespace turbotoot::ui
