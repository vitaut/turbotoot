#pragma once

#include <optional>
#include <string>

#include "core/model.hpp"
#include "ui/theme.hpp"
#include "ui/tv.hpp"

namespace turbotoot::ui {

void showAbout();
void showInstanceInfo(const mastodon::Instance& instance);

// Asks for an instance address and returns it normalized ("mastodon.social").
std::optional<std::string> askInstance();
std::optional<std::string> askSearch(const std::string& previous);
std::optional<mastodon::Visibility> askVisibility(mastodon::Visibility current);
std::optional<std::string> askContentWarning(const std::string& current);

struct Preferences {
  bool showImages = true;
  bool terminalColors = false;
};

std::optional<Preferences> askPreferences(const Preferences& current);

// The keyboard reference, in a window styled like Turbo Pascal's help.
class HelpWindow : public ThemedWindow {
 public:
  explicit HelpWindow(const TRect& bounds);
};

}  // namespace turbotoot::ui
