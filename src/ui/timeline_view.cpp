#include "ui/timeline_view.h"

#include <fmt/format.h>

#include <algorithm>
#include <cmath>
#include <unordered_set>

#include "core/html.h"
#include "core/strings.h"
#include "core/text_layout.h"
#include "core/time_format.h"
#include "core/unicode.h"
#include "ui/commands.h"

namespace turbotoot::ui {
namespace {

using mastodon::Status;

constexpr int avatarColumns = 10;
constexpr int avatarRows = 5;
constexpr int separatorColumn = avatarColumns + 2;
constexpr int textColumn = separatorColumn + 2;
constexpr int minWidthForAvatars = 38;

std::string count(int n, std::string_view one, std::string_view many) {
  return fmt::format("{} {}", n, n == 1 ? one : many);
}

std::string localTime(const std::string& createdAt) {
  const auto time = timefmt::parse(createdAt);
  return time ? timefmt::format(*time) : std::string();
}

std::string initialsOf(const mastodon::Account& account) {
  std::string initials;
  for (char c : account.username.empty() ? account.acct : account.username) {
    if (strings::isAsciiAlnum(c)) initials += c >= 'a' && c <= 'z' ? char(c - 'a' + 'A') : c;
    if (initials.size() == 2) break;
  }
  return initials.empty() ? "?" : initials;
}

std::string avatarOf(const mastodon::Account& account) {
  return account.avatarStatic.empty() ? account.avatar : account.avatarStatic;
}

std::uint8_t styleColor(html::Style style) {
  switch (style) {
    case html::Style::Mention: return colors::mention;
    case html::Style::Hashtag: return colors::hashtag;
    case html::Style::Link: return colors::link;
    case html::Style::Emphasis: return colors::emphasis;
    case html::Style::Code: return colors::code;
  }
  return colors::text;
}

struct Run {
  std::size_t begin, end;
  std::uint8_t color;
};

// Splits plain text into runs, picking out the custom emoji shortcodes.
void addPlainRuns(std::vector<Run>& runs, std::string_view text, std::size_t begin, std::size_t end,
                  const std::unordered_set<std::string>& emojis) {
  std::size_t pos = begin;
  while (pos < end) {
    const std::size_t open = text.find(':', pos);
    if (open == std::string_view::npos || open >= end) break;
    std::size_t close = open + 1;
    while (close < end && (strings::isAsciiAlnum(text[close]) || text[close] == '_')) ++close;
    if (close < end && text[close] == ':' && close > open + 1 &&
        emojis.contains(std::string(text.substr(open + 1, close - open - 1)))) {
      if (open > pos) runs.push_back({pos, open, colors::text});
      runs.push_back({open, close + 1, colors::emoji});
      pos = close + 1;
    } else {
      if (close > pos) runs.push_back({pos, close, colors::text});
      pos = close;
    }
  }
  if (pos < end) runs.push_back({pos, end, colors::text});
}

std::vector<Run> colorRuns(const html::RichText& rich, const std::unordered_set<std::string>& emojis) {
  std::vector<Run> runs;
  std::size_t pos = 0;
  for (const html::StyledRange& range : rich.styles) {
    addPlainRuns(runs, rich.text, pos, range.begin, emojis);
    runs.push_back({range.begin, range.end, styleColor(range.style)});
    pos = range.end;
  }
  addPlainRuns(runs, rich.text, pos, rich.text.size(), emojis);
  return runs;
}

std::string_view mediaLabel(const std::string& type) {
  if (type == "image") return "Image";
  if (type == "gifv") return "GIF";
  if (type == "video") return "Video";
  if (type == "audio") return "Audio";
  return "Attachment";
}

}  // namespace

TimelineView::TimelineView(const TRect& bounds, TScrollBar* scrollBar, Session& session,
                           ArtCache& art)
    : TView(bounds), session_(session), art_(art), scrollBar_(scrollBar) {
  options |= ofSelectable | ofFirstClick;
  eventMask |= evBroadcast | evMouseWheel;
  growMode = gfGrowHiX | gfGrowHiY;
  helpCtx = hcTimeline;
  reload();
}

bool TimelineView::showAvatars() const { return size.x >= minWidthForAvatars; }

int TimelineView::textLeft() const { return showAvatars() ? textColumn : 1; }

int TimelineView::textWidth() const { return std::max(size.x - textLeft() - 1, 8); }

void TimelineView::setSource(Source source) {
  source_ = source;
  selected_ = 0;
  topRow_ = 0;
  reload();
}

void TimelineView::reload() {
  const std::string selectedKey =
      selected_ < int(cards_.size()) ? cards_[std::size_t(selected_)].key : std::string();
  const int offset = selected_ < int(cards_.size()) ? cards_[std::size_t(selected_)].top - topRow_ : 0;

  cards_ = buildCards();
  footer_ = buildFooter();
  layout();

  const auto it = std::find_if(cards_.begin(), cards_.end(),
                               [&](const Card& card) { return card.key == selectedKey; });
  if (it != cards_.end()) {
    selected_ = int(it - cards_.begin());
    topRow_ = it->top - offset;
  } else {
    selected_ = std::clamp(selected_, 0, std::max(int(cards_.size()) - 1, 0));
  }
  clampTop();
  updateScrollBar();
  drawView();
}

const Status* TimelineView::selectedStatus() const {
  if (selected_ >= int(cards_.size())) return nullptr;
  const std::string& id = cards_[std::size_t(selected_)].statusId;
  return id.empty() ? nullptr : session_.findStatus(id);
}

void TimelineView::toggleSpoiler() {
  const Status* status = selectedStatus();
  if (!status || status->spoilerText.empty()) return;
  if (!revealed_.erase(status->id)) revealed_.insert(status->id);
  reload();
  ensureSelectionVisible();
  drawView();
}

void TimelineView::reveal(const std::string& statusId) {
  const auto it = std::find_if(cards_.begin(), cards_.end(), [&](const Card& card) {
    return card.key == statusId || card.statusId == statusId;
  });
  if (it != cards_.end()) select(int(it - cards_.begin()));
}

std::vector<TimelineView::Card> TimelineView::buildCards() const {
  std::vector<Card> cards;
  if (const auto kind = timelineKind(source_)) {
    for (const Status& status : session_.timeline(*kind).items) cards.push_back(statusCard(status));
  } else if (source_ == Source::Notifications) {
    for (const auto& notification : session_.notifications().items)
      cards.push_back(notificationCard(notification));
  } else {
    const SearchResults& results = session_.searchState().results;
    if (!results.accounts.empty() || !results.hashtags.empty()) {
      Card summary;
      summary.key = "search-summary";
      std::string accounts, hashtags;
      for (const auto& account : results.accounts)
        accounts += (accounts.empty() ? "" : ", ") + ("@" + session_.handle(account));
      for (const auto& tag : results.hashtags) hashtags += (hashtags.empty() ? "#" : ", #") + tag.name;
      Line header = headerLine("\u2261 Search results", "", colors::notice);
      summary.lines.push_back(header);
      if (!accounts.empty())
        addWrapped(summary, count(int(results.accounts.size()), "account: ", "accounts: ") + accounts,
                   colors::mention, 2);
      if (!hashtags.empty())
        addWrapped(summary, count(int(results.hashtags.size()), "hashtag: ", "hashtags: ") + hashtags,
                   colors::hashtag, 2);
      cards.push_back(std::move(summary));
    }
    for (const Status& status : results.statuses) cards.push_back(statusCard(status));
  }
  return cards;
}

std::vector<TimelineView::Line> TimelineView::buildFooter() const {
  struct State {
    bool loading, loaded, exhausted;
    const std::optional<Error>& error;
    std::size_t items;
  };
  auto feedState = [](const auto& feed) {
    return State{feed.loading, feed.loaded, feed.exhausted, feed.error, feed.items.size()};
  };
  const SearchState& search = session_.searchState();
  const auto kind = timelineKind(source_);
  const State progress =
      kind ? feedState(session_.timeline(*kind))
      : source_ == Source::Notifications
          ? feedState(session_.notifications())
          : State{search.loading, !search.loading, true, search.error,
                  search.results.statuses.size() + search.results.accounts.size()};

  auto line = [](std::string text, std::uint8_t color) {
    Line result;
    result.segments.push_back({std::move(text), color});
    return result;
  };
  std::vector<Line> footer;
  if (progress.error) {
    const char* advice = progress.error->kind != ErrorKind::Unauthorized ? ". Press F5 to try again."
                         : session_.signedIn() ? ". Sign in again with File > Sign in."
                                               : ". Sign in with File > Sign in.";
    for (const std::string& text :
         text::wrapToStrings("\u203C " + describe(*progress.error) + advice, textWidth()))
      footer.push_back(line(text, colors::error));
  } else if (progress.loading) {
    footer.push_back(line(progress.items == 0 ? "Loading\u2026" : "Loading older toots\u2026", colors::dim));
  } else if (progress.loaded && progress.items == 0) {
    footer.push_back(line(source_ == Source::Search ? "No results." : "Nothing here yet.", colors::dim));
  } else if (progress.exhausted) {
    footer.push_back(line("\u2219 end \u2219", colors::dim));
  } else if (progress.loaded) {
    footer.push_back(line("\u25BC Older toots load as you scroll", colors::dim));
  }
  return footer;
}

void TimelineView::addWrapped(Card& card, std::string_view text, std::uint8_t color, int indent,
                              int maxLines) const {
  const std::string padding(std::size_t(indent), ' ');
  const auto lines = text::wrapToStrings(text, textWidth() - indent);
  for (std::size_t i = 0; i < lines.size(); ++i) {
    if (maxLines > 0 && int(i) == maxLines) break;
    std::string content = (i == 0 ? std::string() : padding) + lines[i];
    if (maxLines > 0 && int(i) == maxLines - 1 && i + 1 < lines.size())
      content = text::truncate(content + " \u2026", textWidth());
    Line line;
    line.segments.push_back({std::move(content), color});
    card.lines.push_back(std::move(line));
  }
}

TimelineView::Line TimelineView::headerLine(std::string_view handle, std::string time,
                                            std::uint8_t color) const {
  Line line;
  line.header = true;
  line.rightColor = colors::time;
  const int room = textWidth() - (time.empty() ? 0 : unicode::displayWidth(time) + 1);
  line.segments.push_back({text::truncate(handle, room), color});
  line.right = std::move(time);
  return line;
}

TimelineView::Card TimelineView::statusCard(const Status& status, std::string_view notice) const {
  const Status& shown = status.shown();
  Card card;
  card.key = status.id;
  card.statusId = shown.id;
  card.avatarUrl = avatarOf(shown.account);
  card.initials = initialsOf(shown.account);
  if (!notice.empty()) addWrapped(card, notice, colors::notice);
  if (status.reblog)
    addWrapped(card, "\u2194 @" + session_.handle(status.account) + " boosted", colors::boosted);

  std::string handle = "@" + session_.handle(shown.account);
  if (shown.account.bot) handle += " [bot]";
  card.lines.push_back(headerLine(handle, localTime(shown.createdAt), colors::handle));

  if (!shown.inReplyToId.empty()) {
    std::string target = "a toot";
    for (const auto& mention : shown.mentions)
      if (mention.id == shown.inReplyToAccountId) target = "@" + mention.acct;
    addWrapped(card, "\u25C4 in reply to " + target, colors::dim);
  }
  const bool hidden = !shown.spoilerText.empty() && !revealed_.contains(shown.id);
  if (!shown.spoilerText.empty()) {
    addWrapped(card, "\u203C CW: " + shown.spoilerText, colors::spoiler);
    if (hidden) addWrapped(card, "Press Space to show the toot", colors::dim, 2);
  }
  if (!hidden) {
    addContent(card, shown);
    addMedia(card, shown);
    addPoll(card, shown);
  }
  card.lines.push_back(countersLine(shown));
  return card;
}

void TimelineView::addContent(Card& card, const Status& status) const {
  const html::RichText rich = html::toRichText(status.content);
  if (rich.text.empty()) return;
  std::unordered_set<std::string> emojis;
  for (const auto& emoji : status.emojis) emojis.insert(emoji.shortcode);
  const std::vector<Run> runs = colorRuns(rich, emojis);
  for (const text::LineSpan& span : text::wrap(rich.text, textWidth())) {
    Line line;
    for (const Run& run : runs) {
      const std::size_t begin = std::max(run.begin, span.begin), end = std::min(run.end, span.end);
      if (begin < end) line.segments.push_back({rich.text.substr(begin, end - begin), run.color});
    }
    card.lines.push_back(std::move(line));
  }
}

void TimelineView::addMedia(Card& card, const Status& status) const {
  for (const auto& media : status.mediaAttachments) {
    std::string text = fmt::format("\u2592 {}", mediaLabel(media.type));
    text += media.description.empty() ? " without description" : ": " + media.description;
    addWrapped(card, text, colors::dim, 2);
  }
}

void TimelineView::addPoll(Card& card, const Status& status) const {
  if (!status.poll) return;
  const mastodon::Poll& poll = *status.poll;
  const int total = std::max(poll.votesCount, 1);
  constexpr int barWidth = 10;
  const bool bars = textWidth() >= 34;
  const int titleWidth = textWidth() - 4 - (bars ? barWidth + 1 : 0) - 5;
  for (std::size_t i = 0; i < poll.options.size(); ++i) {
    const auto& option = poll.options[i];
    const bool mine = std::find(poll.ownVotes.begin(), poll.ownVotes.end(), int(i)) != poll.ownVotes.end();
    Line line;
    std::string title = text::truncate(option.title, titleWidth);
    title += std::string(std::size_t(std::max(titleWidth - unicode::displayWidth(title), 0)), ' ');
    line.segments.push_back({fmt::format("({}) {} ", mine ? "\u2022" : " ", title), colors::text});
    if (option.votesCount) {
      const int percent = int(std::lround(100.0 * *option.votesCount / total));
      if (bars) {
        const int filled = (percent * barWidth + 50) / 100;
        std::string bar;
        for (int j = 0; j < barWidth; ++j) bar += j < filled ? "\u2588" : "\u2591";
        line.segments.push_back({bar + " ", colors::pollBar});
      }
      line.segments.push_back({fmt::format("{:3}%", percent), colors::text});
    }
    card.lines.push_back(std::move(line));
  }
  std::string summary = count(poll.votesCount, "vote", "votes");
  if (poll.expired)
    summary += " \u2219 closed";
  else if (const auto closes = timefmt::parse(poll.expiresAt))
    summary += " \u2219 closes " + timefmt::format(*closes);
  addWrapped(card, summary, colors::dim, 0);
}

TimelineView::Line TimelineView::countersLine(const Status& status) const {
  struct Counter {
    std::string_view icon;
    int value;
    std::string_view one, many;
    std::uint8_t color;
  };
  const Counter counters[] = {
      {"\u2194", status.reblogsCount, "boost", "boosts",
       status.reblogged ? colors::boosted : colors::counter},
      {"\u25C4", status.repliesCount, "reply", "replies", colors::counter},
      {"\u2665", status.favouritesCount, "fav", "favs",
       status.favourited ? colors::favourited : colors::counter},
  };
  auto build = [&](bool compact) {
    Line line;
    for (const Counter& c : counters) {
      if (!line.segments.empty()) line.segments.push_back({compact ? "  " : "   ", colors::counter});
      line.segments.push_back(
          {compact ? fmt::format("{} {}", c.icon, c.value)
                   : fmt::format("{} {}", c.icon, count(c.value, c.one, c.many)),
           c.color});
    }
    if (status.bookmarked) line.segments.push_back({compact ? "  \u00A7" : "   \u00A7 saved", colors::bookmarked});
    return line;
  };
  Line line = build(false);
  int width = 0;
  for (const Segment& s : line.segments) width += unicode::displayWidth(s.text);
  return width <= textWidth() ? line : build(true);
}

TimelineView::Card TimelineView::notificationCard(const mastodon::Notification& n) const {
  const std::string who = "@" + session_.handle(n.account);
  switch (n.type) {
    case mastodon::NotificationType::Mention:
    case mastodon::NotificationType::Status:
      if (n.status) {
        Card card = statusCard(*n.status, n.type == mastodon::NotificationType::Mention
                                              ? "\u266A " + who + " mentioned you"
                                              : "\u266A " + who + " posted");
        card.key = n.id;
        return card;
      }
      return excerptCard(n, "\u266A " + who + " mentioned you");
    case mastodon::NotificationType::Reblog:
      return excerptCard(n, "\u2194 " + who + " boosted your toot");
    case mastodon::NotificationType::Favourite:
      return excerptCard(n, "\u2665 " + who + " favourited your toot");
    case mastodon::NotificationType::Follow:
      return excerptCard(n, "\u263A " + who + " followed you");
    case mastodon::NotificationType::FollowRequest:
      return excerptCard(n, "\u263A " + who + " asked to follow you");
    case mastodon::NotificationType::Poll:
      return excerptCard(n, "\u2261 A poll you voted in has ended");
    case mastodon::NotificationType::Update:
      return excerptCard(n, "\u266A " + who + " edited a toot");
    case mastodon::NotificationType::Other:
      return excerptCard(n, "\u2022 Notification from " + who);
  }
  return excerptCard(n, who);
}

TimelineView::Card TimelineView::excerptCard(const mastodon::Notification& n,
                                             std::string_view notice) const {
  Card card;
  card.key = n.id;
  card.avatarUrl = avatarOf(n.account);
  card.initials = initialsOf(n.account);
  card.lines.push_back(headerLine(notice, localTime(n.createdAt), colors::notice));
  if (n.status) {
    card.statusId = n.status->shown().id;
    addWrapped(card, html::toPlainText(n.status->shown().content), colors::dim, 0, 2);
  } else {
    if (!n.account.displayName.empty()) addWrapped(card, n.account.displayName, colors::text);
    addWrapped(card, html::toPlainText(n.account.note), colors::dim, 0, 2);
  }
  return card;
}

void TimelineView::layout() {
  const bool avatars = showAvatars();
  int row = 0;
  for (Card& card : cards_) {
    card.top = row;
    const bool hasAvatar = avatars && (!card.avatarUrl.empty() || !card.initials.empty());
    card.height = std::max(int(card.lines.size()), hasAvatar ? avatarRows : 1);
    row += card.height + 1;
  }
  footerTop_ = row;
  totalRows_ = row + int(footer_.size());
}

TimelineView::RowRef TimelineView::locate(int row) const {
  if (row >= footerTop_) return {-1, 0, false, row - footerTop_};
  const auto it = std::upper_bound(cards_.begin(), cards_.end(), row,
                                   [](int r, const Card& card) { return r < card.top; });
  const int index = std::max(int(it - cards_.begin()) - 1, 0);
  const int line = row - cards_[std::size_t(index)].top;
  return {index, line, line >= cards_[std::size_t(index)].height, -1};
}

void TimelineView::draw() {
  TDrawBuffer b;
  for (int y = 0; y < size.y; ++y) {
    b.moveChar(0, ' ', attr(colors::text), ushort(size.x));
    const int row = topRow_ + y;
    if (row < totalRows_) drawRow(b, row);
    writeLine(0, short(y), short(size.x), 1, b);
  }
}

void TimelineView::drawRow(TDrawBuffer& b, int row) {
  const RowRef ref = locate(row);
  if (ref.footerLine >= 0) {
    drawLine(b, footer_[std::size_t(ref.footerLine)], false);
    return;
  }
  const bool avatars = showAvatars();
  const TColorAttr separator = attr(colors::separator);
  if (ref.separator) {
    b.moveChar(0, '\xC4', separator, ushort(size.x));  // ─
    if (avatars) {
      const bool more = ref.card + 1 < int(cards_.size());
      b.moveChar(separatorColumn, more ? '\xC5' : '\xC1', separator, 1);  // ┼ ┴
    }
    return;
  }
  const Card& card = cards_[std::size_t(ref.card)];
  if (avatars) {
    if (ref.line < avatarRows) drawAvatar(b, card, ref.line);
    b.moveChar(separatorColumn, '\xB3', separator, 1);  // │
  }
  if (ref.line < int(card.lines.size()))
    drawLine(b, card.lines[std::size_t(ref.line)], ref.card == selected_);
}

void TimelineView::drawAvatar(TDrawBuffer& b, const Card& card, int row) {
  constexpr ushort left = 1;
  if (const auto* art = art_.get(card.avatarUrl, avatarColumns, avatarRows, colors::windowBackground)) {
    drawPictureRow(b, left, *art, row);
    return;
  }
  if (card.initials.empty()) return;
  constexpr int inside = avatarColumns - 2;
  std::string text;
  if (row == 0 || row == avatarRows - 1) {
    text = row == 0 ? "\u250C" : "\u2514";
    for (int i = 0; i < inside; ++i) text += "\u2500";
    text += row == 0 ? "\u2510" : "\u2518";
  } else {
    text = fmt::format("\u2502{:^{}}\u2502", row == avatarRows / 2 ? card.initials : "", inside);
  }
  b.moveStr(left, text, attr(colors::dim));
}

void TimelineView::drawLine(TDrawBuffer& b, const Line& line, bool selectedCard) {
  const int left = textLeft();
  const int right = size.x - 1;
  const bool highlight = line.header && selectedCard;
  const bool focused = getState(sfFocused);
  if (highlight)
    b.moveChar(ushort(left - 1), ' ', attr(focused ? colors::selectedTime : colors::inactiveTime),
               ushort(std::max(right - left + 2, 0)));
  const int rightWidth = unicode::displayWidth(line.right);
  const int limit = line.right.empty() ? right : right - rightWidth - 1;
  int x = left;
  for (const Segment& segment : line.segments) {
    if (x >= limit) break;
    const std::uint8_t color =
        highlight ? (focused ? colors::selectedHandle : colors::inactiveHandle) : segment.color;
    x += b.moveStr(ushort(x), segment.text, attr(color), ushort(limit - x));
  }
  if (!line.right.empty() && right - rightWidth >= left) {
    const std::uint8_t color =
        highlight ? (focused ? colors::selectedTime : colors::inactiveTime) : line.rightColor;
    b.moveStr(ushort(right - rightWidth), line.right, attr(color));
  }
}

void TimelineView::handleEvent(TEvent& event) {
  TView::handleEvent(event);
  switch (event.what) {
    case evKeyDown:
      switch (event.keyDown.keyCode) {
        case kbUp: select(selected_ - 1); break;
        case kbDown: select(selected_ + 1); break;
        case kbPgUp: page(-1); break;
        case kbPgDn: page(1); break;
        case kbHome:
        case kbCtrlHome:
        case kbCtrlPgUp: select(0); break;
        case kbEnd:
        case kbCtrlEnd:
        case kbCtrlPgDn: select(int(cards_.size()) - 1); break;
        case kbEnter: toggleSpoiler(); break;
        default:
          if (event.keyDown.charScan.charCode != ' ') return;
          toggleSpoiler();
      }
      clearEvent(event);
      break;
    case evMouseDown: {
      const TPoint where = makeLocal(event.mouse.where);
      const RowRef ref = locate(topRow_ + where.y);
      if (ref.card >= 0 && topRow_ + where.y < footerTop_) {
        select(ref.card);
        if (event.mouse.eventFlags & meDoubleClick) toggleSpoiler();
      }
      clearEvent(event);
      break;
    }
    case evMouseWheel:
      if (mouseInView(event.mouse.where) && (event.mouse.wheel & (mwUp | mwDown))) {
        scrollTo(topRow_ + (event.mouse.wheel == mwUp ? -3 : 3));
        clearEvent(event);
      }
      break;
    case evBroadcast:
      switch (event.message.command) {
        case cmScrollBarChanged:
          if (event.message.infoPtr == scrollBar_ && scrollBar_->value != topRow_) {
            topRow_ = scrollBar_->value;
            drawView();
            loadOlderIfNearEnd();
          }
          break;
        case cmSessionChanged: reload(); break;
        case cmImageLoaded: drawView(); break;
        default: break;
      }
      break;
    default: break;
  }
}

void TimelineView::changeBounds(const TRect& bounds) {
  TView::changeBounds(bounds);
  reload();
}

void TimelineView::setState(ushort aState, Boolean enable) {
  TView::setState(aState, enable);
  if (aState & (sfFocused | sfActive)) drawView();
}

void TimelineView::select(int index) {
  if (cards_.empty()) return;
  index = std::clamp(index, 0, int(cards_.size()) - 1);
  const bool changed = index != selected_;
  selected_ = index;
  ensureSelectionVisible();
  drawView();
  if (changed) message(owner, evBroadcast, cmSelectionChanged, this);
  loadOlderIfNearEnd();
}

void TimelineView::page(int direction) {
  if (cards_.empty()) return;
  const int step = std::max(size.y - 1, 1);
  const int target = std::clamp(cards_[std::size_t(selected_)].top + direction * step, 0,
                                std::max(footerTop_ - 1, 0));
  select(locate(target).card);
}

void TimelineView::scrollTo(int row) {
  topRow_ = row;
  clampTop();
  updateScrollBar();
  drawView();
  loadOlderIfNearEnd();
}

void TimelineView::ensureSelectionVisible() {
  const Card& card = cards_[std::size_t(selected_)];
  if (card.top < topRow_)
    topRow_ = card.top;
  else if (card.top + card.height > topRow_ + size.y)
    topRow_ = std::min(card.top, card.top + card.height - size.y);
  // Reveal the loading indicator below the last card.
  if (selected_ == int(cards_.size()) - 1) topRow_ = std::max(topRow_, std::min(card.top, totalRows_ - size.y));
  clampTop();
  updateScrollBar();
}

void TimelineView::clampTop() {
  topRow_ = std::clamp(topRow_, 0, std::max(totalRows_ - size.y, 0));
}

void TimelineView::updateScrollBar() {
  if (scrollBar_)
    scrollBar_->setParams(topRow_, 0, std::max(totalRows_ - size.y, 0), std::max(size.y - 1, 1), 1);
}

void TimelineView::loadOlderIfNearEnd() {
  if (cards_.empty()) return;
  const bool nearEnd = selected_ >= int(cards_.size()) - 3 || topRow_ + size.y >= footerTop_;
  if (!nearEnd) return;
  if (const auto kind = timelineKind(source_))
    session_.loadOlder(*kind);
  else if (source_ == Source::Notifications)
    session_.loadOlderNotifications();
}

TimelineWindow::TimelineWindow(const TRect& bounds, Session& session, ArtCache& art)
    : TWindowInit(&TWindow::initFrame), ThemedWindow(bounds, "", 2), session_(session) {
  TScrollBar* scrollBar = standardScrollBar(sbVertical);
  TRect inner = getExtent();
  inner.grow(-1, -1);
  view_ = new TimelineView(inner, scrollBar, session, art);
  insert(view_);
  helpCtx = hcTimeline;
  updateTitle();
}

TimelineWindow::~TimelineWindow() {
  if (onDestroy) onDestroy();
}

void TimelineWindow::setSource(Source source) {
  view_->setSource(source);
  updateTitle();
}

const char* TimelineWindow::getTitle(short) { return title_.c_str(); }

void TimelineWindow::handleEvent(TEvent& event) {
  ThemedWindow::handleEvent(event);
  if (event.what == evBroadcast && event.message.command == cmSessionChanged) updateTitle();
}

void TimelineWindow::sizeLimits(TPoint& min, TPoint& max) {
  ThemedWindow::sizeLimits(min, max);
  min.x = 30;
  min.y = 8;
}

void TimelineWindow::updateTitle() {
  std::string newTitle = sourceTitle(view_->source(), session_);
  if (newTitle == title_) return;
  title_ = std::move(newTitle);
  if (frame) frame->drawView();
}

}  // namespace turbotoot::ui
