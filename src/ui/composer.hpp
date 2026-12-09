#pragma once

#include <functional>
#include <memory>
#include <string>
#include <string_view>

#include "core/model.hpp"
#include "core/session.hpp"
#include "ui/theme.hpp"
#include "ui/tv.hpp"

namespace turbotoot::ui {

// Turbo Vision's multi-line editor with a placeholder for empty drafts.
class ComposerEditor : public TMemo {
 public:
  explicit ComposerEditor(const TRect& bounds);

  void draw() override;
  void handleEvent(TEvent& event) override;

  std::string text();
  void setText(std::string_view text);
  // Inserts `text` at the cursor.
  void insert(std::string_view text);
  // The bytes right before and after the cursor ("" at the ends).
  std::string charBeforeCursor();
  std::string charAfterCursor();
};

// A single-line box drawn around the editor.
class BoxView : public TView {
 public:
  BoxView(const TRect& bounds, std::uint8_t color);
  void draw() override;

 private:
  std::uint8_t color_;
};

class ComposerWindow;

// The line above the editor: who the toot goes to and how many characters
// are left.
class ComposerInfo : public TView {
 public:
  ComposerInfo(const TRect& bounds, ComposerWindow& composer);
  void draw() override;

 private:
  ComposerWindow& composer_;
};

class ComposerWindow : public ThemedWindow {
 public:
  ComposerWindow(const TRect& bounds, Session& session);
  ~ComposerWindow();

  std::string text() { return editor_->text(); }
  int remaining();

  void post();
  // Starts a reply to `status`, mentioning its author and the people it mentions.
  void startReply(const mastodon::Status& status);
  // Keeps the text but makes it a new toot rather than a reply.
  void forgetReply();
  void clear();
  void insertEmoji(std::string_view shortcode);

  mastodon::Visibility visibility() const { return visibility_; }
  void setVisibility(mastodon::Visibility visibility);
  const std::string& spoiler() const { return spoiler_; }
  void setSpoiler(std::string spoiler);

  // Text for the info line.
  std::string summary() const;
  const std::string& message() const { return message_; }
  bool messageIsError() const { return messageIsError_; }

  void handleEvent(TEvent& event) override;
  void sizeLimits(TPoint& min, TPoint& max) override;

  std::function<void()> onDestroy;

 private:
  void showMessage(std::string text, bool error);

  Session& session_;
  ComposerEditor* editor_;
  ComposerInfo* info_;
  std::string replyToId_;
  std::string replyToHandle_;
  std::string spoiler_;
  mastodon::Visibility visibility_ = mastodon::Visibility::Public;
  std::string message_;
  bool messageIsError_ = false;
  bool posting_ = false;
  // Lets asynchronous callbacks tell whether the window still exists.
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
};

std::string_view visibilityLabel(mastodon::Visibility visibility);

}  // namespace turbotoot::ui
