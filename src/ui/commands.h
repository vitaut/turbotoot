#pragma once

namespace turbotoot::ui {

// Turbo Vision reserves commands below 100 and can only disable those below
// 256, so user commands live in 100-255 and broadcasts from 1000 up.
enum Command : unsigned short {
  cmConnect = 100,
  cmSignIn,
  cmSignOut,
  cmPreferences,
  cmInsertEmoji,
  cmNewToot,
  cmPost,
  cmReply,
  cmBoost,
  cmFavourite,
  cmBookmark,
  cmVisibility,
  cmContentWarning,
  cmToggleSpoiler,
  cmSearch,
  cmShowSearch,
  cmShowHome,
  cmShowLocal,
  cmShowFederated,
  cmShowNotifications,
  cmShowBookmarks,
  cmShowFavourites,
  cmRefresh,
  cmLoadOlder,
  cmInstanceInfo,
  cmDefaultLayout,
  cmFocusNavigator,
  cmFocusTimeline,
  cmFocusComposer,
  cmKeyboardHelp,
  cmAbout,
  cmRunLater,     // Runs the actions queued by Application::later.
  cmCopyLink,     // In the sign-in dialog.
  cmOpenBrowser,  // In the sign-in dialog.

  // Broadcasts.
  cmSessionChanged = 1000,  // Session data changed; views redraw.
  cmImageLoaded,            // An avatar or emoji image finished downloading.
  cmSourceChanged,          // The timeline switched to another source.
  cmSelectionChanged,       // A different toot was selected in the timeline.
  cmComposerChanged,        // The text in the composer changed.
  cmEmojiQueryChanged,      // The emoji picker search text changed.
  cmEmojiImagesToggled,     // The emoji picker switched between images and text.
};

// Help contexts select the status line contents and menu hints.
enum HelpContext : unsigned short {
  hcNavigator = 10,
  hcTimeline,
  hcComposer,
  hcEmojiPicker,
  hcDialog,
  // Menu items use hcMenuItem + their command for status line hints.
  hcMenuItem = 1000,
  hcMenuItemLast = 1999,
};

constexpr unsigned short menuHelp(unsigned short command) {
  return static_cast<unsigned short>(hcMenuItem + command);
}

}  // namespace turbotoot::ui
