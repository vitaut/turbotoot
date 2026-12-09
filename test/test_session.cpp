#include "core/session.h"

#include <doctest.h>

#include <atomic>
#include <chrono>
#include <thread>

#include "mock/mock_backend.h"

using namespace turbotoot;
using namespace std::chrono_literals;
using mastodon::Status;

namespace {

class RecordingListener : public SessionListener {
 public:
  void accountChanged() override { ++accountChanges; }
  void timelineChanged(TimelineKind) override { ++timelineChanges; }
  void notificationsChanged() override { ++notificationChanges; }
  void statusChanged(const std::string&) override { ++statusChanges; }
  void statusPosted(const Status& status) override { posted.push_back(status.id); }
  void emojisChanged() override { ++emojiChanges; }
  void imageLoaded(const std::string& url) override { images.push_back(url); }
  void errorOccurred(const Error& error, std::string_view action) override {
    errors.push_back(std::string(action) + ": " + error.message);
  }

  int accountChanges = 0, timelineChanges = 0, notificationChanges = 0, statusChanges = 0,
      emojiChanges = 0;
  std::vector<std::string> posted, images, errors;
};

NewStatus draft(std::string text) {
  NewStatus status;
  status.text = std::move(text);
  return status;
}

// Serves the sample data; subclasses change parts of it.
class ForwardingBackend : public Backend {
 public:
  bool signedIn() const override { return mock.signedIn(); }
  void shutDown() override { shutDowns++; }
  mastodon::Instance instance() override { return mock.instance(); }
  mastodon::Account verifyCredentials() override { return mock.verifyCredentials(); }
  Page<Status> timeline(TimelineKind kind, const PageRequest& page) override {
    return mock.timeline(kind, page);
  }
  Page<mastodon::Notification> notifications(const PageRequest& page) override {
    return mock.notifications(page);
  }
  std::vector<mastodon::CustomEmoji> customEmojis() override { return mock.customEmojis(); }
  SearchResults search(const std::string& query) override { return mock.search(query); }
  Status post(const NewStatus& status) override { return mock.post(status); }
  Status setReblogged(const std::string& id, bool on) override { return mock.setReblogged(id, on); }
  Status setFavourited(const std::string& id, bool on) override { return mock.setFavourited(id, on); }
  Status setBookmarked(const std::string& id, bool on) override { return mock.setBookmarked(id, on); }
  std::vector<std::uint8_t> fetchMedia(const std::string& url) override {
    return mock.fetchMedia(url);
  }

  MockBackend mock;
  std::atomic<int> shutDowns = 0;
};

// Rejects every favourite.
class GrumpyBackend : public ForwardingBackend {
 public:
  Status setFavourited(const std::string&, bool) override {
    throw ApiError(Error{ErrorKind::RateLimited, "slow down", 429, 30s});
  }
};

// Has no account.
class SignedOutBackend : public ForwardingBackend {
 public:
  bool signedIn() const override { return false; }
  mastodon::Account verifyCredentials() override {
    throw ApiError(ErrorKind::Unauthorized, "signed out");
  }
};

// Takes a while to answer timeline requests.
class SlowBackend : public ForwardingBackend {
 public:
  Page<Status> timeline(TimelineKind kind, const PageRequest& page) override {
    std::this_thread::sleep_for(50ms);
    return mock.timeline(kind, page);
  }
};

struct Fixture {
  explicit Fixture(std::shared_ptr<Backend> backend = std::make_shared<MockBackend>())
      : session(std::move(backend), runner) {
    session.setListener(&listener);
  }

  // Delivers completions until nothing is pending.
  void settle() {
    const auto deadline = std::chrono::steady_clock::now() + 5s;
    while (runner.pending() > 0) {
      REQUIRE(std::chrono::steady_clock::now() < deadline);
      runner.drainCompletions();
      std::this_thread::sleep_for(1ms);
    }
  }

  AsyncRunner runner;
  RecordingListener listener;
  Session session;
};

}  // namespace

TEST_CASE("start loads the instance, the account and the custom emojis") {
  Fixture f;
  f.session.start();
  f.settle();
  CHECK(f.session.instance().domain == "turbotoot.example");
  CHECK(f.session.account().username == "sysop");
  CHECK(f.session.emojis().size() > 30);
  CHECK(f.listener.accountChanges == 2);
  CHECK(f.listener.emojiChanges == 1);
  CHECK(f.session.handle(f.session.account()) == "sysop@turbotoot.example");
}

TEST_CASE("refresh loads the newest page and loadOlder appends the rest") {
  Fixture f;
  const auto& timeline = f.session.timeline(TimelineKind::Federated);
  CHECK_FALSE(timeline.loaded);
  f.session.loadOlder(TimelineKind::Federated);  // Nothing to continue from yet.
  CHECK_FALSE(timeline.loading);

  f.session.refresh(TimelineKind::Federated);
  CHECK(timeline.loading);
  f.settle();
  CHECK(timeline.loaded);
  CHECK_FALSE(timeline.loading);
  CHECK(timeline.items.size() == Session::pageSize);

  f.session.loadOlder(TimelineKind::Federated);
  f.settle();
  const std::size_t all = timeline.items.size();
  CHECK(all > std::size_t(Session::pageSize));
  CHECK_FALSE(timeline.exhausted);

  f.session.loadOlder(TimelineKind::Federated);
  f.settle();
  CHECK(timeline.exhausted);
  CHECK(timeline.items.size() == all);
  CHECK(f.listener.timelineChanges >= 6);
}

TEST_CASE("a refresh supersedes an older page that is still loading") {
  Fixture f;
  f.session.refresh(TimelineKind::Local);
  f.settle();
  f.session.loadOlder(TimelineKind::Local);
  f.session.refresh(TimelineKind::Local);
  f.settle();
  CHECK(f.session.timeline(TimelineKind::Local).items.size() == 10);
}

TEST_CASE("toggles apply immediately and are confirmed by the server") {
  Fixture f;
  f.session.refresh(TimelineKind::Home);
  f.settle();
  const Status first = f.session.timeline(TimelineKind::Home).items.front();
  REQUIRE_FALSE(first.favourited);

  f.session.toggleFavourite(first.id);
  const Status* optimistic = f.session.findStatus(first.id);
  REQUIRE(optimistic);
  CHECK(optimistic->favourited);
  CHECK(optimistic->favouritesCount == first.favouritesCount + 1);
  f.settle();
  CHECK(f.session.findStatus(first.id)->favouritesCount == first.favouritesCount + 1);
  CHECK(f.listener.errors.empty());

  f.session.toggleFavourite(first.id);
  f.settle();
  CHECK_FALSE(f.session.findStatus(first.id)->favourited);
  CHECK(f.session.findStatus(first.id)->favouritesCount == first.favouritesCount);
}

TEST_CASE("toggles reach statuses inside boosts") {
  Fixture f;
  f.session.refresh(TimelineKind::Home);
  f.settle();
  const auto& items = f.session.timeline(TimelineKind::Home).items;
  const auto boost = std::find_if(items.begin(), items.end(), [](const Status& s) { return s.reblog; });
  REQUIRE(boost != items.end());
  const std::string boostedId = boost->reblog->id;
  const bool bookmarked = boost->reblog->bookmarked;
  f.session.toggleBookmark(boostedId);
  f.settle();
  CHECK(f.session.findStatus(boostedId)->bookmarked != bookmarked);
}

TEST_CASE("failed toggles are rolled back and reported") {
  Fixture f(std::make_shared<GrumpyBackend>());
  f.session.refresh(TimelineKind::Home);
  f.settle();
  const Status first = f.session.timeline(TimelineKind::Home).items.front();
  f.session.toggleFavourite(first.id);
  CHECK(f.session.findStatus(first.id)->favourited);
  f.settle();
  CHECK_FALSE(f.session.findStatus(first.id)->favourited);
  CHECK(f.session.findStatus(first.id)->favouritesCount == first.favouritesCount);
  REQUIRE(f.listener.errors.size() == 1);
  CHECK(f.listener.errors[0] == "Favouriting: slow down");
}

TEST_CASE("posted statuses appear in the loaded timelines") {
  Fixture f;
  f.session.refresh(TimelineKind::Home);
  f.session.refresh(TimelineKind::Local);
  f.settle();
  std::optional<Result<Status>> outcome;
  f.session.post(draft("Hello from the test suite!"), [&](const Result<Status>& r) { outcome = r; });
  f.settle();
  REQUIRE(outcome);
  REQUIRE(outcome->ok());
  const std::string id = outcome->value().id;
  CHECK(f.session.timeline(TimelineKind::Home).items.front().id == id);
  CHECK(f.session.timeline(TimelineKind::Local).items.front().id == id);
  CHECK(f.session.timeline(TimelineKind::Federated).items.empty());  // Never loaded.
  CHECK(f.listener.posted == std::vector<std::string>{id});

  f.session.post(draft(""), [&](const Result<Status>& r) { outcome = r; });
  f.settle();
  CHECK_FALSE(outcome->ok());
  CHECK(f.listener.errors.size() == 1);
}

TEST_CASE("notifications and search load in the background") {
  Fixture f;
  f.session.refreshNotifications();
  f.session.search("#vga");
  f.settle();
  CHECK(f.session.notifications().items.size() == 11);
  CHECK(f.session.notifications().items.front().type == mastodon::NotificationType::Status);
  CHECK(f.session.unreadNotifications() == 11);
  f.session.markNotificationsRead();
  CHECK(f.session.unreadNotifications() == 0);
  CHECK_FALSE(f.session.searchState().loading);
  CHECK(f.session.searchState().query == "#vga");
  CHECK_FALSE(f.session.searchState().results.statuses.empty());
}

TEST_CASE("images are downloaded once and cached") {
  Fixture f;
  const std::string url = std::string(MockBackend::mediaBaseUrl) + "emoji/blobcat.png";
  CHECK(f.session.image(url) == nullptr);
  CHECK(f.session.image(url) == nullptr);
  f.settle();
  const image::Image* cached = f.session.image(url);
  REQUIRE(cached);
  CHECK(cached->width == Session::defaultImageSize);
  CHECK(f.listener.images == std::vector<std::string>{url});

  f.session.setImageSize(16);
  const std::string other = std::string(MockBackend::mediaBaseUrl) + "emoji/blob_heart.png";
  f.session.image(other);
  f.settle();
  REQUIRE(f.session.image(other));
  CHECK(f.session.image(other)->width == 16);
  CHECK(f.session.image(url)->width == Session::defaultImageSize);

  const std::string missing = std::string(MockBackend::mediaBaseUrl) + "nope.png";
  f.session.image(missing);
  f.settle();
  CHECK(f.session.image(missing) == nullptr);
  CHECK(f.session.imageFailed(missing));
  CHECK(f.listener.errors.empty());
}

TEST_CASE("signed-out sessions do not ask for the account") {
  Fixture f(std::make_shared<SignedOutBackend>());
  CHECK_FALSE(f.session.signedIn());
  f.session.start();
  f.settle();
  CHECK(f.session.instance().domain == "turbotoot.example");
  CHECK(f.session.account().id.empty());
  CHECK(f.listener.accountChanges == 1);
  CHECK(f.listener.errors.empty());
}

TEST_CASE("connect forgets the old server and ignores its late answers") {
  auto old = std::make_shared<SlowBackend>();
  Fixture f(old);
  f.session.start();
  f.session.refresh(TimelineKind::Home);
  f.settle();
  f.session.refresh(TimelineKind::Local);
  std::optional<Result<Status>> outcome;
  f.session.post(draft("sent just before switching"), [&](const Result<Status>& r) { outcome = r; });

  auto replacement = std::make_shared<SignedOutBackend>();
  f.session.connect(replacement);
  CHECK(old->shutDowns == 1);
  CHECK_FALSE(f.session.signedIn());
  CHECK(f.session.account().id.empty());
  CHECK(f.session.instance().domain.empty());
  CHECK(f.session.timeline(TimelineKind::Home).items.empty());
  CHECK_FALSE(f.session.timeline(TimelineKind::Home).loaded);
  CHECK_FALSE(f.session.timeline(TimelineKind::Local).loading);

  f.settle();
  // The post still reports back, but neither it nor the old Local timeline
  // ends up in the new session.
  REQUIRE(outcome);
  CHECK(outcome->ok());
  CHECK(f.listener.posted.empty());
  CHECK_FALSE(f.session.timeline(TimelineKind::Local).loaded);
  CHECK(f.session.instance().domain == "turbotoot.example");
  CHECK(f.session.emojis().size() > 30);

  f.session.shutDown();
  CHECK(replacement->shutDowns == 1);
}
