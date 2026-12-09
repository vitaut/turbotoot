#pragma once

#include <array>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/async_runner.h"
#include "core/backend.h"
#include "core/emoji_catalog.h"
#include "core/image.h"

namespace turbotoot {

// A paginated list of timeline entries or notifications.
template <typename T>
struct Feed {
  std::vector<T> items;
  std::string next;  // Page::next of the last page loaded.
  bool loading = false;
  bool loaded = false;     // The first page has arrived.
  bool exhausted = false;  // There is nothing older left to load.
  std::optional<Error> error;
};

struct SearchState {
  std::string query;
  SearchResults results;
  bool loading = false;
  std::optional<Error> error;
};

// Notified on the UI thread whenever session state changes.
class SessionListener {
 public:
  virtual ~SessionListener() = default;

  virtual void accountChanged() {}
  virtual void timelineChanged(TimelineKind) {}
  virtual void notificationsChanged() {}
  virtual void searchChanged() {}
  virtual void statusChanged(const std::string& /*id*/) {}
  virtual void statusPosted(const mastodon::Status&) {}
  virtual void emojisChanged() {}
  virtual void imageLoaded(const std::string& /*url*/) {}
  virtual void errorOccurred(const Error&, std::string_view /*action*/) {}
};

// Client-side state of a Mastodon session, independent of any UI toolkit.
// All methods must be called on the thread that drains `runner`; requests run
// in the background and their results are applied when drained.
class Session {
 public:
  static constexpr int pageSize = 20;
  // Downloaded images are scaled down to this many pixels per side unless
  // setImageSize() says otherwise.
  static constexpr int defaultImageSize = 32;

  Session(std::shared_ptr<Backend> backend, AsyncRunner& runner);

  void setListener(SessionListener* listener) { listener_ = listener; }

  // Sets the size of the images that downloads still to start keep.
  void setImageSize(int size) { imageSize_ = size; }

  // Loads the instance description, the user's account and the custom emojis.
  void start();

  // Switches to another server: forgets everything loaded from the current
  // one, ignores its answers still to come and calls start().
  void connect(std::shared_ptr<Backend> backend);

  // Cuts requests in progress short; call before stopping the runner.
  void shutDown() { backend_->shutDown(); }

  // Whether there is an account; see Backend::signedIn().
  bool signedIn() const { return backend_->signedIn(); }

  const mastodon::Instance& instance() const { return instance_; }
  const mastodon::Account& account() const { return account_; }
  const EmojiCatalog& emojis() const { return emojis_; }

  // Returns the user-facing handle "user@domain", adding this instance's
  // domain for local accounts.
  std::string handle(const mastodon::Account& account) const;

  const Feed<mastodon::Status>& timeline(TimelineKind kind) const;
  // Replaces the timeline with its newest page.
  void refresh(TimelineKind kind);
  // Appends the next older page unless one is loading or none is left.
  void loadOlder(TimelineKind kind);

  const Feed<mastodon::Notification>& notifications() const { return notifications_; }
  void refreshNotifications();
  void loadOlderNotifications();
  // Counts the loaded notifications newer than when they were last marked read.
  std::size_t unreadNotifications() const;
  void markNotificationsRead();

  const SearchState& searchState() const { return search_; }
  void search(std::string query);

  // Flip the user's boost, favourite or bookmark of a status at once and send
  // the change, undoing it if the server refuses. `statusId` must be the id
  // of the boosted status, not of a boost.
  void toggleReblog(const std::string& statusId);
  void toggleFavourite(const std::string& statusId);
  void toggleBookmark(const std::string& statusId);

  using PostCallback = std::function<void(const Result<mastodon::Status>&)>;
  void post(NewStatus status, PostCallback done = {});

  // Returns the image at `url` once downloaded. The first call starts the
  // download and returns null, as do calls while it is in progress or after it
  // failed; imageLoaded() fires when it finishes.
  const image::Image* image(const std::string& url);
  bool imageFailed(const std::string& url) const;

  // Finds the current version of the status (not boost) with this id.
  const mastodon::Status* findStatus(const std::string& id) const;

  // Returns the number of requests in flight.
  std::size_t pendingRequests() const { return runner_.pending(); }

 private:
  enum class ImageState { Loading, Ready, Failed };

  struct CachedImage {
    ImageState state = ImageState::Loading;
    image::Image image;
  };

  using Toggle = mastodon::Status (Backend::*)(const std::string&, bool);

  // Runs `work(Backend&)` in the background and `done(Result)` afterwards,
  // unless connect() has switched servers in the meantime.
  template <typename Work, typename Done>
  void submit(Work work, Done done, Priority priority = Priority::Normal) {
    runner_.submit([backend = backend_, work = std::move(work)] { return work(*backend); },
                   [this, epoch = epoch_, done = std::move(done)](auto result) mutable {
                     if (epoch == epoch_) done(std::move(result));
                   },
                   priority);
  }

  Feed<mastodon::Status>& feed(TimelineKind kind);
  void toggle(const std::string& id, bool mastodon::Status::*flag, int mastodon::Status::*count,
              Toggle request, std::string_view action);
  // Calls `change` on every copy of the status with this id.
  void update(const std::string& id, const std::function<void(mastodon::Status&)>& change);
  void report(const Error& error, std::string_view action);

  std::shared_ptr<Backend> backend_;
  AsyncRunner& runner_;
  unsigned epoch_ = 0;  // Incremented by connect().
  int imageSize_ = defaultImageSize;
  SessionListener* listener_ = nullptr;
  mastodon::Instance instance_;
  mastodon::Account account_;
  EmojiCatalog emojis_;
  std::array<Feed<mastodon::Status>, 5> timelines_;
  std::array<unsigned, 5> timelineGenerations_{};
  Feed<mastodon::Notification> notifications_;
  unsigned notificationGeneration_ = 0;
  std::string lastReadNotification_;
  SearchState search_;
  unsigned searchGeneration_ = 0;
  std::map<std::string, CachedImage, std::less<>> images_;
};

}  // namespace turbotoot
