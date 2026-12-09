#pragma once

#include <functional>

#include "core/session.hpp"
#include "ui/source.hpp"
#include "ui/theme.hpp"
#include "ui/tv.hpp"

namespace turbotoot::ui {

// The list of timelines in the navigator window. Choosing an entry (Enter,
// Space or a click) posts the matching cmShow* command.
class NavigatorList : public TListViewer {
 public:
  NavigatorList(const TRect& bounds, Session& session);

  void getText(char* dest, short item, short maxLen) override;
  void selectItem(short item) override;
  void handleEvent(TEvent& event) override;

 private:
  Session& session_;
};

class NavigatorWindow : public ThemedWindow {
 public:
  static constexpr int width = 23;
  static constexpr int height = 2 + int(std::size(navigatorSources)) + 2;

  NavigatorWindow(const TRect& bounds, Session& session);
  ~NavigatorWindow();

  void sizeLimits(TPoint& min, TPoint& max) override;

  std::function<void()> onDestroy;
};

}  // namespace turbotoot::ui
