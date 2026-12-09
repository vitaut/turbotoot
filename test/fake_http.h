#pragma once

#include <doctest.h>

#include <deque>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/error.h"
#include "core/http.h"
#include "core/strings.h"

namespace turbotoot::testing {

// Records requests and answers them with queued responses.
class FakeClient : public http::Client {
 public:
  http::Response send(const http::Request& request) override {
    requests.push_back(request);
    if (responses.empty()) throw ApiError(ErrorKind::Network, "Could not resolve host");
    http::Response response = std::move(responses.front());
    responses.pop_front();
    return response;
  }

  void shutDown() override { stopped = true; }

  void reply(int status, std::string body, http::Headers headers = {}) {
    responses.push_back({status, std::move(headers), std::move(body)});
  }

  const http::Request& last() const {
    REQUIRE_FALSE(requests.empty());
    return requests.back();
  }

  std::vector<http::Request> requests;
  std::deque<http::Response> responses;
  bool stopped = false;
};

inline std::optional<std::string> header(const http::Request& request, std::string_view name) {
  for (const auto& [key, value] : request.headers)
    if (strings::equalsIgnoreCase(key, name)) return value;
  return std::nullopt;
}

// Returns the error thrown by `call`.
Error failure(auto call) {
  try {
    call();
  } catch (const ApiError& e) {
    return e.error();
  }
  FAIL("expected an ApiError");
  return {};
}

}  // namespace turbotoot::testing
