#include "net/curl_client.hpp"

#include <curl/curl.h>
#include <fmt/format.h>

#include <memory>
#include <string_view>

#include "core/error.hpp"
#include "core/strings.hpp"

namespace turbotoot::net {
namespace {

void initializeCurl() {
  static const CURLcode result = curl_global_init(CURL_GLOBAL_DEFAULT);
  if (result != CURLE_OK)
    throw ApiError(ErrorKind::Network,
                   fmt::format("cannot initialize libcurl: {}", curl_easy_strerror(result)));
}

// The handle of the calling thread, kept for connection reuse.
CURL* threadHandle() {
  struct Handle {
    CURL* curl = curl_easy_init();
    ~Handle() {
      if (curl) curl_easy_cleanup(curl);
    }
  };
  thread_local Handle handle;
  return handle.curl;
}

struct Transfer {
  http::Response response;
  std::size_t maxSize = 0;
  bool tooLarge = false;
  const std::atomic<bool>* stopped = nullptr;
};

std::size_t receiveBody(char* data, std::size_t size, std::size_t count, void* user) {
  auto& transfer = *static_cast<Transfer*>(user);
  const std::size_t bytes = size * count;
  if (transfer.response.body.size() + bytes > transfer.maxSize) {
    transfer.tooLarge = true;
    return 0;
  }
  transfer.response.body.append(data, bytes);
  return bytes;
}

std::size_t receiveHeader(char* data, std::size_t size, std::size_t count, void* user) {
  auto& transfer = *static_cast<Transfer*>(user);
  const std::size_t bytes = size * count;
  const std::string_view line(data, bytes);
  if (line.starts_with("HTTP/")) {
    // The status line of another response, such as the target of a redirect.
    transfer.response.headers.clear();
  } else if (const std::size_t colon = line.find(':'); colon != std::string_view::npos) {
    transfer.response.headers.emplace_back(strings::trim(line.substr(0, colon)),
                                           strings::trim(line.substr(colon + 1)));
  }
  return bytes;
}

int progress(void* user, curl_off_t, curl_off_t, curl_off_t, curl_off_t) {
  return static_cast<Transfer*>(user)->stopped->load() ? 1 : 0;
}

}  // namespace

CurlClient::CurlClient(CurlOptions options) : options_(std::move(options)) { initializeCurl(); }

http::Response CurlClient::send(const http::Request& request) {
  if (stopped_) throw ApiError(ErrorKind::Network, "cancelled");
  CURL* curl = threadHandle();
  if (!curl) throw ApiError(ErrorKind::Network, "cannot create a libcurl handle");
  // The handle must not keep pointers to the locals below once they are gone.
  const std::unique_ptr<CURL, decltype(&curl_easy_reset)> reset(curl, curl_easy_reset);

  std::unique_ptr<curl_slist, decltype(&curl_slist_free_all)> headers(nullptr, curl_slist_free_all);
  auto addHeader = [&](const std::string& line) {
    if (curl_slist* list = curl_slist_append(headers.get(), line.c_str())) {
      (void)headers.release();
      headers.reset(list);
    }
  };
  for (const auto& [name, value] : request.headers)
    addHeader(value.empty() ? name + ";" : name + ": " + value);
  addHeader("Expect:");  // No "100 Continue" round trip before sending a body.

  Transfer transfer;
  transfer.maxSize = options_.maxResponseSize;
  transfer.stopped = &stopped_;
  char errorBuffer[CURL_ERROR_SIZE] = "";

  curl_easy_setopt(curl, CURLOPT_URL, request.url.c_str());
  curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers.get());
  curl_easy_setopt(curl, CURLOPT_USERAGENT, options_.userAgent.c_str());
  curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
  curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, long(options_.connectTimeout.count()));
  curl_easy_setopt(curl, CURLOPT_TIMEOUT, long(options_.timeout.count()));
  curl_easy_setopt(curl, CURLOPT_ACCEPT_ENCODING, "");  // Whatever compression libcurl supports.
  curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
  curl_easy_setopt(curl, CURLOPT_MAXREDIRS, 5L);
  // Redirects never downgrade to plain HTTP, where libcurl older than 7.83
  // would still send the Authorization header.
  const bool secure = request.url.starts_with("https://");
#if LIBCURL_VERSION_NUM >= 0x075500
  curl_easy_setopt(curl, CURLOPT_PROTOCOLS_STR, "http,https");
  curl_easy_setopt(curl, CURLOPT_REDIR_PROTOCOLS_STR, secure ? "https" : "http,https");
#else
  curl_easy_setopt(curl, CURLOPT_PROTOCOLS, long(CURLPROTO_HTTP | CURLPROTO_HTTPS));
  curl_easy_setopt(curl, CURLOPT_REDIR_PROTOCOLS,
                   secure ? long(CURLPROTO_HTTPS) : long(CURLPROTO_HTTP | CURLPROTO_HTTPS));
#endif
  curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, receiveBody);
  curl_easy_setopt(curl, CURLOPT_WRITEDATA, &transfer);
  curl_easy_setopt(curl, CURLOPT_HEADERFUNCTION, receiveHeader);
  curl_easy_setopt(curl, CURLOPT_HEADERDATA, &transfer);
  curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
  curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, progress);
  curl_easy_setopt(curl, CURLOPT_XFERINFODATA, &transfer);
  curl_easy_setopt(curl, CURLOPT_ERRORBUFFER, errorBuffer);
  if (request.method != "GET") {
    if (request.method == "POST" || !request.body.empty()) {
      curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE_LARGE, curl_off_t(request.body.size()));
      curl_easy_setopt(curl, CURLOPT_POSTFIELDS, request.body.c_str());
    }
    if (request.method != "POST") curl_easy_setopt(curl, CURLOPT_CUSTOMREQUEST, request.method.c_str());
  }

  const CURLcode result = curl_easy_perform(curl);
  if (result != CURLE_OK) {
    std::string message;
    if (result == CURLE_ABORTED_BY_CALLBACK)
      message = "cancelled";
    else if (transfer.tooLarge)
      message = fmt::format("the response is larger than {} MiB", options_.maxResponseSize >> 20);
    else
      message = errorBuffer[0] ? std::string(strings::trim(errorBuffer)) : curl_easy_strerror(result);
    throw ApiError(ErrorKind::Network, message);
  }
  long status = 0;
  curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
  transfer.response.status = int(status);
  return std::move(transfer.response);
}

}  // namespace turbotoot::net
