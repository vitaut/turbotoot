#include "ui/app.h"

#include <fmt/format.h>

#include <algorithm>
#include <cstdint>
#include <utility>

#include "core/strings.h"
#include "ui/commands.h"
#include "ui/composer.h"
#include "ui/desktop.h"
#include "ui/dialogs.h"
#include "ui/emoji_dialog.h"
#include "ui/navigator.h"
#include "ui/theme.h"
#include "ui/timeline_view.h"

namespace turbotoot::ui {
namespace {

// Status line hints for menu items, as in the Turbo Pascal IDE.
const char* menuHint(ushort command) {
  switch (command) {
    case cmConnect: return "Switch to another Mastodon instance";
    case cmSignIn: return "Let turbotoot use your account on an instance";
    case cmSignOut: return "Make turbotoot forget your account on this instance";
    case cmDosShell: return "Leave turbotoot for a while ('fg' brings it back)";
    case cmQuit: return "Exit turbotoot";
    case cmUndo: return "Undo the last change in the composer";
    case cmCut: return "Move the selected text to the clipboard";
    case cmCopy: return "Copy the selected text to the clipboard";
    case cmPaste: return "Insert the clipboard at the cursor";
    case cmClear: return "Delete the selected text";
    case cmInsertEmoji: return "Pick a custom emoji of this instance";
    case cmPreferences: return "Pictures and colors";
    case cmNewToot: return "Start a new toot";
    case cmPost: return "Send the toot in the composer";
    case cmReply: return "Reply to the selected toot";
    case cmBoost: return "Boost or unboost the selected toot";
    case cmFavourite: return "Favourite or unfavourite the selected toot";
    case cmBookmark: return "Bookmark or unbookmark the selected toot";
    case cmVisibility: return "Choose who can see your toot";
    case cmContentWarning: return "Hide your toot behind a warning";
    case cmToggleSpoiler: return "Show or hide the content behind a warning";
    case cmSearch: return "Search toots, accounts and hashtags";
    case cmShowSearch: return "Show the last search results again";
    case cmShowHome: return "Toots from people you follow";
    case cmShowLocal: return "Public toots from this instance";
    case cmShowFederated: return "Public toots from every instance this one knows";
    case cmShowNotifications: return "Mentions, follows, boosts and favourites";
    case cmShowBookmarks: return "Toots you bookmarked";
    case cmShowFavourites: return "Toots you favourited";
    case cmRefresh: return "Reload the newest toots";
    case cmLoadOlder: return "Load the next page of older toots";
    case cmInstanceInfo: return "About the instance you are connected to";
    case cmTile: return "Arrange windows side by side";
    case cmCascade: return "Stack windows on top of each other";
    case cmDefaultLayout: return "Put the windows back where they started";
    case cmResize: return "Move or resize the window with the arrow keys";
    case cmZoom: return "Enlarge or restore the window";
    case cmNext: return "Go to the next window";
    case cmPrev: return "Go to the previous window";
    case cmClose: return "Close the window";
    case cmFocusNavigator: return "Go to the list of timelines";
    case cmFocusTimeline: return "Go to the timeline";
    case cmFocusComposer: return "Go to the composer";
    case cmKeyboardHelp: return "List every keyboard shortcut";
    case cmAbout: return "Version and license";
    default: return "";
  }
}

class StatusLine : public TStatusLine {
 public:
  using TStatusLine::TStatusLine;

  const char* hint(ushort context) override {
    if (context >= hcMenuItem && context <= hcMenuItemLast) return menuHint(ushort(context - hcMenuItem));
    return "";
  }
};

TMenuItem& item(TStringView name, ushort command, TKey key = kbNoKey, TStringView keyName = {}) {
  return *new TMenuItem(name, command, key, menuHelp(command), keyName);
}

int composerHeight(int desktopHeight) { return std::clamp(desktopHeight / 4, 6, 9); }

int windowTop(int desktopHeight) { return desktopHeight >= 30 ? 2 : 1; }

void notice(const std::string& text, ushort options) {
  TRect bounds(0, 0, 54, 11);
  bounds.move((TProgram::deskTop->size.x - bounds.b.x) / 2, (TProgram::deskTop->size.y - bounds.b.y) / 2);
  messageBoxRect(bounds, text, options);
}

void failed(std::string_view what, const Error& error) {
  notice(fmt::format("\003{}:\n\n\003{}", what, describe(error)), mfError | mfOKButton);
}

}  // namespace

Application::Application(std::shared_ptr<Backend> backend, Options appOptions)
    : TProgInit(&Application::initStatusLine, &Application::initMenuBar, &Application::initDeskTop),
      options_(std::move(appOptions)),
      runner_([] { TEventQueue::wakeUp(); }),
      session_(std::move(backend), runner_),
      art_(session_, runner_, [this] { broadcast(cmImageLoaded); }),
      instance_(options_.instance) {
  refreshPalette();
  if (terminalShowsPixels() || pictureStyle() == PictureStyle::Pixels) session_.setImageSize(pixelImageSize());
  session_.setListener(this);
  navigator();
  composer();
  showSource(options_.startSource);
  session_.start();
  if (session_.signedIn()) session_.refreshNotifications();
  updateCommands();
}

TMenuBar* Application::initMenuBar(TRect bounds) {
  bounds.b.y = bounds.a.y + 1;
  TSubMenu& file = *new TSubMenu("~F~ile", kbAltF) +
                   item("~C~onnect to instance...", cmConnect) +
                   item("~S~ign in...", cmSignIn) +
                   item("Sign ~o~ut", cmSignOut) +
                   newLine() +
                   item("~D~OS shell", cmDosShell) +
                   item("E~x~it", cmQuit, kbAltX, "Alt+X");
  TSubMenu& edit = *new TSubMenu("~E~dit", kbAltE) +
                   item("~U~ndo", cmUndo, kbCtrlU, "Ctrl+U") +
                   newLine() +
                   item("Cu~t~", cmCut, kbShiftDel, "Shift+Del") +
                   item("~C~opy", cmCopy, kbCtrlIns, "Ctrl+Ins") +
                   item("~P~aste", cmPaste, kbShiftIns, "Shift+Ins") +
                   item("C~l~ear", cmClear, kbCtrlDel, "Ctrl+Del") +
                   newLine() +
                   item("Insert ~e~moji...", cmInsertEmoji, kbCtrlE, "Ctrl+E") +
                   newLine() +
                   item("Pre~f~erences...", cmPreferences);
  TSubMenu& toot = *new TSubMenu("~T~oot", kbAltT) +
                   item("~N~ew toot", cmNewToot, kbCtrlN, "Ctrl+N") +
                   item("~P~ost", cmPost, kbF2, "F2") +
                   item("~R~eply", cmReply, kbCtrlR, "Ctrl+R") +
                   newLine() +
                   item("~B~oost", cmBoost, kbF4, "F4") +
                   item("~F~avourite", cmFavourite, kbCtrlF, "Ctrl+F") +
                   item("Boo~k~mark", cmBookmark, kbCtrlB, "Ctrl+B") +
                   item("~S~how/hide warning", cmToggleSpoiler, kbNoKey, "Space") +
                   newLine() +
                   item("~V~isibility...", cmVisibility) +
                   item("Content ~w~arning...", cmContentWarning);
  TSubMenu& search = *new TSubMenu("~S~earch", kbAltS) +
                     item("~F~ind...", cmSearch, kbF3, "F3") +
                     item("Last ~r~esults", cmShowSearch);
  TSubMenu& federate = *new TSubMenu("Fe~d~erate", kbAltD) +
                       item("~H~ome timeline", cmShowHome) +
                       item("~N~otifications", cmShowNotifications) +
                       item("~L~ocal timeline", cmShowLocal) +
                       item("~F~ederated timeline", cmShowFederated) +
                       item("~B~ookmarks", cmShowBookmarks) +
                       item("F~a~vourites", cmShowFavourites) +
                       newLine() +
                       item("~R~efresh", cmRefresh, kbF5, "F5") +
                       item("Load ~o~lder toots", cmLoadOlder) +
                       newLine() +
                       item("~I~nstance information...", cmInstanceInfo);
  TSubMenu& window = *new TSubMenu("~W~indow", kbAltW) +
                     item("~T~ile", cmTile) +
                     item("C~a~scade", cmCascade) +
                     item("~D~efault layout", cmDefaultLayout) +
                     newLine() +
                     item("~S~ize/Move", cmResize, kbCtrlF5, "Ctrl+F5") +
                     item("~Z~oom", cmZoom) +
                     item("~N~ext", cmNext, kbF6, "F6") +
                     item("~P~revious", cmPrev, kbShiftF6, "Shift+F6") +
                     item("~C~lose", cmClose, kbAltF3, "Alt+F3") +
                     newLine() +
                     item("~1~ Navigator", cmFocusNavigator, kbNoKey, "Alt+1") +
                     item("~2~ Timeline", cmFocusTimeline, kbNoKey, "Alt+2") +
                     item("~3~ Composer", cmFocusComposer, kbNoKey, "Alt+3");
  TSubMenu& help = *new TSubMenu("~H~elp", kbAltH) +
                   item("~K~eyboard...", cmKeyboardHelp, kbF1, "F1") +
                   item("~A~bout...", cmAbout);
  return new TMenuBar(bounds, file + edit + toot + search + federate + window + help);
}

TStatusLine* Application::initStatusLine(TRect bounds) {
  bounds.a.y = bounds.b.y - 1;
  return new StatusLine(
      bounds,
      *new TStatusDef(hcMenuItem, hcMenuItemLast) +
          *new TStatusItem("~F1~ Help", kbF1, cmKeyboardHelp) +
      *new TStatusDef(hcComposer, hcComposer) +
          *new TStatusItem("~F1~ Help", kbF1, cmKeyboardHelp) +
          *new TStatusItem("~F2~ Post", kbF2, cmPost) +
          *new TStatusItem("~Ctrl+E~ Emoji", kbCtrlE, cmInsertEmoji) +
          *new TStatusItem("~F6~ Next", kbF6, cmNext) +
          *new TStatusItem("~F10~ Menu", kbF10, cmMenu) +
      *new TStatusDef(hcEmojiPicker, hcEmojiPicker) +
          *new TStatusItem("~Enter~ Insert", kbNoKey, cmOK) +
          *new TStatusItem("~Esc~ Cancel", kbNoKey, cmCancel) +
      *new TStatusDef(hcDialog, hcDialog) +
          *new TStatusItem("~Enter~ OK", kbNoKey, cmOK) +
          *new TStatusItem("~Esc~ Cancel", kbNoKey, cmCancel) +
      *new TStatusDef(0, 0xFFFF) +
          *new TStatusItem("~F1~ Help", kbF1, cmKeyboardHelp) +
          *new TStatusItem("~F2~ Post", kbF2, cmPost) +
          *new TStatusItem("~F3~ Search", kbF3, cmSearch) +
          *new TStatusItem("~F4~ Boost", kbF4, cmBoost) +
          *new TStatusItem("~F5~ Refresh", kbF5, cmRefresh) +
          *new TStatusItem("~F10~ Menu", kbF10, cmMenu));
}

TDeskTop* Application::initDeskTop(TRect bounds) {
  bounds.a.y++;
  bounds.b.y--;
  return new Desktop(bounds);
}

TPalette& Application::getPalette() const { return applicationPalette(); }

TRect Application::getTileRect() {
  TRect bounds = deskTop->getExtent();
  bounds.a.y += 1;  // Keep the banner visible.
  return bounds;
}

void Application::shutDown() {
  // No background result may arrive while windows are torn down, and slow
  // servers must not hold up quitting.
  session_.shutDown();
  if (options_.connector) options_.connector->shutDown();
  runner_.stop();
  session_.setListener(nullptr);
  art_.clear();
  TApplication::shutDown();
}

void Application::getEvent(TEvent& event) {
  TApplication::getEvent(event);
  if (!options_.mouse && (event.what & evMouse)) event.what = evNothing;
}

void Application::idle() {
  TApplication::idle();
  runner_.drainCompletions();
  updateCommands();
}

void Application::handleEvent(TEvent& event) {
  TApplication::handleEvent(event);
  if (event.what == evBroadcast && event.message.command == cmTimerExpired && messageTimer_ &&
      event.message.infoPtr == messageTimer_) {
    messageTimer_ = nullptr;
    desktop().banner().clearMessage();
    return;
  }
  if (event.what != evCommand) return;
  if (const auto source = sourceForCommand(event.message.command)) {
    showSource(*source);
    clearEvent(event);
    return;
  }
  switch (event.message.command) {
    case cmConnect: connect(); break;
    case cmSignIn: signIn(); break;
    case cmRunLater:
      while (!later_.empty()) {
        auto action = std::move(later_.front());
        later_.pop_front();
        action();
      }
      break;
    case cmSignOut: signOut(); break;
    case cmPreferences: preferences(); break;
    case cmInsertEmoji: insertEmoji(); break;
    case cmNewToot: newToot(); break;
    case cmPost: post(); break;
    case cmReply: reply(); break;
    case cmBoost:
      interact(&Session::toggleReblog, &mastodon::Status::reblogged, "Boosted", "Unboosted");
      break;
    case cmFavourite:
      interact(&Session::toggleFavourite, &mastodon::Status::favourited, "Favourited",
               "Unfavourited");
      break;
    case cmBookmark:
      interact(&Session::toggleBookmark, &mastodon::Status::bookmarked, "Bookmarked",
               "Removed the bookmark from");
      break;
    case cmVisibility:
      if (auto visibility = askVisibility(composer().visibility())) composer().setVisibility(*visibility);
      break;
    case cmContentWarning:
      if (auto warning = askContentWarning(composer().spoiler())) composer().setSpoiler(*warning);
      break;
    case cmToggleSpoiler:
      if (timeline_) timeline_->view().toggleSpoiler();
      break;
    case cmSearch: search(); break;
    case cmRefresh: refresh(); break;
    case cmLoadOlder: loadOlder(); break;
    case cmInstanceInfo: showInstanceInfo(session_.instance()); break;
    case cmDefaultLayout: defaultLayout(); break;
    case cmFocusNavigator: navigator().select(); break;
    case cmFocusTimeline: timeline().select(); break;
    case cmFocusComposer: composer().select(); break;
    case cmKeyboardHelp: keyboardHelp(); break;
    case cmAbout: showAbout(art_); break;
    default: return;
  }
  clearEvent(event);
}

Desktop& Application::desktop() { return *static_cast<Desktop*>(deskTop); }

void Application::broadcast(ushort command) {
  if (deskTop) message(deskTop, evBroadcast, command, nullptr);
}

void Application::showMessage(std::string text, bool error) {
  desktop().banner().setMessage(std::move(text), error);
  if (messageTimer_) killTimer(messageTimer_);
  messageTimer_ = setTimer(error ? 8000 : 4000);
}

void Application::updateCommands() {
  const bool selected = timeline_ && timeline_->view().selectedStatus();
  TCommandSet tootCommands;
  for (ushort command : {cmReply, cmBoost, cmFavourite, cmBookmark, cmToggleSpoiler})
    tootCommands += command;
  if (selected)
    enableCommands(tootCommands);
  else
    disableCommands(tootCommands);
  auto enable = [](ushort command, bool enabled) {
    if (enabled)
      enableCommand(command);
    else
      disableCommand(command);
  };
  enable(cmShowSearch, !lastSearch_.empty());
  const bool idle = options_.connector && !busy_;
  enable(cmConnect, idle);
  enable(cmSignIn, idle);
  enable(cmSignOut, idle && !instance_.empty() && options_.connector->savedAccount(instance_));
}

void Application::accountChanged() { broadcast(cmSessionChanged); }

void Application::timelineChanged(TimelineKind) { broadcast(cmSessionChanged); }

void Application::notificationsChanged() {
  if (source_ == Source::Notifications && timeline_) session_.markNotificationsRead();
  broadcast(cmSessionChanged);
}

void Application::searchChanged() { broadcast(cmSessionChanged); }

void Application::statusChanged(const std::string&) { broadcast(cmSessionChanged); }

void Application::statusPosted(const mastodon::Status& status) {
  if (timeline_) timeline_->view().reveal(status.id);
  showMessage("Toot posted");
}

void Application::emojisChanged() { broadcast(cmSessionChanged); }

void Application::imageLoaded(const std::string&) { broadcast(cmImageLoaded); }

void Application::errorOccurred(const Error& error, std::string_view action) {
  showMessage(fmt::format("{} failed: {}", action, describe(error)), true);
}

TRect Application::navigatorBounds() const {
  const TRect desk = deskTop->getExtent();
  const int top = windowTop(desk.b.y);
  return TRect(1, top, 1 + NavigatorWindow::width, std::min(top + NavigatorWindow::height, desk.b.y - 1));
}

TRect Application::timelineBounds() const {
  const TRect desk = deskTop->getExtent();
  return TRect(NavigatorWindow::width + 3, windowTop(desk.b.y), desk.b.x - 2,
               desk.b.y - composerHeight(desk.b.y) - 2);
}

TRect Application::composerBounds() const {
  const TRect desk = deskTop->getExtent();
  return TRect(4, desk.b.y - composerHeight(desk.b.y) - 1, desk.b.x - 6, desk.b.y - 1);
}

void Application::defaultLayout() {
  TRect bounds = navigatorBounds();
  navigator().locate(bounds);
  bounds = composerBounds();
  composer().locate(bounds);
  bounds = timelineBounds();
  timeline().locate(bounds);
  timeline().select();
}

NavigatorWindow& Application::navigator() {
  if (!navigator_) {
    navigator_ = new NavigatorWindow(navigatorBounds(), session_);
    navigator_->onDestroy = [this] { navigator_ = nullptr; };
    deskTop->insert(navigator_);
    message(navigator_, evBroadcast, cmSourceChanged, reinterpret_cast<void*>(std::intptr_t(source_)));
  }
  return *navigator_;
}

TimelineWindow& Application::timeline() {
  if (!timeline_) {
    timeline_ = new TimelineWindow(timelineBounds(), session_, art_);
    timeline_->onDestroy = [this] { timeline_ = nullptr; };
    timeline_->setSource(source_);
    deskTop->insert(timeline_);
  }
  return *timeline_;
}

ComposerWindow& Application::composer() {
  if (!composer_) {
    composer_ = new ComposerWindow(composerBounds(), session_);
    composer_->onDestroy = [this] { composer_ = nullptr; };
    deskTop->insert(composer_);
  }
  return *composer_;
}

void Application::showSource(Source source) {
  source_ = source;
  TimelineWindow& window = timeline();
  window.setSource(source);
  window.select();
  if (const auto kind = timelineKind(source)) {
    const auto& feed = session_.timeline(*kind);
    if (!feed.loaded && !feed.loading) session_.refresh(*kind);
  } else if (source == Source::Notifications) {
    const auto& feed = session_.notifications();
    if (!feed.loaded && !feed.loading) session_.refreshNotifications();
    session_.markNotificationsRead();
  }
  message(deskTop, evBroadcast, cmSourceChanged, reinterpret_cast<void*>(std::intptr_t(source)));
}

void Application::refresh() {
  if (const auto kind = timelineKind(source_))
    session_.refresh(*kind);
  else if (source_ == Source::Notifications)
    session_.refreshNotifications();
  else if (!lastSearch_.empty())
    session_.search(lastSearch_);
}

void Application::loadOlder() {
  if (const auto kind = timelineKind(source_))
    session_.loadOlder(*kind);
  else if (source_ == Source::Notifications)
    session_.loadOlderNotifications();
}

void Application::interact(void (Session::*toggle)(const std::string&), bool mastodon::Status::*flag,
                           std::string_view done, std::string_view undone) {
  if (!timeline_) return;
  const mastodon::Status* status = timeline_->view().selectedStatus();
  if (!status) return;
  const std::string id = status->id;
  const std::string text =
      fmt::format("{} @{}'s toot", status->*flag ? undone : done, status->account.username);
  (session_.*toggle)(id);
  showMessage(text);
}

void Application::reply() {
  if (!timeline_) return;
  const mastodon::Status* status = timeline_->view().selectedStatus();
  if (!status) return;
  const mastodon::Status target = *status;
  ComposerWindow& window = composer();
  if (!strings::trim(window.text()).empty() &&
      messageBox("\003Replace the draft in the composer with a reply?",
                 mfConfirmation | mfYesButton | mfNoButton) != cmYes)
    return;
  window.select();
  window.startReply(target);
}

void Application::post() {
  ComposerWindow& window = composer();
  if (strings::trim(window.text()).empty() && !window.getState(sfActive)) {
    window.select();
    return;
  }
  window.post();
}

void Application::newToot() {
  ComposerWindow& window = composer();
  if (!strings::trim(window.text()).empty() &&
      messageBox("\003Discard the draft in the composer?", mfConfirmation | mfYesButton | mfNoButton) !=
          cmYes)
    return;
  window.clear();
  window.select();
}

void Application::insertEmoji() {
  if (const auto shortcode = pickEmoji(session_, art_)) {
    ComposerWindow& window = composer();
    window.select();
    window.insertEmoji(*shortcode);
  }
}

void Application::search() {
  if (const auto query = askSearch(lastSearch_)) {
    lastSearch_ = *query;
    session_.search(*query);
    showSource(Source::Search);
  }
}

void Application::preferences() {
  const Preferences now{showImages(), colorMode() == ColorMode::Terminal, pictureStyle()};
  if (const auto chosen = askPreferences(now, art_)) {
    setShowImages(chosen->showImages);
    if (chosen->style != now.style) {
      // Also frees the terminal's memory for pictures that are not shown any more.
      art_.clear();
      setPictureStyle(chosen->style);
    }
    setColorMode(chosen->terminalColors ? ColorMode::Terminal : ColorMode::Vga);
    redraw();
  }
}

void Application::keyboardHelp() {
  auto isHelp = [](TView* view, void*) -> Boolean { return dynamic_cast<HelpWindow*>(view) != nullptr; };
  if (TView* help = deskTop->firstThat(isHelp, nullptr)) {
    help->select();
    return;
  }
  const TRect desk = getTileRect();
  const int width = std::min(68, desk.b.x - 2), height = std::min(24, desk.b.y - desk.a.y);
  TRect bounds(0, 0, width, height);
  bounds.move((desk.b.x - width) / 2, desk.a.y + (desk.b.y - desk.a.y - height) / 2);
  deskTop->insert(new HelpWindow(bounds));
}

template <typename Work, typename Done>
void Application::withConnector(std::string progress, Work work, Done done) {
  if (!options_.connector || busy_) return;
  busy_ = true;
  updateCommands();
  showMessage(std::move(progress));
  runner_.submit([connector = options_.connector, work = std::move(work)] { return work(*connector); },
                 [this, done = std::move(done)](auto result) mutable {
                   busy_ = false;
                   desktop().banner().clearMessage();
                   done(std::move(result));
                 });
}

void Application::later(std::function<void()> action) {
  later_.push_back(std::move(action));
  TEvent event;
  event.what = evCommand;
  event.message.command = cmRunLater;
  event.message.infoPtr = nullptr;
  putEvent(event);
}

void Application::connect() {
  const auto address = askInstance("Connect to Instance", "", "~C~onnect");
  if (!address) return;
  withConnector(
      fmt::format("Connecting to {}\u2026", *address),
      [address = *address](Connector& connector) { return connector.connect(address); },
      [this, address = *address](Result<std::shared_ptr<Backend>> result) {
        if (!result) {
          later([address, error = result.error()] {
            failed(fmt::format("Cannot connect to {}", address), error);
          });
          return;
        }
        switchTo(address, std::move(result.value()));
        showMessage(fmt::format("Connected to {}{}", address, session_.signedIn() ? "" : ", signed out"));
      });
}

void Application::signIn() {
  const auto address = askInstance("Sign In", instance_, "~C~ontinue");
  if (!address) return;
  withConnector(
      fmt::format("Contacting {}\u2026", *address),
      [address = *address](Connector& connector) { return connector.startSignIn(address); },
      [this, address = *address](Result<std::string> result) {
        if (!result) {
          later([address, error = result.error()] {
            failed(fmt::format("Cannot sign in to {}", address), error);
          });
          return;
        }
        later([this, address, url = std::move(result.value())] { authorize(address, url); });
      });
}

void Application::authorize(const std::string& instance, const std::string& url) {
  const auto code = askAuthorizationCode(instance, url);
  if (!code) return;
  withConnector(
      fmt::format("Signing in to {}\u2026", instance),
      [instance, code = *code](Connector& connector) { return connector.finishSignIn(instance, code); },
      [this, instance](Result<Connector::SignedIn> result) {
        if (!result) {
          later([instance, error = result.error()] {
            failed(fmt::format("Cannot sign in to {}", instance), error);
          });
          return;
        }
        const std::string account = result.value().account.acct;
        switchTo(instance, std::move(result.value().backend));
        showSource(Source::Home);
        showMessage(fmt::format("Signed in as @{}@{}", account, instance));
      });
}

void Application::signOut() {
  if (!options_.connector || instance_.empty()) return;
  const auto account = options_.connector->savedAccount(instance_);
  if (!account) return;
  if (messageBox(fmt::format("\003Sign out of @{}@{}?", *account, instance_),
                 mfConfirmation | mfYesButton | mfNoButton) != cmYes)
    return;
  using SignedOut = std::pair<std::optional<Error>, std::shared_ptr<Backend>>;
  withConnector(
      fmt::format("Signing out of {}\u2026", instance_),
      [instance = instance_](Connector& connector) {
        std::optional<Error> problem = connector.signOut(instance);
        return SignedOut(std::move(problem), connector.connect(instance));
      },
      [this, instance = instance_](Result<SignedOut> result) {
        if (!result) {
          later([instance, error = result.error()] {
            failed(fmt::format("Cannot sign out of {}", instance), error);
          });
          return;
        }
        auto& [problem, backend] = result.value();
        switchTo(instance, std::move(backend));
        showMessage(fmt::format("Signed out of {}", instance));
        if (problem) {
          later([instance, error = *problem] {
            notice(fmt::format("\003Signed out, but {} could not be asked to invalidate the access "
                               "token:\n\n\003{}",
                               instance, describe(error)),
                   mfWarning | mfOKButton);
          });
        }
      });
}

void Application::switchTo(const std::string& instance, std::shared_ptr<Backend> backend) {
  session_.connect(std::move(backend));
  instance_ = instance;
  lastSearch_.clear();
  if (composer_) composer_->forgetReply();
  Source source = source_;
  if (source == Source::Search || (needsAccount(source) && !session_.signedIn())) source = Source::Local;
  showSource(source);
  if (session_.signedIn()) session_.refreshNotifications();
}

}  // namespace turbotoot::ui
