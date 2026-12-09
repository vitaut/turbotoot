#pragma once

#include <cstdint>
#include <functional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "core/model.hpp"
#include "core/session.hpp"
#include "ui/art.hpp"
#include "ui/source.hpp"
#include "ui/theme.hpp"
#include "ui/tv.hpp"

namespace turbotoot::ui {

// Shows a timeline, the notifications or search results as a scrolling list
// of cards: avatar on the left, then author, time, content and counters.
// Reaching the end loads older pages.
class TimelineView : public TView {
 public:
  TimelineView(const TRect& bounds, TScrollBar* scrollBar, Session& session, ArtCache& art);

  Source source() const { return source_; }
  void setSource(Source source);

  // Rebuilds the cards from the session, keeping the selection.
  void reload();

  // Returns the selected toot (the boosted one for boosts), or null.
  const mastodon::Status* selectedStatus() const;

  // Shows or hides the content behind the selected toot's content warning.
  void toggleSpoiler();

  // Selects the card showing this toot, if there is one.
  void reveal(const std::string& statusId);

  void draw() override;
  void handleEvent(TEvent& event) override;
  void changeBounds(const TRect& bounds) override;
  void setState(ushort state, Boolean enable) override;

 private:
  struct Segment {
    std::string text;
    std::uint8_t color;
  };

  struct Line {
    std::vector<Segment> segments;
    std::string right;  // Right-aligned text such as the time.
    std::uint8_t rightColor = 0;
    bool header = false;  // Highlighted when the card is selected.
  };

  struct Card {
    std::string key;       // Identifies the card across reloads.
    std::string statusId;  // The toot that interactions apply to, if any.
    std::string avatarUrl;
    std::string initials;  // Drawn instead of the avatar when there is no image.
    std::vector<Line> lines;
    int top = 0;
    int height = 0;
  };

  struct RowRef {
    int card = -1;
    int line = 0;
    bool separator = false;
    int footerLine = -1;
  };

  bool showAvatars() const;
  int textLeft() const;
  int textWidth() const;

  std::vector<Card> buildCards() const;
  std::vector<Line> buildFooter() const;
  Card statusCard(const mastodon::Status& status, std::string_view notice = {}) const;
  Card notificationCard(const mastodon::Notification& notification) const;
  Card excerptCard(const mastodon::Notification& notification, std::string_view notice) const;
  Line headerLine(std::string_view handle, std::string time, std::uint8_t color) const;
  Line countersLine(const mastodon::Status& status) const;
  void addWrapped(Card& card, std::string_view text, std::uint8_t color,
                  int indent = 0, int maxLines = 0) const;
  void addContent(Card& card, const mastodon::Status& status) const;
  void addMedia(Card& card, const mastodon::Status& status) const;
  void addPoll(Card& card, const mastodon::Status& status) const;

  void layout();
  RowRef locate(int row) const;
  void drawRow(TDrawBuffer& buffer, int row);
  void drawAvatar(TDrawBuffer& buffer, const Card& card, int row);
  void drawLine(TDrawBuffer& buffer, const Line& line, bool selectedCard);

  void select(int index);
  void page(int direction);
  void scrollTo(int row);
  void ensureSelectionVisible();
  void clampTop();
  void updateScrollBar();
  void loadOlderIfNearEnd();

  Session& session_;
  ArtCache& art_;
  TScrollBar* scrollBar_;
  Source source_ = Source::Home;
  std::vector<Card> cards_;
  std::vector<Line> footer_;
  std::set<std::string, std::less<>> revealed_;  // Toots whose content warning was opened.
  int selected_ = 0;
  int topRow_ = 0;
  int footerTop_ = 0;
  int totalRows_ = 0;
};

class TimelineWindow : public ThemedWindow {
 public:
  TimelineWindow(const TRect& bounds, Session& session, ArtCache& art);
  ~TimelineWindow();

  TimelineView& view() { return *view_; }
  void setSource(Source source);

  const char* getTitle(short maxSize) override;
  void handleEvent(TEvent& event) override;
  void sizeLimits(TPoint& min, TPoint& max) override;

  std::function<void()> onDestroy;

 private:
  void updateTitle();

  Session& session_;
  TimelineView* view_;
  std::string title_;
};

}  // namespace turbotoot::ui
