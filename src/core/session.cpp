#include "core/session.hpp"

#include <algorithm>
#include <unordered_set>

namespace turbotoot {

using mastodon::Status;

namespace {

std::size_t indexOf(TimelineKind kind) { return static_cast<std::size_t>(kind); }

// Appends the statuses of `page` that are not already in `items`.
template <typename T>
void appendNew(std::vector<T>& items, std::vector<T>&& page) {
  std::unordered_set<std::string> known;
  for (const T& item : items) known.insert(item.id);
  for (T& item : page)
    if (known.insert(item.id).second) items.push_back(std::move(item));
}

}  // namespace

Session::Session(std::shared_ptr<Backend> backend, AsyncRunner& runner)
    : backend_(std::move(backend)), runner_(runner) {}

void Session::start() {
  runner_.submit([backend = backend_] { return backend->instance(); },
                 [this](Result<mastodon::Instance> result) {
                   if (!result) return report(result.error(), "Connecting to the instance");
                   instance_ = std::move(result).value();
                   if (listener_) listener_->accountChanged();
                 });
  runner_.submit([backend = backend_] { return backend->verifyCredentials(); },
                 [this](Result<mastodon::Account> result) {
                   if (!result) return report(result.error(), "Logging in");
                   account_ = std::move(result).value();
                   if (listener_) listener_->accountChanged();
                 });
  runner_.submit([backend = backend_] { return backend->customEmojis(); },
                 [this](Result<std::vector<mastodon::CustomEmoji>> result) {
                   if (!result) return report(result.error(), "Loading custom emojis");
                   emojis_ = EmojiCatalog(std::move(result).value());
                   if (listener_) listener_->emojisChanged();
                 });
}

std::string Session::handle(const mastodon::Account& account) const {
  if (account.acct.find('@') != std::string::npos || instance_.domain.empty()) return account.acct;
  return account.acct + "@" + instance_.domain;
}

Feed<Status>& Session::feed(TimelineKind kind) { return timelines_[indexOf(kind)]; }

const Feed<Status>& Session::timeline(TimelineKind kind) const {
  return timelines_[indexOf(kind)];
}

void Session::refresh(TimelineKind kind) {
  Feed<Status>& requested = feed(kind);
  requested.loading = true;
  requested.error.reset();
  const unsigned generation = ++timelineGenerations_[indexOf(kind)];
  if (listener_) listener_->timelineChanged(kind);
  runner_.submit(
      [backend = backend_, kind] { return backend->timeline(kind, PageRequest{{}, pageSize}); },
      [this, kind, generation](Result<std::vector<Status>> result) {
        if (timelineGenerations_[indexOf(kind)] != generation) return;
        Feed<Status>& timeline = feed(kind);
        timeline.loading = false;
        if (result) {
          timeline.items = std::move(result).value();
          timeline.loaded = true;
          timeline.exhausted = timeline.items.empty();
        } else {
          timeline.error = result.error();
          report(result.error(), "Loading the timeline");
        }
        if (listener_) listener_->timelineChanged(kind);
      });
}

void Session::loadOlder(TimelineKind kind) {
  Feed<Status>& requested = feed(kind);
  if (requested.loading || requested.exhausted || requested.items.empty()) return;
  requested.loading = true;
  requested.error.reset();
  const unsigned generation = timelineGenerations_[indexOf(kind)];
  if (listener_) listener_->timelineChanged(kind);
  runner_.submit(
      [backend = backend_, kind, page = PageRequest{requested.items.back().id, pageSize}] {
        return backend->timeline(kind, page);
      },
      [this, kind, generation](Result<std::vector<Status>> result) {
        if (timelineGenerations_[indexOf(kind)] != generation) return;
        Feed<Status>& timeline = feed(kind);
        timeline.loading = false;
        if (result) {
          timeline.exhausted = result.value().empty();
          appendNew(timeline.items, std::move(result).value());
        } else {
          timeline.error = result.error();
          report(result.error(), "Loading older posts");
        }
        if (listener_) listener_->timelineChanged(kind);
      });
}

void Session::refreshNotifications() {
  notifications_.loading = true;
  notifications_.error.reset();
  const unsigned generation = ++notificationGeneration_;
  if (listener_) listener_->notificationsChanged();
  runner_.submit([backend = backend_] { return backend->notifications(PageRequest{{}, pageSize}); },
                 [this, generation](Result<std::vector<mastodon::Notification>> result) {
                   if (notificationGeneration_ != generation) return;
                   notifications_.loading = false;
                   if (result) {
                     notifications_.items = std::move(result).value();
                     notifications_.loaded = true;
                     notifications_.exhausted = notifications_.items.empty();
                   } else {
                     notifications_.error = result.error();
                     report(result.error(), "Loading notifications");
                   }
                   if (listener_) listener_->notificationsChanged();
                 });
}

void Session::loadOlderNotifications() {
  if (notifications_.loading || notifications_.exhausted || notifications_.items.empty()) return;
  notifications_.loading = true;
  const unsigned generation = notificationGeneration_;
  if (listener_) listener_->notificationsChanged();
  runner_.submit(
      [backend = backend_, page = PageRequest{notifications_.items.back().id, pageSize}] {
        return backend->notifications(page);
      },
      [this, generation](Result<std::vector<mastodon::Notification>> result) {
        if (notificationGeneration_ != generation) return;
        notifications_.loading = false;
        if (result) {
          notifications_.exhausted = result.value().empty();
          appendNew(notifications_.items, std::move(result).value());
        } else {
          notifications_.error = result.error();
          report(result.error(), "Loading older notifications");
        }
        if (listener_) listener_->notificationsChanged();
      });
}

std::size_t Session::unreadNotifications() const {
  return static_cast<std::size_t>(std::count_if(
      notifications_.items.begin(), notifications_.items.end(), [this](const auto& n) {
        return lastReadNotification_.empty() || mastodon::olderId(lastReadNotification_, n.id);
      }));
}

void Session::markNotificationsRead() {
  if (notifications_.items.empty() || lastReadNotification_ == notifications_.items.front().id)
    return;
  lastReadNotification_ = notifications_.items.front().id;
  if (listener_) listener_->notificationsChanged();
}

void Session::search(std::string query) {
  search_.query = query;
  search_.results = {};
  search_.loading = true;
  search_.error.reset();
  const unsigned generation = ++searchGeneration_;
  if (listener_) listener_->searchChanged();
  runner_.submit([backend = backend_, query = std::move(query)] { return backend->search(query); },
                 [this, generation](Result<SearchResults> result) {
                   if (searchGeneration_ != generation) return;
                   search_.loading = false;
                   if (result) {
                     search_.results = std::move(result).value();
                   } else {
                     search_.error = result.error();
                     report(result.error(), "Searching");
                   }
                   if (listener_) listener_->searchChanged();
                 });
}

void Session::toggleReblog(const std::string& statusId) {
  toggle(statusId, &Status::reblogged, &Status::reblogsCount, &Backend::setReblogged, "Boosting");
}

void Session::toggleFavourite(const std::string& statusId) {
  toggle(statusId, &Status::favourited, &Status::favouritesCount, &Backend::setFavourited,
         "Favouriting");
}

void Session::toggleBookmark(const std::string& statusId) {
  toggle(statusId, &Status::bookmarked, nullptr, &Backend::setBookmarked, "Bookmarking");
}

void Session::toggle(const std::string& id, bool Status::*flag, int Status::*count, Toggle request,
                     std::string_view action) {
  const Status* status = findStatus(id);
  if (!status) return;
  const bool enable = !(status->*flag);
  auto set = [flag, count](bool on) {
    return [flag, count, on](Status& s) {
      if (s.*flag == on) return;
      s.*flag = on;
      if (count) s.*count = std::max(0, s.*count + (on ? 1 : -1));
    };
  };
  update(id, set(enable));
  runner_.submit(
      [backend = backend_, request, id, enable] { return ((*backend).*request)(id, enable); },
      [this, id, enable, set, action = std::string(action)](Result<Status> result) {
        if (result) {
          update(id, [&](Status& s) { s = result.value(); });
        } else {
          update(id, set(!enable));
          report(result.error(), action);
        }
      });
}

void Session::post(NewStatus status, PostCallback done) {
  runner_.submit(
      [backend = backend_, status = std::move(status)] { return backend->post(status); },
      [this, done = std::move(done)](Result<Status> result) {
        if (result) {
          const Status& posted = result.value();
          const bool isPublic = posted.visibility == mastodon::Visibility::Public;
          for (TimelineKind kind : {TimelineKind::Home, TimelineKind::Local, TimelineKind::Federated}) {
            Feed<Status>& timeline = feed(kind);
            if (!timeline.loaded || (kind != TimelineKind::Home && !isPublic)) continue;
            timeline.items.insert(timeline.items.begin(), posted);
            if (listener_) listener_->timelineChanged(kind);
          }
          if (!posted.inReplyToId.empty())
            update(posted.inReplyToId, [](Status& s) { ++s.repliesCount; });
          if (listener_) listener_->statusPosted(posted);
        } else {
          report(result.error(), "Posting");
        }
        if (done) done(result);
      });
}

const image::Image* Session::image(const std::string& url) {
  if (url.empty()) return nullptr;
  auto [it, inserted] = images_.try_emplace(url);
  if (inserted) {
    runner_.submit(
        [backend = backend_, url] {
          const std::vector<std::uint8_t> bytes = backend->fetchMedia(url);
          std::string error;
          auto decoded = image::decode(bytes, &error);
          if (!decoded) throw ApiError(ErrorKind::Parse, "cannot decode " + url + ": " + error);
          return image::fit(*decoded, maxImageSize, maxImageSize);
        },
        [this, url](Result<image::Image> result) {
          CachedImage& cached = images_[url];
          cached.state = result ? ImageState::Ready : ImageState::Failed;
          if (result) cached.image = std::move(result).value();
          if (listener_) listener_->imageLoaded(url);
        },
        Priority::Background);
  }
  return it->second.state == ImageState::Ready ? &it->second.image : nullptr;
}

bool Session::imageFailed(const std::string& url) const {
  const auto it = images_.find(url);
  return it != images_.end() && it->second.state == ImageState::Failed;
}

const Status* Session::findStatus(const std::string& id) const {
  auto match = [&](const Status& s) -> const Status* {
    if (s.id == id) return &s;
    if (s.reblog && s.reblog->id == id) return s.reblog.get();
    return nullptr;
  };
  for (const Feed<Status>& timeline : timelines_)
    for (const Status& s : timeline.items)
      if (const Status* found = match(s)) return found;
  for (const mastodon::Notification& n : notifications_.items)
    if (n.status)
      if (const Status* found = match(*n.status)) return found;
  for (const Status& s : search_.results.statuses)
    if (const Status* found = match(s)) return found;
  return nullptr;
}

void Session::update(const std::string& id, const std::function<void(Status&)>& change) {
  auto apply = [&](Status& s) {
    if (s.id == id) change(s);
    if (s.reblog && s.reblog->id == id) {
      auto boosted = std::make_shared<Status>(*s.reblog);
      change(*boosted);
      s.reblog = std::move(boosted);
    }
  };
  for (Feed<Status>& timeline : timelines_)
    for (Status& s : timeline.items) apply(s);
  for (mastodon::Notification& n : notifications_.items)
    if (n.status) apply(*n.status);
  for (Status& s : search_.results.statuses) apply(s);
  if (listener_) listener_->statusChanged(id);
}

void Session::report(const Error& error, std::string_view action) {
  if (listener_) listener_->errorOccurred(error, action);
}

}  // namespace turbotoot
