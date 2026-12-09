#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/session.hpp"
#include "ui/art.hpp"
#include "ui/tv.hpp"

namespace turbotoot::ui {

class EmojiGrid;

// The search box of the picker. Up, Down, PgUp and PgDn move through the grid
// so that one can keep typing and pick at the same time.
class EmojiSearchLine : public TInputLine {
 public:
  explicit EmojiSearchLine(const TRect& bounds);

  void handleEvent(TEvent& event) override;
  std::string text() const;

  EmojiGrid* grid = nullptr;

 private:
  std::string last_;
};

// The custom emojis matching the search, drawn as half-block pictures with
// their shortcodes or, in text mode, as a list of shortcodes.
class EmojiGrid : public TView {
 public:
  EmojiGrid(const TRect& bounds, TScrollBar* scrollBar, Session& session, ArtCache& art);

  void setQuery(std::string_view query);
  void setShowImages(bool show);
  const mastodon::CustomEmoji* selected() const;
  std::size_t matchCount() const { return matches_.size(); }
  bool showsImages() const { return images_; }

  void draw() override;
  void handleEvent(TEvent& event) override;
  void changeBounds(const TRect& bounds) override;
  void setState(ushort state, Boolean enable) override;

  // Where typed characters go.
  EmojiSearchLine* search = nullptr;

 private:
  int cellWidth() const;
  int cellHeight() const;
  int columns() const;
  int visibleRows() const;
  int totalRows() const;
  void drawCell(TDrawBuffer& b, int index, int x, int line);
  void select(int index);
  void ensureVisible();
  void updateScrollBar();

  Session& session_;
  ArtCache& art_;
  TScrollBar* scrollBar_;
  std::string query_;
  std::vector<std::size_t> matches_;
  int selected_ = 0;
  int topRow_ = 0;
  bool images_ = true;
};

// Shows the selected emoji magnified, with its shortcode and category.
class EmojiPreview : public TView {
 public:
  EmojiPreview(const TRect& bounds, EmojiGrid& grid, Session& session, ArtCache& art);

  void draw() override;
  void handleEvent(TEvent& event) override;

 private:
  EmojiGrid& grid_;
  Session& session_;
  ArtCache& art_;
};

class EmojiDialog : public TDialog {
 public:
  EmojiDialog(const TRect& bounds, Session& session, ArtCache& art);

  void handleEvent(TEvent& event) override;
  std::optional<std::string> chosenShortcode() const;

 private:
  EmojiSearchLine* search_;
  EmojiGrid* grid_;
  TCheckBoxes* options_;
};

// Runs the picker as a modal dialog and returns the chosen shortcode.
std::optional<std::string> pickEmoji(Session& session, ArtCache& art);

}  // namespace turbotoot::ui
