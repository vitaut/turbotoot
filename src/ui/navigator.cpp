#include "ui/navigator.hpp"

#include <fmt/format.h>

#include <algorithm>
#include <cstring>

#include "core/unicode.hpp"

namespace turbotoot::ui {

NavigatorList::NavigatorList(const TRect& bounds, Session& session)
    : TListViewer(bounds, 1, nullptr, nullptr), session_(session) {
  setRange(short(std::size(navigatorSources)));
  helpCtx = hcNavigator;
}

void NavigatorList::getText(char* dest, short item, short maxLen) {
  const Source source = navigatorSources[item];
  std::string text = fmt::format("{} {}", sourceIcon(source), sourceName(source));
  if (source == Source::Notifications) {
    if (const std::size_t unread = session_.unreadNotifications()) {
      // Right-align the count, leaving the list's one column of padding.
      const std::string count = std::to_string(unread);
      const int gap = size.x - 2 - unicode::displayWidth(text) - int(count.size());
      text += std::string(std::size_t(std::max(gap, 1)), ' ') + count;
    }
  }
  const std::size_t length = std::min(text.size(), std::size_t(std::max(maxLen - 1, 0)));
  std::memcpy(dest, text.data(), length);
  dest[length] = '\0';
}

void NavigatorList::selectItem(short item) {
  TListViewer::selectItem(item);
  TEvent event;
  event.what = evCommand;
  event.message.command = commandFor(navigatorSources[item]);
  event.message.infoPtr = nullptr;
  putEvent(event);
}

void NavigatorList::handleEvent(TEvent& event) {
  if (event.what == evKeyDown && event.keyDown.keyCode == kbEnter) {
    selectItem(focused);
    clearEvent(event);
    return;
  }
  const bool click = event.what == evMouseDown && !(event.mouse.eventFlags & meDoubleClick);
  TListViewer::handleEvent(event);
  if (click) selectItem(focused);
  if (event.what == evBroadcast) {
    if (event.message.command == cmSourceChanged) {
      const auto source = static_cast<Source>(event.message.infoInt);
      const auto* it = std::find(std::begin(navigatorSources), std::end(navigatorSources), source);
      if (it != std::end(navigatorSources)) focusItem(short(it - std::begin(navigatorSources)));
      drawView();
    } else if (event.message.command == cmSessionChanged) {
      drawView();
    }
  }
}

NavigatorWindow::NavigatorWindow(const TRect& bounds, Session& session)
    : TWindowInit(&TWindow::initFrame), ThemedWindow(bounds, "Navigator", 1) {
  TRect inner = getExtent();
  inner.grow(-1, -1);
  inner.a.y += 1;  // A blank row under the title, as in Turbo Pascal's lists.
  auto* list = new NavigatorList(inner, session);
  list->growMode = gfGrowHiX | gfGrowHiY;
  insert(list);
}

NavigatorWindow::~NavigatorWindow() {
  if (onDestroy) onDestroy();
}

void NavigatorWindow::sizeLimits(TPoint& min, TPoint& max) {
  ThemedWindow::sizeLimits(min, max);
  min.x = 18;
  min.y = 5;
}

}  // namespace turbotoot::ui
