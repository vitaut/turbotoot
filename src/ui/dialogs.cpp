#include "ui/dialogs.h"

#include <fmt/format.h>

#include <algorithm>
#include <cstring>
#include <iterator>
#include <vector>

#include "core/compose.h"
#include "core/logo.h"
#include "core/strings.h"
#include "core/text_layout.h"
#include "platform/platform.h"
#include "ui/art.h"
#include "ui/commands.h"
#include "ui/composer.h"

namespace turbotoot::ui {
namespace {

enum HistoryId : uchar { instanceHistory = 1, searchHistory = 2 };

TDialog* makeDialog(int width, int height, TStringView title) {
  auto* dialog = new TDialog(TRect(0, 0, width, height), title);
  dialog->options |= ofCentered;
  dialog->helpCtx = hcDialog;
  return dialog;
}

void addOkCancel(TDialog* dialog, TStringView okTitle = "O~K~") {
  const int w = dialog->size.x, h = dialog->size.y;
  dialog->insert(new TButton(TRect(w - 26, h - 3, w - 14, h - 1), okTitle, cmOK, bfDefault));
  dialog->insert(new TButton(TRect(w - 13, h - 3, w - 2, h - 1), "Cancel", cmCancel, bfNormal));
}

ushort run(TDialog* dialog) { return TProgram::deskTop->execView(dialog); }

void setInputText(TInputLine* input, std::string_view text) {
  std::vector<char> buffer(input->dataSize(), '\0');
  std::copy_n(text.data(), std::min(text.size(), buffer.size() - 1), buffer.data());
  input->setData(buffer.data());
}

// Shows an input line dialog until the user cancels or `accept` returns a value.
template <typename Accept>
auto askText(TStringView title, TStringView label, const std::string& initial, TStringView hint,
             uchar history, TStringView okTitle, Accept accept) -> decltype(accept(std::string())) {
  TDialog* dialog = makeDialog(56, hint.empty() ? 9 : 11, title);
  auto* input = new TInputLine(TRect(3, 3, history ? 50 : 53, 4), 256);
  dialog->insert(input);
  if (history) dialog->insert(new THistory(TRect(50, 3, 53, 4), input, history));
  dialog->insert(new TLabel(TRect(2, 2, 40, 3), label, input));
  if (!hint.empty()) dialog->insert(new TStaticText(TRect(3, 5, 53, 7), hint));
  addOkCancel(dialog, okTitle);
  setInputText(input, initial);
  input->select();
  decltype(accept(std::string())) result;
  while (run(dialog) == cmOK) {
    message(dialog, evBroadcast, cmRecordHistory, nullptr);
    if ((result = accept(std::string(input->data)))) break;
  }
  TObject::destroy(dialog);
  return result;
}

// Shows the address of the authorization page with buttons to copy and open it.
class AuthorizeDialog : public TDialog {
 public:
  AuthorizeDialog(const TRect& bounds, std::string url)
      : TWindowInit(&TDialog::initFrame), TDialog(bounds, "Sign In"), url_(std::move(url)) {
    options |= ofCentered;
    helpCtx = hcDialog;
  }

  void handleEvent(TEvent& event) override {
    TDialog::handleEvent(event);
    if (event.what != evCommand) return;
    switch (event.message.command) {
      case cmCopyLink:
        TClipboard::setText(url_);
        note->setText("%s", "The link is on the clipboard.");
        break;
      case cmOpenBrowser:
        note->setText("%s",
                      platform::openInBrowser(url_) ? "Opened the web browser." : "Cannot start a browser.");
        break;
      default:
        return;
    }
    clearEvent(event);
  }

  TParamText* note = nullptr;

 private:
  std::string url_;
};

// A line of the keyboard reference: keys and what they do, or just text.
struct HelpEntry {
  const char* keys;
  const char* text;
};

constexpr HelpEntry helpEntries[] = {
    {nullptr, ""},
    {nullptr, " ~turbotoot~ \u2500\u2500 keyboard reference"},
    {nullptr, ""},
    {nullptr, " ~Everywhere~"},
    {"~F1~", "This help"},
    {"~F2~", "Post the toot in the composer"},
    {"~F3~", "Search toots, people and #hashtags"},
    {"~F4~", "Boost or unboost the selected toot"},
    {"~F5~", "Refresh the timeline"},
    {"~F6~ / ~Shift+F6~", "Next / previous window"},
    {"~Alt+1~ .. ~Alt+3~", "Navigator, timeline, composer"},
    {"~F10~", "Menu bar (or ~Alt~ + the red letter)"},
    {"~Ctrl+F5~", "Move or resize the window"},
    {"~Alt+F3~", "Close the window"},
    {"~Alt+X~", "Exit"},
    {nullptr, ""},
    {nullptr, " ~Timeline~"},
    {"~Up~ / ~Down~", "Select a toot"},
    {"~PgUp~ / ~PgDn~", "Scroll; older toots load at the end"},
    {"~Space~ / ~Enter~", "Show or hide a content warning"},
    {"~Ctrl+R~", "Reply to the selected toot"},
    {"~Ctrl+F~", "Favourite"},
    {"~Ctrl+B~", "Bookmark"},
    {nullptr, ""},
    {nullptr, " ~Composer~"},
    {"~Ctrl+N~", "New toot"},
    {"~Ctrl+E~", "Insert a custom emoji"},
    {"~Shift+Del~", "Cut"},
    {"~Ctrl+Ins~", "Copy"},
    {"~Shift+Ins~", "Paste"},
    {"~Ctrl+U~", "Undo"},
    {nullptr, ""},
    {nullptr, " ~Emoji picker~"},
    {"Typing", "Search by shortcode or category"},
    {"Arrows", "Pick an emoji"},
    {"~Enter~", "Insert it into the composer"},
    {"~Alt+M~", "Switch between pictures and shortcodes"},
    {nullptr, ""},
    {nullptr, " The mouse works too: click, double-click, drag and scroll."},
};

class HelpText : public TScroller {
 public:
  HelpText(const TRect& bounds, TScrollBar* vertical) : TScroller(bounds, nullptr, vertical) {
    growMode = gfGrowHiX | gfGrowHiY;
    constexpr int keyColumn = 3, textColumn = 24;
    int width = 0;
    for (const HelpEntry& entry : helpEntries) {
      std::string line = entry.text;
      if (entry.keys) {
        const int padding = std::max(textColumn - keyColumn - cstrlen(entry.keys), 1);
        line = std::string(keyColumn, ' ') + entry.keys + std::string(std::size_t(padding), ' ') + line;
      }
      width = std::max(width, cstrlen(line));
      lines_.push_back(std::move(line));
    }
    setLimit(width, int(lines_.size()));
  }

  void draw() override {
    const TAttrPair color = getColor(0x0201);
    TDrawBuffer b;
    for (int y = 0; y < size.y; ++y) {
      b.moveChar(0, ' ', color[0], ushort(size.x));
      const std::size_t line = std::size_t(delta.y + y);
      if (line < lines_.size()) b.moveCStr(0, lines_[line], color, ushort(size.x), ushort(delta.x));
      writeLine(0, short(y), short(size.x), 1, b);
    }
  }

 private:
  std::vector<std::string> lines_;
};

// The logo in the chosen picture style, one logo pixel per half cell.
class LogoView : public TView {
 public:
  static constexpr int columns = logo::width, rows = logo::height / 2;

  LogoView(TPoint topLeft, ArtCache& art)
      : TView(TRect(topLeft.x, topLeft.y, topLeft.x + columns, topLeft.y + rows)), art_(art) {
    eventMask |= evBroadcast;
  }

  void draw() override {
    // Enlarged so that the terminal's pixels keep it sharp.
    static const image::Image picture = logo::picture(8);
    const Picture* art = art_.get("turbotoot:logo", picture, size.x, size.y, vga::Blue, pictureStyle());
    TDrawBuffer b;
    for (int y = 0; y < size.y; ++y) {
      b.moveChar(0, ' ', attr(vga::White, vga::Blue), ushort(size.x));
      if (art) drawPictureRow(b, 0, *art, y);
      writeLine(0, short(y), short(size.x), 1, b);
    }
  }

  void handleEvent(TEvent& event) override {
    TView::handleEvent(event);
    if (event.what == evBroadcast && event.message.command == cmImageLoaded) drawView();
  }

 private:
  ArtCache& art_;
};

}  // namespace

void showAbout(ArtCache& art) {
  constexpr int width = LogoView::columns + 12, textTop = LogoView::rows + 3;
  TDialog* dialog = makeDialog(width, textTop + 9, "About");
  dialog->insert(new LogoView(TPoint{6, 2}, art));
  dialog->insert(new TStaticText(
      TRect(2, textTop, width - 2, textTop + 5),
      fmt::format("\003turbotoot {}\n\003The fediverse in glorious 16 colors.\n\n"
                  "\003A Mastodon client built with Turbo Vision.\n\003MIT License",
                  TURBOTOOT_VERSION)));
  dialog->insert(new TButton(TRect(width / 2 - 5, textTop + 6, width / 2 + 6, textTop + 8), "O~K~", cmOK,
                             bfDefault));
  run(dialog);
  TObject::destroy(dialog);
}

void showInstanceInfo(const mastodon::Instance& instance) {
  TDialog* dialog = makeDialog(56, 16, "Instance Information");
  std::string description = instance.description.empty() ? "(no description)" : instance.description;
  std::string lines;
  for (const std::string& line : text::wrapToStrings(description, 48)) lines += line + "\n";
  dialog->insert(new TStaticText(
      TRect(3, 2, 53, 12),
      fmt::format("Name:      {}\nAddress:   {}\nSoftware:  Mastodon {}\nLimit:     {} characters "
                  "per toot\n\n{}",
                  instance.title, instance.domain, instance.version, instance.maxCharacters, lines)));
  dialog->insert(new TButton(TRect(23, 13, 33, 15), "O~K~", cmOK, bfDefault));
  run(dialog);
  TObject::destroy(dialog);
}

std::optional<std::string> askInstance(TStringView title, const std::string& initial, TStringView okTitle) {
  return askText(title, "~I~nstance address", initial, "\003For example mastodon.social\n"
                 "\003or @you@fosstodon.org",
                 instanceHistory, okTitle, [](const std::string& text) -> std::optional<std::string> {
                   if (auto domain = compose::normalizeInstance(text)) return domain;
                   messageBox(fmt::format("\003\"{}\" does not look like an instance address.",
                                          text::truncate(text, 30)),
                              mfError | mfOKButton);
                   return std::nullopt;
                 });
}

std::optional<std::string> askAuthorizationCode(const std::string& instance, const std::string& url) {
  constexpr int width = 72, textWidth = width - 6;
  std::string link;
  for (std::size_t i = 0; i < url.size(); i += textWidth) link += url.substr(i, textWidth) + "\n";
  const int linkLines = std::min(int((url.size() + textWidth - 1) / textWidth), 6);

  const bool opened = platform::openInBrowser(url);
  const std::string intro =
      opened ? fmt::format("Your web browser shows the page of {} where you let turbotoot use your "
                           "account. Approve it there and type the code that it shows below.",
                           instance)
             : fmt::format("Open this page of {} in a web browser to let turbotoot use your account, "
                           "then type the code that it shows below.",
                           instance);
  std::string introLines;
  const std::vector<std::string> wrapped = text::wrapToStrings(intro, textWidth);
  for (const std::string& line : wrapped) introLines += line + "\n";

  const int introTop = 2, linkTop = introTop + int(wrapped.size()) + 1;
  const int buttonsTop = linkTop + linkLines + 1, inputTop = buttonsTop + 4;
  auto* dialog = new AuthorizeDialog(TRect(0, 0, width, inputTop + 5), url);
  dialog->insert(new TStaticText(TRect(3, introTop, width - 3, linkTop - 1), introLines));
  dialog->insert(new TStaticText(TRect(3, linkTop, width - 3, linkTop + linkLines), link));
  dialog->insert(new TButton(TRect(3, buttonsTop, 18, buttonsTop + 2), "Cop~y~ link", cmCopyLink, bfNormal));
  dialog->insert(
      new TButton(TRect(19, buttonsTop, 37, buttonsTop + 2), "~O~pen browser", cmOpenBrowser, bfNormal));
  auto* note = new TParamText(TRect(39, buttonsTop, width - 3, buttonsTop + 1));
  dialog->note = note;
  dialog->insert(note);
  auto* input = new TInputLine(TRect(3, inputTop, 50, inputTop + 1), 256);
  dialog->insert(input);
  dialog->insert(new TLabel(TRect(2, inputTop - 1, 40, inputTop), "~A~uthorization code", input));
  addOkCancel(dialog, "~S~ign in");
  input->select();

  std::optional<std::string> result;
  while (run(dialog) == cmOK) {
    const std::string_view code = strings::trim(input->data);
    if (!code.empty()) {
      result = std::string(code);
      break;
    }
  }
  TObject::destroy(dialog);
  return result;
}

std::optional<std::string> askSearch(const std::string& previous) {
  return askText("Search", "~T~ext to find", previous,
                 "\003Searches toots and accounts. Start with\n\003# for hashtags or @ for people.",
                 searchHistory, "~S~earch", [](const std::string& text) -> std::optional<std::string> {
                   if (strings::trim(text).empty()) return std::nullopt;
                   return std::string(strings::trim(text));
                 });
}

std::optional<std::string> askContentWarning(const std::string& current) {
  return askText("Content Warning", "~W~arning text (empty for none)", current, "", 0, "O~K~",
                 [](const std::string& text) -> std::optional<std::string> {
                   return std::string(strings::trim(text));
                 });
}

std::optional<mastodon::Visibility> askVisibility(mastodon::Visibility current) {
  using mastodon::Visibility;
  constexpr Visibility choices[] = {Visibility::Public, Visibility::Unlisted, Visibility::Private,
                                    Visibility::Direct};
  TDialog* dialog = makeDialog(44, 11, "Visibility");
  auto* buttons = new TRadioButtons(
      TRect(3, 3, 41, 7),
      new TSItem("~P~ublic", new TSItem("~U~nlisted, quiet public",
                                        new TSItem("~F~ollowers only",
                                                   new TSItem("~M~entioned people only", nullptr)))));
  dialog->insert(buttons);
  dialog->insert(new TLabel(TRect(2, 2, 30, 3), "~W~ho can see the toot", buttons));
  addOkCancel(dialog);
  ushort value = ushort(std::find(std::begin(choices), std::end(choices), current) - std::begin(choices));
  buttons->setData(&value);
  buttons->select();
  std::optional<Visibility> result;
  if (run(dialog) == cmOK) {
    buttons->getData(&value);
    result = choices[std::min<std::size_t>(value, std::size(choices) - 1)];
  }
  TObject::destroy(dialog);
  return result;
}

namespace {

// A yellow disk with soft edges.
const image::Image& disk() {
  static const image::Image picture = [] {
    constexpr int size = 256, samples = 2;
    constexpr double radius = size * 0.47;
    image::Image result{size, size, std::vector<image::Rgba>(size * size)};
    for (int y = 0; y < size; ++y) {
      for (int x = 0; x < size; ++x) {
        int inside = 0;
        for (int sy = 0; sy < samples; ++sy) {
          for (int sx = 0; sx < samples; ++sx) {
            const double dx = x + (sx + 0.5) / samples - size / 2.0;
            const double dy = y + (sy + 0.5) / samples - size / 2.0;
            inside += dx * dx + dy * dy <= radius * radius;
          }
        }
        result.pixels[std::size_t(y * size + x)] = {255, 255, 85,
                                                    std::uint8_t(255 * inside / (samples * samples))};
      }
    }
    return result;
  }();
  return picture;
}

// The disk drawn in the style chosen in `choice`, which shows how smooth it
// is and whether the terminal draws it at all.
class PicturePreview : public TView {
 public:
  PicturePreview(const TRect& bounds, TCluster& choice, ArtCache& art)
      : TView(bounds), choice_(choice), art_(art) {
    eventMask |= evBroadcast;
  }

  void draw() override {
    int style = 0;
    while (style < 4 && !choice_.mark(style)) ++style;
    const Picture* picture = art_.get("turbotoot:disk", disk(), size.x, size.y, vga::Blue, PictureStyle(style));
    TDrawBuffer b;
    for (int y = 0; y < size.y; ++y) {
      b.moveChar(0, ' ', attr(vga::White, vga::Blue), ushort(size.x));
      if (picture) drawPictureRow(b, 0, *picture, y);
      writeLine(0, short(y), short(size.x), 1, b);
    }
  }

  void handleEvent(TEvent& event) override {
    TView::handleEvent(event);
    if (event.what == evBroadcast && event.message.command == cmImageLoaded) drawView();
  }

 private:
  TCluster& choice_;
  ArtCache& art_;
};

// Radio buttons that redraw a preview of the selected item.
class PreviewedRadioButtons : public TRadioButtons {
 public:
  using TRadioButtons::TRadioButtons;

  void setPreview(TView* preview) { preview_ = preview; }

  void movedTo(int item) override {
    TRadioButtons::movedTo(item);
    if (preview_) preview_->drawView();
  }

  void press(int item) override {
    TRadioButtons::press(item);
    if (preview_) preview_->drawView();
  }

 private:
  TView* preview_ = nullptr;
};

}  // namespace

std::optional<Preferences> askPreferences(const Preferences& current, ArtCache& art) {
  TDialog* dialog = makeDialog(52, 18, "Preferences");
  auto* boxes = new TCheckBoxes(
      TRect(3, 3, 49, 5), new TSItem("Show ~a~vatars and emoji pictures",
                                     new TSItem("Use the ~t~erminal's own 16 colors", nullptr)));
  dialog->insert(boxes);
  dialog->insert(new TLabel(TRect(2, 2, 30, 3), "~D~isplay", boxes));
  auto* styles = new PreviewedRadioButtons(
      TRect(3, 7, 33, 12),
      new TSItem("~H~alves (every font)",
                 new TSItem("~Q~uadrants",
                            new TSItem("~S~extants",
                                       new TSItem("~O~ctants", new TSItem("~P~ixels (Kitty graphics)", nullptr))))));
  if (!terminalShowsPixels() && current.style != PictureStyle::Pixels)
    styles->setButtonState(1 << int(PictureStyle::Pixels), false);
  dialog->insert(styles);
  dialog->insert(new TLabel(TRect(2, 6, 30, 7), "Draw pictures ~w~ith", styles));
  auto* preview = new PicturePreview(TRect(36, 7, 48, 12), *styles, art);
  dialog->insert(preview);
  styles->setPreview(preview);
  dialog->insert(new TStaticText(TRect(3, 12, 49, 15),
                                 "Finer blocks show more detail. Pick them if\n"
                                 "the circle on the right looks round. Pixels\n"
                                 "need a terminal like kitty or Ghostty."));
  addOkCancel(dialog);
  ushort value = ushort((current.showImages ? 1 : 0) | (current.terminalColors ? 2 : 0));
  boxes->setData(&value);
  ushort style = ushort(current.style);
  styles->setData(&style);
  boxes->select();
  std::optional<Preferences> result;
  if (run(dialog) == cmOK) {
    styles->getData(&style);
    result = Preferences{boxes->mark(0), boxes->mark(1), PictureStyle(std::min<ushort>(style, 4))};
  }
  TObject::destroy(dialog);
  return result;
}

HelpWindow::HelpWindow(const TRect& bounds)
    : TWindowInit(&TWindow::initFrame),
      ThemedWindow(bounds, "Keyboard Help", wnNoNumber, ui::helpWindow) {
  TScrollBar* scrollBar = standardScrollBar(sbVertical | sbHandleKeyboard);
  TRect inner = getExtent();
  inner.grow(-1, -1);
  insert(new HelpText(inner, scrollBar));
}

}  // namespace turbotoot::ui
