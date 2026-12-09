#pragma once

#include <chrono>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// A minimal HTTP abstraction so that the Mastodon client can be tested without
// a network, plus the bits of HTTP it needs to understand.
namespace turbotoot::http {

using Headers = std::vector<std::pair<std::string, std::string>>;

struct Request {
  std::string method = "GET";
  std::string url;
  Headers headers;
  std::string body;
};

struct Response {
  int status = 0;
  Headers headers;
  std::string body;

  // Returns the first header with this name, ignoring case.
  std::optional<std::string_view> header(std::string_view name) const;
};

class Client {
 public:
  virtual ~Client() = default;

  // Sends `request` and returns the final response after redirects, whatever
  // its status. Throws ApiError with ErrorKind::Network if there is none.
  // Must be safe to call from several threads at once.
  virtual Response send(const Request& request) = 0;

  // Makes requests in progress fail soon and later ones fail at once.
  virtual void shutDown() {}
};

// Percent-encodes everything except the unreserved characters of RFC 3986.
std::string percentEncode(std::string_view text);
std::string percentDecode(std::string_view text);

using Parameters = std::vector<std::pair<std::string_view, std::string_view>>;

// Builds "a=1&b=2" from the parameters with non-empty values, for query
// strings and application/x-www-form-urlencoded bodies.
std::string formEncode(const Parameters& params);

// Returns "?" and formEncode(params), or "" if no parameter has a value.
std::string queryString(const Parameters& params);

// Returns the decoded value of a query parameter of `url`.
std::optional<std::string> queryParameter(std::string_view url, std::string_view name);

// Returns the target of the link with relation `rel` in an RFC 8288 Link
// header, such as <https://example.com/?max_id=1>; rel="next".
std::optional<std::string> linkTarget(std::string_view header, std::string_view rel);

// How long a rate-limited client should wait before trying again, from the
// Retry-After header (in seconds) or else Mastodon's X-RateLimit-Reset (a
// timestamp). At least one second.
std::optional<std::chrono::seconds> retryAfter(const Response& response,
                                               std::chrono::system_clock::time_point now);

}  // namespace turbotoot::http
