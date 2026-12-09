#pragma once

#include <atomic>
#include <chrono>
#include <cstddef>
#include <string>

#include "core/http.hpp"

namespace turbotoot::net {

struct CurlOptions {
  std::string userAgent;
  std::chrono::seconds connectTimeout{10};
  // Requests that take longer than this in total fail.
  std::chrono::seconds timeout{30};
  // Larger responses fail instead of filling up memory.
  std::size_t maxResponseSize = 16 * 1024 * 1024;
};

// An HTTP client based on libcurl. Each thread reuses one libcurl handle for
// all its requests, which keeps connections to the servers open.
class CurlClient final : public http::Client {
 public:
  // Throws ApiError if libcurl cannot be initialized. The first client must
  // be created before other threads use libcurl.
  explicit CurlClient(CurlOptions options);

  http::Response send(const http::Request& request) override;
  void shutDown() override { stopped_ = true; }

 private:
  const CurlOptions options_;
  std::atomic<bool> stopped_{false};
};

}  // namespace turbotoot::net
