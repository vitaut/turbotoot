#include "ui/source.hpp"

#include <fmt/format.h>

namespace turbotoot::ui {

std::optional<TimelineKind> timelineKind(Source source) {
  switch (source) {
    case Source::Home: return TimelineKind::Home;
    case Source::Local: return TimelineKind::Local;
    case Source::Federated: return TimelineKind::Federated;
    case Source::Bookmarks: return TimelineKind::Bookmarks;
    case Source::Favourites: return TimelineKind::Favourites;
    case Source::Notifications:
    case Source::Search: return std::nullopt;
  }
  return std::nullopt;
}

bool needsAccount(Source source) {
  switch (source) {
    case Source::Home:
    case Source::Notifications:
    case Source::Bookmarks:
    case Source::Favourites: return true;
    case Source::Local:
    case Source::Federated:
    case Source::Search: return false;
  }
  return false;
}

std::optional<Source> sourceForCommand(unsigned short command) {
  switch (command) {
    case cmShowHome: return Source::Home;
    case cmShowNotifications: return Source::Notifications;
    case cmShowLocal: return Source::Local;
    case cmShowFederated: return Source::Federated;
    case cmShowBookmarks: return Source::Bookmarks;
    case cmShowFavourites: return Source::Favourites;
    case cmShowSearch: return Source::Search;
    default: return std::nullopt;
  }
}

unsigned short commandFor(Source source) {
  switch (source) {
    case Source::Home: return cmShowHome;
    case Source::Notifications: return cmShowNotifications;
    case Source::Local: return cmShowLocal;
    case Source::Federated: return cmShowFederated;
    case Source::Bookmarks: return cmShowBookmarks;
    case Source::Favourites: return cmShowFavourites;
    case Source::Search: return cmShowSearch;
  }
  return cmShowHome;
}

// Code page 437 has no icons, but it has a house.
std::string_view sourceIcon(Source source) {
  switch (source) {
    case Source::Home: return "\u2302";           // ⌂
    case Source::Notifications: return "\u266A";  // ♪
    case Source::Local: return "\u263A";          // ☺
    case Source::Federated: return "\u263C";      // ☼
    case Source::Bookmarks: return "\u00A7";      // §
    case Source::Favourites: return "\u2665";     // ♥
    case Source::Search: return "\u2261";         // ≡
  }
  return " ";
}

std::string_view sourceName(Source source) {
  switch (source) {
    case Source::Home: return "Home";
    case Source::Notifications: return "Notifications";
    case Source::Local: return "Local";
    case Source::Federated: return "Federated";
    case Source::Bookmarks: return "Bookmarks";
    case Source::Favourites: return "Favourites";
    case Source::Search: return "Search";
  }
  return "";
}

std::string sourceTitle(Source source, const Session& session) {
  const std::string& domain = session.instance().domain;
  switch (source) {
    case Source::Home: return "Home Timeline";
    case Source::Notifications: return "Notifications";
    case Source::Local:
      return domain.empty() ? "Local Timeline" : fmt::format("Local Timeline \u2500\u2500 {}", domain);
    case Source::Federated: return "Federated Timeline \u2500\u2500 All Instances";
    case Source::Bookmarks: return "Bookmarks";
    case Source::Favourites: return "Favourites";
    case Source::Search: return fmt::format("Search \u2500\u2500 {}", session.searchState().query);
  }
  return "";
}

}  // namespace turbotoot::ui
