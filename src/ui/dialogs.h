#pragma once

#include <optional>
#include <string>

#include "core/model.h"
#include "ui/art.h"
#include "ui/theme.h"
#include "ui/tv.h"

namespace turbotoot::ui {

// `art` draws the logo.
void showAbout(ArtCache& art);
void showInstanceInfo(const mastodon::Instance& instance);

// Asks for an instance address and returns it normalized ("mastodon.social").
std::optional<std::string> askInstance(TStringView title, const std::string& initial, TStringView okTitle);
// Opens the page at `url` where the user lets turbotoot use their account on
// `instance` and asks for the code that the page shows.
std::optional<std::string> askAuthorizationCode(const std::string& instance, const std::string& url);
std::optional<std::string> askSearch(const std::string& previous);
std::optional<mastodon::Visibility> askVisibility(mastodon::Visibility current);
std::optional<std::string> askContentWarning(const std::string& current);

struct Preferences {
  bool showImages = true;
  bool terminalColors = false;
  PictureStyle style = PictureStyle::Halves;
};

// `art` draws the preview of the picture styles.
std::optional<Preferences> askPreferences(const Preferences& current, ArtCache& art);

// The keyboard reference, in a window styled like Turbo Pascal's help.
class HelpWindow : public ThemedWindow {
 public:
  explicit HelpWindow(const TRect& bounds);
};

}  // namespace turbotoot::ui
