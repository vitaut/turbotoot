#pragma once

#include <memory>
#include <string>
#include <string_view>

#include "core/backend.h"
#include "core/http.h"

namespace turbotoot {

// Throws ApiError unless `response` is successful, with the explanation from a
// Mastodon error response. `anonymousApiCall` is true for API requests made
// without an access token.
void checkResponse(const http::Response& response, bool anonymousApiCall);

// Talks to a Mastodon server, or another server that implements the Mastodon
// API, through its REST API. Thread-safe if the HTTP client is.
class ApiBackend final : public Backend {
 public:
  // `baseUrl` is the address of the server such as "https://mastodon.social".
  // Without an access token only public information can be read.
  ApiBackend(std::shared_ptr<http::Client> client, std::string baseUrl, std::string accessToken = {});

  const std::string& baseUrl() const { return baseUrl_; }

  bool signedIn() const override { return !accessToken_.empty(); }
  void shutDown() override { client_->shutDown(); }
  mastodon::Instance instance() override;
  mastodon::Account verifyCredentials() override;
  Page<mastodon::Status> timeline(TimelineKind kind, const PageRequest& page) override;
  Page<mastodon::Notification> notifications(const PageRequest& page) override;
  std::vector<mastodon::CustomEmoji> customEmojis() override;
  SearchResults search(const std::string& query) override;
  mastodon::Status post(const NewStatus& status) override;
  mastodon::Status setReblogged(const std::string& id, bool reblogged) override;
  mastodon::Status setFavourited(const std::string& id, bool favourited) override;
  mastodon::Status setBookmarked(const std::string& id, bool bookmarked) override;
  std::vector<std::uint8_t> fetchMedia(const std::string& url) override;

 private:
  enum class Access { Public, Account };

  // Sends a request for the API endpoint `request.url` (a path and query) and
  // returns the response if it was successful, throwing ApiError otherwise.
  http::Response send(http::Request request, Access access);
  http::Response get(std::string pathAndQuery, Access access);
  mastodon::Status statusAction(const std::string& id, std::string_view action);

  std::shared_ptr<http::Client> client_;
  const std::string baseUrl_;
  const std::string accessToken_;
};

}  // namespace turbotoot
