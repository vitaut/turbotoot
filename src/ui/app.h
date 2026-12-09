#pragma once

#include <deque>
#include <functional>
#include <memory>
#include <string>
#include <string_view>

#include "core/async_runner.h"
#include "core/backend.h"
#include "core/connector.h"
#include "core/session.h"
#include "ui/art.h"
#include "ui/source.h"
#include "ui/tv.h"

namespace turbotoot::ui {

class ComposerWindow;
class Desktop;
class NavigatorWindow;
class TimelineWindow;

struct Options {
  Source startSource = Source::Home;
  bool mouse = true;
  // Opens instances and signs in to them. Without it the File menu commands
  // for that are disabled.
  std::shared_ptr<Connector> connector;
  // The instance of the starting backend, or "" for the demo instance.
  std::string instance;
};

class Application : public TApplication, private SessionListener {
 public:
  Application(std::shared_ptr<Backend> backend, Options appOptions);

  void getEvent(TEvent& event) override;
  void handleEvent(TEvent& event) override;
  void idle() override;
  TPalette& getPalette() const override;
  TRect getTileRect() override;
  void shutDown() override;

  static TMenuBar* initMenuBar(TRect bounds);
  static TStatusLine* initStatusLine(TRect bounds);
  static TDeskTop* initDeskTop(TRect bounds);

 private:
  void accountChanged() override;
  void timelineChanged(TimelineKind kind) override;
  void notificationsChanged() override;
  void searchChanged() override;
  void statusChanged(const std::string& id) override;
  void statusPosted(const mastodon::Status& status) override;
  void emojisChanged() override;
  void imageLoaded(const std::string& url) override;
  void errorOccurred(const Error& error, std::string_view action) override;

  Desktop& desktop();
  void broadcast(ushort command);
  void showMessage(std::string text, bool error = false);
  void updateCommands();

  TRect navigatorBounds() const;
  TRect timelineBounds() const;
  TRect composerBounds() const;
  void defaultLayout();
  NavigatorWindow& navigator();
  TimelineWindow& timeline();
  ComposerWindow& composer();

  void showSource(Source source);
  void refresh();
  void loadOlder();
  void interact(void (Session::*toggle)(const std::string&), bool mastodon::Status::*flag,
                std::string_view done, std::string_view undone);
  void reply();
  void post();
  void newToot();
  void insertEmoji();
  void search();
  void preferences();
  void keyboardHelp();

  // Calls `work(Connector&)` on a worker thread and `done` with its result,
  // one at a time.
  template <typename Work, typename Done>
  void withConnector(std::string progress, Work work, Done done);
  // Runs `action` from the event loop, where it can open dialogs, unlike
  // completions, which run while the event loop waits.
  void later(std::function<void()> action);
  void connect();
  void signIn();
  void authorize(const std::string& instance, const std::string& url);
  void signOut();
  // Replaces the session's backend with one for `instance`.
  void switchTo(const std::string& instance, std::shared_ptr<Backend> backend);

  Options options_;
  AsyncRunner runner_;
  Session session_;
  ArtCache art_;
  std::string instance_;
  // Whether a Connector call is in progress.
  bool busy_ = false;
  std::deque<std::function<void()>> later_;
  Source source_ = Source::Home;
  NavigatorWindow* navigator_ = nullptr;
  TimelineWindow* timeline_ = nullptr;
  ComposerWindow* composer_ = nullptr;
  TTimerId messageTimer_ = nullptr;
  std::string lastSearch_;
};

}  // namespace turbotoot::ui
