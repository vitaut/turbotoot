#include "core/api_backend.hpp"

#include <fmt/format.h>
#include <nlohmann/json.hpp>

#include <chrono>
#include <random>

#include "core/error.hpp"
#include "core/mastodon_json.hpp"
#include "core/strings.hpp"
#include "core/text_layout.hpp"
#include "core/unicode.hpp"

namespace turbotoot {
namespace {

using mastodon::Status;

// The longest server error message shown, in columns.
constexpr int maxMessageWidth = 120;

std::string_view reasonPhrase(int status) {
  switch (status) {
    case 400: return "Bad Request";
    case 408: return "Request Timeout";
    case 413: return "Payload Too Large";
    case 500: return "Internal Server Error";
    case 502: return "Bad Gateway";
    case 503: return "Service Unavailable";
    case 504: return "Gateway Timeout";
    default: return "unexpected response";
  }
}

// Mastodon explains errors as {"error": "...", "error_description": "..."};
// anything else, like a proxy's HTML error page, is not worth showing.
std::string errorMessage(const http::Response& response) {
  std::string message;
  try {
    const auto body = nlohmann::json::parse(response.body);
    if (const auto error = body.find("error"); body.is_object() && error != body.end() &&
                                               error->is_string())
      message = error->get<std::string>();
    if (const auto details = body.find("error_description");
        !message.empty() && details != body.end() && details->is_string())
      message += ": " + details->get<std::string>();
  } catch (const nlohmann::json::exception&) {
  }
  message = std::string(strings::trim(unicode::sanitize(message)));
  for (char& c : message)
    if (c == '\n') c = ' ';
  if (message.empty()) return std::string(reasonPhrase(response.status));
  return text::truncate(message, maxMessageWidth);
}

// `anonymousApiCall` is true for API requests made without an access token.
void check(const http::Response& response, bool anonymousApiCall) {
  if (response.status >= 200 && response.status < 300) return;
  Error error{ErrorKind::Http, errorMessage(response), response.status, std::nullopt};
  switch (response.status) {
    case 401:
    case 403: error.kind = ErrorKind::Unauthorized; break;
    case 422:
      // Mastodon's answer to requests that need an account but come without one.
      if (anonymousApiCall) error.kind = ErrorKind::Unauthorized;
      break;
    case 404:
    case 410: error.kind = ErrorKind::NotFound; break;
    case 429:
      error.kind = ErrorKind::RateLimited;
      error.retryAfter = http::retryAfter(response, std::chrono::system_clock::now());
      break;
    default: break;
  }
  throw ApiError(std::move(error));
}

// Pages follow the Link header when there is one. Without it, as with some
// non-Mastodon servers, id-ordered lists continue from the last id.
template <typename T>
Page<T> pageFrom(const http::Response& response, std::vector<T> items, bool idOrdered) {
  Page<T> page;
  page.items = std::move(items);
  if (page.items.empty()) return page;
  if (const auto link = response.header("Link")) {
    if (const auto next = http::linkTarget(*link, "next"))
      page.next = http::queryParameter(*next, "max_id").value_or("");
  } else if (idOrdered) {
    page.next = page.items.back().id;
  }
  return page;
}

// A random key that lets the server recognize a retried post.
std::string idempotencyKey() {
  std::random_device device;
  std::uniform_int_distribution<unsigned> digit(0, 15);
  std::string key(32, '0');
  for (char& c : key) c = "0123456789abcdef"[digit(device)];
  return key;
}

std::string pathSegment(std::string_view id) { return http::percentEncode(id); }

}  // namespace

ApiBackend::ApiBackend(std::shared_ptr<http::Client> client, std::string baseUrl,
                       std::string accessToken)
    : client_(std::move(client)), baseUrl_(std::move(baseUrl)), accessToken_(std::move(accessToken)) {}

http::Response ApiBackend::send(http::Request request, Access access) {
  if (access == Access::Account && !signedIn())
    throw ApiError(ErrorKind::Unauthorized, "this needs a signed-in account");
  request.url = baseUrl_ + request.url;
  request.headers.emplace_back("Accept", "application/json");
  if (signedIn()) request.headers.emplace_back("Authorization", "Bearer " + accessToken_);
  http::Response response = client_->send(request);
  check(response, !signedIn());
  return response;
}

http::Response ApiBackend::get(std::string pathAndQuery, Access access) {
  http::Request request;
  request.url = std::move(pathAndQuery);
  return send(std::move(request), access);
}

mastodon::Instance ApiBackend::instance() {
  try {
    return mastodon::parseInstance(get("/api/v2/instance", Access::Public).body);
  } catch (const ApiError& e) {
    // Servers older than Mastodon 4.0 only have the first version.
    if (e.error().kind != ErrorKind::NotFound) throw;
  }
  return mastodon::parseInstance(get("/api/v1/instance", Access::Public).body);
}

mastodon::Account ApiBackend::verifyCredentials() {
  return mastodon::parseAccount(get("/api/v1/accounts/verify_credentials", Access::Account).body);
}

Page<Status> ApiBackend::timeline(TimelineKind kind, const PageRequest& page) {
  std::string_view path;
  Access access = Access::Account;
  bool idOrdered = true;
  bool local = false;
  switch (kind) {
    case TimelineKind::Home: path = "/api/v1/timelines/home"; break;
    case TimelineKind::Local:
      path = "/api/v1/timelines/public";
      access = Access::Public;
      local = true;
      break;
    case TimelineKind::Federated:
      path = "/api/v1/timelines/public";
      access = Access::Public;
      break;
    case TimelineKind::Bookmarks:
      path = "/api/v1/bookmarks";
      idOrdered = false;
      break;
    case TimelineKind::Favourites:
      path = "/api/v1/favourites";
      idOrdered = false;
      break;
  }
  const std::string limit = std::to_string(page.limit);
  const http::Response response =
      get(std::string(path) + http::queryString({{"local", local ? "true" : ""},
                                                 {"max_id", page.maxId},
                                                 {"limit", limit}}),
          access);
  return pageFrom(response, mastodon::parseStatuses(response.body), idOrdered);
}

Page<mastodon::Notification> ApiBackend::notifications(const PageRequest& page) {
  const std::string limit = std::to_string(page.limit);
  const http::Response response = get(
      "/api/v1/notifications" + http::queryString({{"max_id", page.maxId}, {"limit", limit}}),
      Access::Account);
  return pageFrom(response, mastodon::parseNotifications(response.body), true);
}

std::vector<mastodon::CustomEmoji> ApiBackend::customEmojis() {
  return mastodon::parseCustomEmojis(get("/api/v1/custom_emojis", Access::Public).body);
}

SearchResults ApiBackend::search(const std::string& query) {
  // Looking up accounts and posts on other servers is reserved for accounts.
  return mastodon::parseSearchResults(
      get("/api/v2/search" + http::queryString({{"q", query},
                                                {"resolve", signedIn() ? "true" : ""},
                                                {"limit", "20"}}),
          Access::Public)
          .body);
}

Status ApiBackend::post(const NewStatus& draft) {
  nlohmann::json body = {{"status", draft.text}, {"visibility", mastodon::apiName(draft.visibility)}};
  if (!draft.spoilerText.empty()) body["spoiler_text"] = draft.spoilerText;
  if (draft.sensitive) body["sensitive"] = true;
  if (!draft.inReplyToId.empty()) body["in_reply_to_id"] = draft.inReplyToId;
  http::Request request;
  request.method = "POST";
  request.url = "/api/v1/statuses";
  request.headers = {{"Content-Type", "application/json"}, {"Idempotency-Key", idempotencyKey()}};
  request.body = body.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
  return mastodon::parseStatus(send(std::move(request), Access::Account).body);
}

Status ApiBackend::statusAction(const std::string& id, std::string_view action) {
  http::Request request;
  request.method = "POST";
  request.url = fmt::format("/api/v1/statuses/{}/{}", pathSegment(id), action);
  Status status = mastodon::parseStatus(send(std::move(request), Access::Account).body);
  // Boosting answers with the new boost, which wraps the status.
  if (status.reblog) return *status.reblog;
  return status;
}

Status ApiBackend::setReblogged(const std::string& id, bool reblogged) {
  return statusAction(id, reblogged ? "reblog" : "unreblog");
}

Status ApiBackend::setFavourited(const std::string& id, bool favourited) {
  return statusAction(id, favourited ? "favourite" : "unfavourite");
}

Status ApiBackend::setBookmarked(const std::string& id, bool bookmarked) {
  return statusAction(id, bookmarked ? "bookmark" : "unbookmark");
}

std::vector<std::uint8_t> ApiBackend::fetchMedia(const std::string& url) {
  // Media often lives on another host, which must not see the access token.
  if (!url.starts_with("https://") && !url.starts_with("http://"))
    throw ApiError(ErrorKind::NotFound, "not a web address: " + url);
  http::Request request;
  request.url = url;
  request.headers.emplace_back("Accept", "image/*");
  const http::Response response = client_->send(request);
  check(response, false);
  return {response.body.begin(), response.body.end()};
}

}  // namespace turbotoot
