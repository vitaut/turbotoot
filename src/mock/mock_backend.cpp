#include "mock/mock_backend.hpp"

#include <fmt/format.h>

#include <algorithm>
#include <thread>
#include <unordered_set>

#include "core/compose.hpp"
#include "core/error.hpp"
#include "core/html.hpp"
#include "core/mastodon_json.hpp"
#include "core/strings.hpp"
#include "core/time_format.hpp"
#include "mock/resources.hpp"

namespace turbotoot {
namespace {

using mastodon::Status;

void simulate(std::chrono::milliseconds latency) {
  if (latency.count() > 0) std::this_thread::sleep_for(latency);
}

std::string_view sampleData(std::string_view file) {
  return resources::text(std::string("data/mock/") + std::string(file));
}

Error validationError(std::string message) {
  return Error{ErrorKind::Http, std::move(message), 422, std::nullopt};
}

// Returns the items older than request.maxId, newest first and at most
// request.limit of them. `items` must be sorted newest first. Like Mastodon,
// it only says there is nothing older when the page comes back empty.
template <typename T>
Page<T> page(const std::vector<T>& items, const PageRequest& request) {
  Page<T> result;
  for (const T& item : items) {
    if (int(result.items.size()) >= request.limit) break;
    if (request.maxId.empty() || mastodon::olderId(item.id, request.maxId))
      result.items.push_back(item);
  }
  if (!result.items.empty()) result.next = result.items.back().id;
  return result;
}

bool isWordChar(char c) { return strings::isAsciiAlnum(c) || c == '_'; }

std::size_t scanWord(std::string_view text, std::size_t pos) {
  while (pos < text.size() && isWordChar(text[pos])) ++pos;
  return pos;
}

// Formats a plain text post the way Mastodon does: paragraphs, line breaks
// and links for URLs, hashtags and mentions.
std::string formatContent(std::string_view text, const std::string& domain, Status& status) {
  std::string out = "<p>";
  std::size_t pos = 0;
  while (pos < text.size()) {
    const char c = text[pos];
    const bool boundary = pos == 0 || !isWordChar(text[pos - 1]);
    if (c == '\n') {
      const std::size_t end = text.find_first_not_of('\n', pos);
      out += (end == std::string_view::npos ? text.size() : end) - pos > 1 ? "</p><p>" : "<br />";
      pos = std::min(end, text.size());
      continue;
    }
    const std::string_view rest = text.substr(pos);
    if (boundary && (rest.starts_with("https://") || rest.starts_with("http://"))) {
      std::size_t end = pos;
      while (end < text.size() && !strings::isAsciiSpace(text[end])) ++end;
      while (end > pos && std::string_view(".,:;!?)").find(text[end - 1]) != std::string_view::npos)
        --end;
      const std::string url = html::escape(text.substr(pos, end - pos));
      out += fmt::format(R"(<a href="{0}" target="_blank" rel="nofollow noopener">{0}</a>)", url);
      pos = end;
      continue;
    }
    if (boundary && c == '#' && scanWord(text, pos + 1) > pos + 1) {
      const std::size_t end = scanWord(text, pos + 1);
      const std::string name(text.substr(pos + 1, end - pos - 1));
      const std::string url = fmt::format("https://{}/tags/{}", domain, strings::toLower(name));
      out += fmt::format(R"(<a href="{}" class="mention hashtag" rel="tag">#<span>{}</span></a>)",
                         url, name);
      status.tags.push_back({strings::toLower(name), url});
      pos = end;
      continue;
    }
    if (boundary && c == '@' && scanWord(text, pos + 1) > pos + 1) {
      std::size_t end = scanWord(text, pos + 1);
      const std::string username(text.substr(pos + 1, end - pos - 1));
      std::string host = domain;
      if (end < text.size() && text[end] == '@') {
        std::size_t hostEnd = end + 1;
        while (hostEnd < text.size() && (strings::isAsciiAlnum(text[hostEnd]) ||
                                         text[hostEnd] == '.' || text[hostEnd] == '-'))
          ++hostEnd;
        while (hostEnd > end + 1 && !strings::isAsciiAlnum(text[hostEnd - 1])) --hostEnd;
        if (hostEnd > end + 1) {
          host = text.substr(end + 1, hostEnd - end - 1);
          end = hostEnd;
        }
      }
      const std::string url = fmt::format("https://{}/@{}", host, username);
      out += fmt::format(
          R"(<span class="h-card" translate="no"><a href="{}" class="u-url mention">@<span>{}</span></a></span>)",
          url, username);
      status.mentions.push_back(
          {"", username, host == domain ? username : username + "@" + host, url});
      pos = end;
      continue;
    }
    out += html::escape(text.substr(pos, 1));
    ++pos;
  }
  out += "</p>";
  return out;
}

}  // namespace

MockBackend::MockBackend(MockOptions options) : options_(options) {
  instance_ = mastodon::parseInstance(sampleData("instance.json"));
  account_ = mastodon::parseAccount(sampleData("account.json"));
  timelines_[TimelineKind::Home] = mastodon::parseStatuses(sampleData("home.json"));
  timelines_[TimelineKind::Local] = mastodon::parseStatuses(sampleData("local.json"));
  timelines_[TimelineKind::Federated] = mastodon::parseStatuses(sampleData("federated.json"));
  notifications_ = mastodon::parseNotifications(sampleData("notifications.json"));
  emojis_ = mastodon::parseCustomEmojis(sampleData("custom_emojis.json"));

  auto track = [this](const std::string& id) {
    if (!id.empty() && std::all_of(id.begin(), id.end(), strings::isAsciiDigit))
      lastId_ = std::max(lastId_, std::stoull(id));
  };
  for (const auto& [kind, statuses] : timelines_) {
    for (const Status& s : statuses) {
      track(s.id);
      if (s.reblog) track(s.reblog->id);
    }
  }
  for (const mastodon::Notification& n : notifications_) track(n.id);
}

mastodon::Instance MockBackend::instance() {
  simulate(options_.apiLatency);
  std::lock_guard lock(mutex_);
  return instance_;
}

mastodon::Account MockBackend::verifyCredentials() {
  simulate(options_.apiLatency);
  std::lock_guard lock(mutex_);
  return account_;
}

std::vector<Status> MockBackend::statuses(TimelineKind kind) const {
  if (const auto it = timelines_.find(kind); it != timelines_.end()) return it->second;
  std::vector<Status> result;
  std::unordered_set<std::string> seen;
  for (const auto& [timelineKind, statuses] : timelines_) {
    for (const Status& s : statuses) {
      const Status& shown = s.shown();
      const bool wanted = kind == TimelineKind::Bookmarks ? shown.bookmarked : shown.favourited;
      if (wanted && seen.insert(shown.id).second) result.push_back(shown);
    }
  }
  std::sort(result.begin(), result.end(),
            [](const Status& a, const Status& b) { return mastodon::olderId(b.id, a.id); });
  return result;
}

Page<Status> MockBackend::timeline(TimelineKind kind, const PageRequest& request) {
  simulate(options_.apiLatency);
  std::lock_guard lock(mutex_);
  return page(statuses(kind), request);
}

Page<mastodon::Notification> MockBackend::notifications(const PageRequest& request) {
  simulate(options_.apiLatency);
  std::lock_guard lock(mutex_);
  return page(notifications_, request);
}

std::vector<mastodon::CustomEmoji> MockBackend::customEmojis() {
  simulate(options_.apiLatency);
  std::lock_guard lock(mutex_);
  return emojis_;
}

SearchResults MockBackend::search(const std::string& query) {
  simulate(options_.apiLatency);
  std::lock_guard lock(mutex_);
  SearchResults results;
  std::string_view needle = strings::trim(query);
  const bool hashtags = needle.starts_with('#'), accounts = needle.starts_with('@');
  if (hashtags || accounts) needle.remove_prefix(1);
  if (needle.empty()) return results;

  std::unordered_set<std::string> seenStatuses, seenAccounts, seenTags;
  for (const auto& [kind, statuses] : timelines_) {
    for (const Status& s : statuses) {
      const Status& shown = s.shown();
      bool matches = false;
      for (const mastodon::Tag& tag : shown.tags) {
        if (accounts || !strings::containsIgnoreCase(tag.name, needle)) continue;
        if (seenTags.insert(tag.name).second) results.hashtags.push_back(tag);
        matches = matches || strings::equalsIgnoreCase(tag.name, needle);
      }
      if (!hashtags && !accounts)
        matches = matches || strings::containsIgnoreCase(html::toPlainText(shown.content), needle);
      if (matches && seenStatuses.insert(shown.id).second) results.statuses.push_back(shown);
      for (const mastodon::Account* account : {&s.account, &shown.account}) {
        if (hashtags) continue;
        if ((strings::containsIgnoreCase(account->acct, needle) ||
             strings::containsIgnoreCase(account->displayName, needle)) &&
            seenAccounts.insert(account->id).second)
          results.accounts.push_back(*account);
      }
    }
  }
  std::sort(results.statuses.begin(), results.statuses.end(),
            [](const Status& a, const Status& b) { return mastodon::olderId(b.id, a.id); });
  return results;
}

Status MockBackend::post(const NewStatus& draft) {
  simulate(options_.apiLatency);
  std::lock_guard lock(mutex_);
  if (strings::trim(draft.text).empty()) throw ApiError(validationError("Text can't be blank"));
  if (compose::countableLength(draft.text, instance_.charactersReservedPerUrl) >
      instance_.maxCharacters)
    throw ApiError(validationError(
        fmt::format("Text character limit of {} exceeded", instance_.maxCharacters)));

  Status status;
  status.id = std::to_string(++lastId_);
  status.createdAt = timefmt::formatRfc3339(
      std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now()));
  status.account = account_;
  status.uri = fmt::format("https://{}/users/{}/statuses/{}", instance_.domain,
                           account_.username, status.id);
  status.url = fmt::format("https://{}/@{}/{}", instance_.domain, account_.username, status.id);
  status.content = formatContent(draft.text, instance_.domain, status);
  status.spoilerText = draft.spoilerText;
  status.sensitive = draft.sensitive || !draft.spoilerText.empty();
  status.visibility = draft.visibility;
  status.inReplyToId = draft.inReplyToId;
  status.language = "en";
  for (const mastodon::CustomEmoji& emoji : emojis_)
    if (draft.text.find(":" + emoji.shortcode + ":") != std::string::npos)
      status.emojis.push_back(emoji);

  auto& home = timelines_[TimelineKind::Home];
  home.insert(home.begin(), status);
  if (status.visibility == mastodon::Visibility::Public) {
    for (TimelineKind kind : {TimelineKind::Local, TimelineKind::Federated}) {
      auto& timeline = timelines_[kind];
      timeline.insert(timeline.begin(), status);
    }
  }
  if (!draft.inReplyToId.empty()) {
    try {
      update(draft.inReplyToId, [](Status& s) { ++s.repliesCount; });
    } catch (const ApiError&) {
      // Replying to a status that is not in the sample data is fine.
    }
  }
  return status;
}

Status MockBackend::update(const std::string& id, const std::function<void(Status&)>& change) {
  std::optional<Status> updated;
  auto apply = [&](Status& s) {
    if (s.id == id) {
      change(s);
      updated = s;
    }
    if (s.reblog && s.reblog->id == id) {
      auto boosted = std::make_shared<Status>(*s.reblog);
      change(*boosted);
      updated = *boosted;
      s.reblog = std::move(boosted);
    }
  };
  for (auto& [kind, statuses] : timelines_)
    for (Status& s : statuses) apply(s);
  for (mastodon::Notification& n : notifications_)
    if (n.status) apply(*n.status);
  if (!updated) throw ApiError(Error{ErrorKind::NotFound, "Record not found", 404, std::nullopt});
  return *updated;
}

Status MockBackend::setReblogged(const std::string& id, bool reblogged) {
  simulate(options_.apiLatency);
  std::lock_guard lock(mutex_);
  return update(id, [reblogged](Status& s) {
    if (s.reblogged == reblogged) return;
    s.reblogged = reblogged;
    s.reblogsCount = std::max(0, s.reblogsCount + (reblogged ? 1 : -1));
  });
}

Status MockBackend::setFavourited(const std::string& id, bool favourited) {
  simulate(options_.apiLatency);
  std::lock_guard lock(mutex_);
  return update(id, [favourited](Status& s) {
    if (s.favourited == favourited) return;
    s.favourited = favourited;
    s.favouritesCount = std::max(0, s.favouritesCount + (favourited ? 1 : -1));
  });
}

Status MockBackend::setBookmarked(const std::string& id, bool bookmarked) {
  simulate(options_.apiLatency);
  std::lock_guard lock(mutex_);
  return update(id, [bookmarked](Status& s) { s.bookmarked = bookmarked; });
}

std::vector<std::uint8_t> MockBackend::fetchMedia(const std::string& url) {
  simulate(options_.mediaLatency);
  if (url.starts_with(mediaBaseUrl)) {
    const std::string name = "assets/" + url.substr(mediaBaseUrl.size());
    if (const auto data = resources::find(name)) return {data->begin(), data->end()};
  }
  throw ApiError(Error{ErrorKind::NotFound, url, 404, std::nullopt});
}

}  // namespace turbotoot
