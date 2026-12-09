#pragma once

#include <functional>
#include <memory>
#include <string>
#include <string_view>

#include "core/async_runner.hpp"
#include "core/backend.hpp"
#include "core/session.hpp"
#include "ui/art.hpp"
#include "ui/source.hpp"
#include "ui/tv.hpp"

namespace turbotoot::ui {

class ComposerWindow;
class Desktop;
class NavigatorWindow;
class TimelineWindow;

struct Options {
  Source startSource = Source::Home;
  bool mouse = true;
  // Creates the backend for the instance at an address picked with
  // File > Connect, or throws ApiError. Without it the menu item is disabled.
  std::function<std::shared_ptr<Backend>(const std::string& address)> connect;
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
  void connect();
  void preferences();
  void keyboardHelp();

  Options options_;
  AsyncRunner runner_;
  Session session_;
  ArtCache art_;
  Source source_ = Source::Home;
  NavigatorWindow* navigator_ = nullptr;
  TimelineWindow* timeline_ = nullptr;
  ComposerWindow* composer_ = nullptr;
  TTimerId messageTimer_ = nullptr;
  std::string lastSearch_;
};

}  // namespace turbotoot::ui
