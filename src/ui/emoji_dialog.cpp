#include "ui/emoji_dialog.hpp"

#include <fmt/format.h>

#include <algorithm>

#include "core/text_layout.hpp"
#include "core/unicode.hpp"
#include "ui/commands.hpp"
#include "ui/theme.hpp"

namespace turbotoot::ui {
namespace {

constexpr int imageColumns = 8, imageRows = 4;
constexpr int imageCellWidth = 10, imageCellHeight = imageRows + 1;
constexpr int textCellWidth = 19;
constexpr int previewColumns = 16, previewRows = 8;

const std::string& imageUrl(const mastodon::CustomEmoji& emoji) {
  return emoji.staticUrl.empty() ? emoji.url : emoji.staticUrl;
}

// Picture plus label checkbox that tells the dialog when it is toggled.
class ImageToggle : public TCheckBoxes {
 public:
  using TCheckBoxes::TCheckBoxes;

  void press(int item) override {
    TCheckBoxes::press(item);
    message(owner, evBroadcast, cmEmojiImagesToggled, this);
  }
};

}  // namespace

EmojiSearchLine::EmojiSearchLine(const TRect& bounds) : TInputLine(bounds, 64) {}

std::string EmojiSearchLine::text() const { return data ? std::string(data) : std::string(); }

void EmojiSearchLine::handleEvent(TEvent& event) {
  if (event.what == evKeyDown && grid) {
    switch (event.keyDown.keyCode) {
      case kbUp:
      case kbDown:
      case kbPgUp:
      case kbPgDn:
        grid->handleEvent(event);
        return;
      default: break;
    }
  }
  TInputLine::handleEvent(event);
  if (std::string current = text(); current != last_) {
    last_ = std::move(current);
    message(owner, evBroadcast, cmEmojiQueryChanged, this);
  }
}

EmojiGrid::EmojiGrid(const TRect& bounds, TScrollBar* scrollBar, Session& session, ArtCache& art)
    : TView(bounds), session_(session), art_(art), scrollBar_(scrollBar), images_(showImages()) {
  options |= ofSelectable | ofFirstClick;
  eventMask |= evBroadcast | evMouseWheel;
  helpCtx = hcEmojiPicker;
  setQuery("");
}

int EmojiGrid::cellWidth() const { return images_ ? imageCellWidth : textCellWidth; }

int EmojiGrid::cellHeight() const { return images_ ? imageCellHeight : 1; }

int EmojiGrid::columns() const { return std::max(size.x / cellWidth(), 1); }

int EmojiGrid::visibleRows() const { return std::max(size.y / cellHeight(), 1); }

int EmojiGrid::totalRows() const { return (int(matches_.size()) + columns() - 1) / columns(); }

const mastodon::CustomEmoji* EmojiGrid::selected() const {
  if (selected_ >= int(matches_.size())) return nullptr;
  return &session_.emojis()[matches_[std::size_t(selected_)]];
}

void EmojiGrid::setQuery(std::string_view query) {
  query_ = query;
  matches_ = session_.emojis().search(query_);
  selected_ = 0;
  topRow_ = 0;
  updateScrollBar();
  drawView();
  message(owner, evBroadcast, cmSelectionChanged, this);
}

void EmojiGrid::setShowImages(bool show) {
  images_ = show;
  ensureVisible();
  drawView();
  message(owner, evBroadcast, cmSelectionChanged, this);
}

void EmojiGrid::draw() {
  TDrawBuffer b;
  for (int y = 0; y < size.y; ++y) {
    b.moveChar(0, ' ', attr(colors::panel), ushort(size.x));
    const int row = topRow_ + y / cellHeight();
    for (int column = 0; column < columns(); ++column) {
      const int index = row * columns() + column;
      if (index >= int(matches_.size())) break;
      drawCell(b, index, column * cellWidth(), y % cellHeight());
    }
    writeLine(0, short(y), short(size.x), 1, b);
  }
  if (matches_.empty()) {
    const std::string_view text =
        session_.emojis().empty() ? "This instance has no custom emojis (yet)." : "No emoji match.";
    b.moveChar(0, ' ', attr(colors::panel), ushort(size.x));
    b.moveStr(1, text, attr(colors::panel));
    writeLine(0, short(std::min(1, size.y - 1)), short(size.x), 1, b);
  }
}

void EmojiGrid::drawCell(TDrawBuffer& b, int index, int x, int line) {
  const mastodon::CustomEmoji& emoji = session_.emojis()[matches_[std::size_t(index)]];
  const bool isSelected = index == selected_;
  const bool focused = getState(sfFocused);
  const std::uint8_t labelColor = isSelected ? (focused ? colors::panelSelected : 0x70) : colors::panel;
  const vga::Color background =
      isSelected ? (focused ? colors::panelSelection : vga::LightGray) : colors::panelBackground;
  if (isSelected) b.moveChar(ushort(x), ' ', attr(labelColor), ushort(cellWidth() - 1));

  if (!images_) {
    b.moveStr(ushort(x + 1), text::truncate(":" + emoji.shortcode + ":", cellWidth() - 2),
              attr(labelColor));
    return;
  }
  if (line < imageRows) {
    const std::string& url = imageUrl(emoji);
    if (const auto* art = art_.get(url, imageColumns, imageRows)) {
      drawArtRow(b, x + 1, *art, line, background);
    } else if (session_.imageFailed(url)) {
      // Text fallback for images that could not be loaded.
      if (line == 1) b.moveStr(ushort(x + 1), text::truncate(emoji.shortcode, imageColumns), attr(labelColor));
    } else {
      b.moveChar(ushort(x + 1), '\xB0', attr(isSelected ? labelColor : colors::panelPlaceholder),
                 imageColumns);  // ░ while downloading
    }
    return;
  }
  const std::string label = text::truncate(emoji.shortcode, cellWidth() - 1);
  const int left = x + (cellWidth() - 1 - unicode::displayWidth(label)) / 2;
  b.moveStr(ushort(left), label, attr(labelColor));
}

void EmojiGrid::handleEvent(TEvent& event) {
  TView::handleEvent(event);
  switch (event.what) {
    case evKeyDown: {
      const int pageSize = columns() * visibleRows();
      switch (event.keyDown.keyCode) {
        case kbLeft: select(selected_ - 1); break;
        case kbRight: select(selected_ + 1); break;
        case kbUp: select(selected_ - columns()); break;
        case kbDown: select(std::min(selected_ + columns(), int(matches_.size()) - 1)); break;
        case kbPgUp: select(selected_ - pageSize); break;
        case kbPgDn: select(std::min(selected_ + pageSize, int(matches_.size()) - 1)); break;
        case kbHome:
        case kbCtrlHome: select(0); break;
        case kbEnd:
        case kbCtrlEnd: select(int(matches_.size()) - 1); break;
        default:
          // Typing searches.
          if (search && (event.keyDown.textLength > 0 || event.keyDown.keyCode == kbBack)) {
            search->select();
            search->handleEvent(event);
          }
          return;
      }
      clearEvent(event);
      break;
    }
    case evMouseDown: {
      const TPoint where = makeLocal(event.mouse.where);
      const int column = where.x / cellWidth();
      const int index = (topRow_ + where.y / cellHeight()) * columns() + column;
      if (column < columns() && index < int(matches_.size())) {
        select(index);
        if (event.mouse.eventFlags & meDoubleClick) message(owner, evCommand, cmOK, nullptr);
      }
      clearEvent(event);
      break;
    }
    case evMouseWheel:
      if (mouseInView(event.mouse.where) && (event.mouse.wheel & (mwUp | mwDown))) {
        topRow_ = std::clamp(topRow_ + (event.mouse.wheel == mwUp ? -1 : 1), 0,
                             std::max(totalRows() - visibleRows(), 0));
        updateScrollBar();
        drawView();
        clearEvent(event);
      }
      break;
    case evBroadcast:
      if (event.message.command == cmScrollBarChanged && event.message.infoPtr == scrollBar_) {
        topRow_ = scrollBar_->value;
        drawView();
      } else if (event.message.command == cmSessionChanged) {
        const auto* current = selected();
        const std::string shortcode = current ? current->shortcode : "";
        matches_ = session_.emojis().search(query_);
        const auto it = std::find_if(matches_.begin(), matches_.end(), [&](std::size_t i) {
          return session_.emojis()[i].shortcode == shortcode;
        });
        selected_ = it == matches_.end() ? 0 : int(it - matches_.begin());
        ensureVisible();
        drawView();
        message(owner, evBroadcast, cmSelectionChanged, this);
      } else if (event.message.command == cmImageLoaded) {
        drawView();
      }
      break;
    default: break;
  }
}

void EmojiGrid::changeBounds(const TRect& bounds) {
  TView::changeBounds(bounds);
  ensureVisible();
}

void EmojiGrid::setState(ushort aState, Boolean enable) {
  TView::setState(aState, enable);
  if (aState & (sfFocused | sfActive)) drawView();
}

void EmojiGrid::select(int index) {
  if (matches_.empty()) return;
  selected_ = std::clamp(index, 0, int(matches_.size()) - 1);
  ensureVisible();
  drawView();
  message(owner, evBroadcast, cmSelectionChanged, this);
}

void EmojiGrid::ensureVisible() {
  const int row = selected_ / columns();
  if (row < topRow_) topRow_ = row;
  if (row >= topRow_ + visibleRows()) topRow_ = row - visibleRows() + 1;
  topRow_ = std::clamp(topRow_, 0, std::max(totalRows() - visibleRows(), 0));
  updateScrollBar();
}

void EmojiGrid::updateScrollBar() {
  if (scrollBar_)
    scrollBar_->setParams(topRow_, 0, std::max(totalRows() - visibleRows(), 0), visibleRows(), 1);
}

EmojiPreview::EmojiPreview(const TRect& bounds, EmojiGrid& grid, Session& session, ArtCache& art)
    : TView(bounds), grid_(grid), session_(session), art_(art) {
  eventMask |= evBroadcast;
}

void EmojiPreview::draw() {
  TDrawBuffer b;
  const TColorAttr panel = attr(colors::panel), frame = attr(colors::panelFrame);
  const mastodon::CustomEmoji* emoji = grid_.selected();
  const auto* art = emoji && grid_.showsImages()
                        ? art_.get(imageUrl(*emoji), previewColumns, previewRows)
                        : nullptr;
  const int boxWidth = previewColumns + 2;
  for (int y = 0; y < size.y; ++y) {
    b.moveChar(0, ' ', panel, ushort(size.x));
    if (y == 0 || y == previewRows + 1) {
      b.moveChar(0, y == 0 ? '\xDA' : '\xC0', frame, 1);
      b.moveChar(1, '\xC4', frame, ushort(previewColumns));
      b.moveChar(ushort(boxWidth - 1), y == 0 ? '\xBF' : '\xD9', frame, 1);
    } else if (y <= previewRows) {
      b.moveChar(0, '\xB3', frame, 1);
      b.moveChar(ushort(boxWidth - 1), '\xB3', frame, 1);
      if (art) {
        drawArtRow(b, 1, *art, y - 1, colors::panelBackground);
      } else if (emoji && y == (previewRows + 1) / 2) {
        // Text-only mode: the shortcode takes the picture's place.
        const std::string text = text::truncate(":" + emoji->shortcode + ":", previewColumns);
        b.moveStr(ushort(1 + (previewColumns - unicode::displayWidth(text)) / 2), text,
                  attr(colors::panelTitle));
      }
    } else if (emoji && y == previewRows + 2) {
      b.moveStr(0, text::truncate(":" + emoji->shortcode + ":", size.x), attr(colors::panelTitle));
    } else if (emoji && y == previewRows + 3) {
      b.moveStr(0, text::truncate(emoji->category.empty() ? "Uncategorized" : emoji->category, size.x),
                panel);
    } else if (y == previewRows + 4) {
      const std::string countText = fmt::format("{} of {} emoji", grid_.matchCount(), session_.emojis().size());
      b.moveStr(0, text::truncate(countText, size.x), attr(colors::panelFrame));
    }
    writeLine(0, short(y), short(size.x), 1, b);
  }
}

void EmojiPreview::handleEvent(TEvent& event) {
  TView::handleEvent(event);
  if (event.what == evBroadcast &&
      ((event.message.command == cmSelectionChanged && event.message.infoPtr == &grid_) ||
       event.message.command == cmImageLoaded || event.message.command == cmEmojiImagesToggled))
    drawView();
}

EmojiDialog::EmojiDialog(const TRect& bounds, Session& session, ArtCache& art)
    : TWindowInit(&TDialog::initFrame), TDialog(bounds, "Insert Custom Emoji") {
  helpCtx = hcEmojiPicker;
  const int w = size.x, h = size.y;
  const int previewLeft = w - 20, gridRight = w - 22;

  search_ = new EmojiSearchLine(TRect(11, 2, gridRight + 1, 3));
  insert(search_);
  insert(new TLabel(TRect(2, 2, 10, 3), "~S~earch", search_));

  auto* scrollBar = new TScrollBar(TRect(gridRight, 4, gridRight + 1, h - 5));
  insert(scrollBar);
  grid_ = new EmojiGrid(TRect(2, 4, gridRight, h - 5), scrollBar, session, art);
  insert(grid_);
  insert(new TLabel(TRect(2, 3, 10, 4), "~E~mojis", grid_));
  insert(new EmojiPreview(TRect(previewLeft, 4, w - 2, h - 5), *grid_, session, art));
  search_->grid = grid_;
  grid_->search = search_;

  options_ = new ImageToggle(TRect(2, h - 4, 24, h - 3), new TSItem("Show i~m~ages", nullptr));
  ushort checked = showImages() ? 1 : 0;
  options_->setData(&checked);
  grid_->setShowImages(showImages());
  insert(options_);

  insert(new TButton(TRect(w - 26, h - 3, w - 14, h - 1), "~I~nsert", cmOK, bfDefault));
  insert(new TButton(TRect(w - 13, h - 3, w - 2, h - 1), "Cancel", cmCancel, bfNormal));
  search_->select();
}

void EmojiDialog::handleEvent(TEvent& event) {
  TDialog::handleEvent(event);
  if (event.what != evBroadcast) return;
  if (event.message.command == cmEmojiQueryChanged)
    grid_->setQuery(search_->text());
  else if (event.message.command == cmEmojiImagesToggled)
    grid_->setShowImages(options_->mark(0));
}

std::optional<std::string> EmojiDialog::chosenShortcode() const {
  if (const auto* emoji = grid_->selected()) return emoji->shortcode;
  return std::nullopt;
}

std::optional<std::string> pickEmoji(Session& session, ArtCache& art) {
  const TRect desktop = TProgram::deskTop->getExtent();
  const int width = std::clamp(desktop.b.x - 4, 60, 84);
  const int height = std::clamp(desktop.b.y - 2, 18, 26);
  auto* dialog = new EmojiDialog(TRect(0, 0, width, height), session, art);
  dialog->options |= ofCentered;
  std::optional<std::string> result;
  if (TProgram::deskTop->execView(dialog) == cmOK) result = dialog->chosenShortcode();
  TObject::destroy(dialog);
  return result;
}

}  // namespace turbotoot::ui
