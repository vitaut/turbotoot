#pragma once

#include <optional>
#include <string>
#include <string_view>

#include "core/backend.hpp"
#include "core/session.hpp"
#include "ui/commands.hpp"

namespace turbotoot::ui {

// What the timeline window shows. The first six are listed in the navigator,
// in this order.
enum class Source { Home, Notifications, Local, Federated, Bookmarks, Favourites, Search };

inline constexpr Source navigatorSources[] = {Source::Home,      Source::Notifications,
                                               Source::Local,     Source::Federated,
                                               Source::Bookmarks, Source::Favourites};

std::optional<TimelineKind> timelineKind(Source source);
// Whether the source belongs to an account, so that it is empty when signed out.
bool needsAccount(Source source);
std::optional<Source> sourceForCommand(unsigned short command);
unsigned short commandFor(Source source);
std::string_view sourceIcon(Source source);
std::string_view sourceName(Source source);
std::string sourceTitle(Source source, const Session& session);

}  // namespace turbotoot::ui
