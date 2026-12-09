#include "ui/composer.hpp"

#include <fmt/format.h>

#include <algorithm>

#include "core/compose.hpp"
#include "core/strings.hpp"
#include "core/text_layout.hpp"
#include "core/unicode.hpp"
#include "ui/commands.hpp"

namespace turbotoot::ui {
namespace {

constexpr ushort bufferSize = 16 * 1024;
constexpr std::string_view placeholderText = "What is happening?";

}  // namespace

std::string_view visibilityLabel(mastodon::Visibility visibility) {
  switch (visibility) {
    case mastodon::Visibility::Public: return "Public";
    case mastodon::Visibility::Unlisted: return "Unlisted";
    case mastodon::Visibility::Private: return "Followers only";
    case mastodon::Visibility::Direct: return "Mentioned people only";
  }
  return "Public";
}

ComposerEditor::ComposerEditor(const TRect& bounds)
    : TMemo(bounds, nullptr, nullptr, nullptr, bufferSize) {
  lineEndingType = eolLf;
  growMode = gfGrowHiX | gfGrowHiY;
  helpCtx = hcComposer;
}

void ComposerEditor::draw() {
  TMemo::draw();
  if (bufLen == 0) {
    TDrawBuffer b;
    const ushort width = b.moveStr(0, placeholderText, attr(colors::placeholder), ushort(size.x));
    writeLine(0, 0, short(width), 1, b);
  }
}

void ComposerEditor::handleEvent(TEvent& event) {
  const bool mayEdit = event.what & (evKeyDown | evMouseDown | evCommand);
  TMemo::handleEvent(event);
  if (mayEdit) message(owner, evBroadcast, cmComposerChanged, this);
}

std::string ComposerEditor::text() {
  std::string result(bufLen, '\0');
  if (bufLen > 0) result.resize(getText(0, TSpan<char>(result.data(), result.size())));
  return result;
}

void ComposerEditor::setText(std::string_view text) {
  setBufLen(0);
  if (!text.empty()) insert(text);
  drawView();
}

void ComposerEditor::insert(std::string_view text) {
  insertText(text.data(), uint(text.size()), False);
}

std::string ComposerEditor::charBeforeCursor() {
  return curPtr == 0 ? std::string() : std::string(1, bufChar(curPtr - 1));
}

std::string ComposerEditor::charAfterCursor() {
  return curPtr >= bufLen ? std::string() : std::string(1, bufChar(curPtr));
}

BoxView::BoxView(const TRect& bounds, std::uint8_t color) : TView(bounds), color_(color) {
  growMode = gfGrowHiX | gfGrowHiY;
}

void BoxView::draw() {
  if (size.x < 2 || size.y < 2) return;
  const TColorAttr color = attr(color_);
  TDrawBuffer b;
  auto edge = [&](char left, char fill, char right) {
    b.moveChar(0, left, color, 1);
    b.moveChar(1, fill, color, ushort(size.x - 2));
    b.moveChar(ushort(size.x - 1), right, color, 1);
  };
  edge('\xDA', '\xC4', '\xBF');  // ┌─┐
  writeLine(0, 0, short(size.x), 1, b);
  edge('\xB3', ' ', '\xB3');  // │ │
  writeLine(0, 1, short(size.x), short(size.y - 2), b);
  edge('\xC0', '\xC4', '\xD9');  // └─┘
  writeLine(0, short(size.y - 1), short(size.x), 1, b);
}

ComposerInfo::ComposerInfo(const TRect& bounds, ComposerWindow& composer)
    : TView(bounds), composer_(composer) {
  growMode = gfGrowHiX;
}

void ComposerInfo::draw() {
  TDrawBuffer b;
  b.moveChar(0, ' ', attr(colors::composerLabel), ushort(size.x));
  const int remaining = composer_.remaining();
  const std::string counter = fmt::format("[ {} ]", remaining);
  const int counterLeft = size.x - unicode::displayWidth(counter);
  b.moveStr(ushort(std::max(counterLeft, 0)), counter,
            attr(remaining < 0 ? colors::counterOver : colors::counterOk));
  const int room = counterLeft - 2;
  if (!composer_.message().empty()) {
    b.moveStr(0, text::truncate(composer_.message(), room),
              attr(composer_.messageIsError() ? colors::error : colors::notice));
  } else {
    b.moveStr(0, text::truncate(composer_.summary(), room), attr(colors::composerValue));
  }
  writeLine(0, 0, short(size.x), 1, b);
}

ComposerWindow::ComposerWindow(const TRect& bounds, Session& session)
    : TWindowInit(&TWindow::initFrame), ThemedWindow(bounds, "Compose Toot", 3), session_(session) {
  const TRect extent = getExtent();
  info_ = new ComposerInfo(TRect(2, 1, extent.b.x - 2, 2), *this);
  insert(info_);
  insert(new BoxView(TRect(2, 2, extent.b.x - 2, extent.b.y - 1), colors::composerBox));
  editor_ = new ComposerEditor(TRect(3, 3, extent.b.x - 3, extent.b.y - 2));
  insert(editor_);
  helpCtx = hcComposer;
}

ComposerWindow::~ComposerWindow() {
  if (onDestroy) onDestroy();
}

int ComposerWindow::remaining() {
  const auto& instance = session_.instance();
  return instance.maxCharacters -
         compose::countableLength(spoiler_ + editor_->text(), instance.charactersReservedPerUrl);
}

std::string ComposerWindow::summary() const {
  std::string text = replyToId_.empty() ? fmt::format("To: {}", visibilityLabel(visibility_))
                                        : fmt::format("Reply to {} \u2219 {}", replyToHandle_,
                                                      visibilityLabel(visibility_));
  if (!spoiler_.empty()) text += " \u2219 CW: " + spoiler_;
  return text;
}

void ComposerWindow::showMessage(std::string text, bool error) {
  message_ = std::move(text);
  messageIsError_ = error;
  info_->drawView();
}

void ComposerWindow::post() {
  if (posting_) return;
  const std::string text = editor_->text();
  if (strings::trim(text).empty()) {
    showMessage("Type something to toot first", true);
    editor_->select();
    return;
  }
  if (const int left = remaining(); left < 0) {
    showMessage(fmt::format("{} characters over the limit", -left), true);
    editor_->select();
    return;
  }
  posting_ = true;
  showMessage("Posting\u2026", false);
  NewStatus status{text, spoiler_, visibility_, replyToId_, !spoiler_.empty()};
  session_.post(std::move(status),
                [this, alive = std::weak_ptr<bool>(alive_)](const Result<mastodon::Status>& result) {
                  if (alive.expired()) return;
                  posting_ = false;
                  if (result) {
                    clear();
                    showMessage("Tooted!", false);
                  } else {
                    showMessage(describe(result.error()), true);
                  }
                });
}

void ComposerWindow::startReply(const mastodon::Status& status) {
  replyToId_ = status.id;
  replyToHandle_ = "@" + session_.handle(status.account);
  visibility_ = status.visibility;
  if (!status.spoilerText.empty()) spoiler_ = status.spoilerText;
  std::string mentions = replyToHandle_ + " ";
  const std::string self = session_.account().acct;
  for (const auto& mention : status.mentions)
    if (mention.acct != self && "@" + mention.acct != replyToHandle_)
      mentions += "@" + mention.acct + " ";
  editor_->setText(mentions);
  message_.clear();
  info_->drawView();
}

void ComposerWindow::forgetReply() {
  replyToId_.clear();
  replyToHandle_.clear();
  info_->drawView();
}

void ComposerWindow::clear() {
  editor_->setText("");
  replyToId_.clear();
  replyToHandle_.clear();
  spoiler_.clear();
  visibility_ = mastodon::Visibility::Public;
  message_.clear();
  info_->drawView();
}

void ComposerWindow::insertEmoji(std::string_view shortcode) {
  editor_->insert(compose::shortcodeInsertion(editor_->charBeforeCursor(), shortcode,
                                              editor_->charAfterCursor()));
  editor_->select();
  info_->drawView();
}

void ComposerWindow::setVisibility(mastodon::Visibility visibility) {
  visibility_ = visibility;
  info_->drawView();
}

void ComposerWindow::setSpoiler(std::string spoiler) {
  spoiler_ = std::move(spoiler);
  info_->drawView();
}

void ComposerWindow::handleEvent(TEvent& event) {
  ThemedWindow::handleEvent(event);
  if (event.what == evBroadcast) {
    if (event.message.command == cmComposerChanged) {
      if (!posting_) message_.clear();
      info_->drawView();
    } else if (event.message.command == cmSessionChanged) {
      info_->drawView();
    }
  }
}

void ComposerWindow::sizeLimits(TPoint& min, TPoint& max) {
  ThemedWindow::sizeLimits(min, max);
  min.x = 30;
  min.y = 6;
}

}  // namespace turbotoot::ui
