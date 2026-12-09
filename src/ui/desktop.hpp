#pragma once

#include <string>

#include "ui/tv.hpp"

namespace turbotoot::ui {

// The desktop background: solid cobalt blue with a title banner on the top
// row, which also shows short-lived status messages.
class Banner : public TBackground {
 public:
  explicit Banner(const TRect& bounds);

  void draw() override;
  void setMessage(std::string text, bool error);
  void clearMessage();

 private:
  std::string message_;
  bool error_ = false;
};

class Desktop : public TDeskTop {
 public:
  explicit Desktop(const TRect& bounds);

  Banner& banner() { return *static_cast<Banner*>(background); }

 private:
  static TBackground* createBanner(TRect bounds);
};

}  // namespace turbotoot::ui
