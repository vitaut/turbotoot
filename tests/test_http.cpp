#include "core/http.hpp"

#include <doctest.h>

#include "core/time_format.hpp"

using namespace turbotoot;
using namespace std::chrono_literals;

TEST_CASE("percent-encoding keeps only unreserved characters") {
  CHECK(http::percentEncode("AZaz09-._~") == "AZaz09-._~");
  CHECK(http::percentEncode("a b&c=d/e?#") == "a%20b%26c%3Dd%2Fe%3F%23");
  CHECK(http::percentEncode("#VGA") == "%23VGA");
  CHECK(http::percentEncode("caf\xC3\xA9") == "caf%C3%A9");
  CHECK(http::percentDecode("caf%C3%a9%20ok") == "caf\xC3\xA9 ok");
  CHECK(http::percentDecode("100%") == "100%");
  CHECK(http::percentDecode("%zz%4") == "%zz%4");
}

TEST_CASE("query strings skip empty values") {
  CHECK(http::queryString({}) == "");
  CHECK(http::queryString({{"max_id", ""}, {"limit", "20"}}) == "?limit=20");
  CHECK(http::queryString({{"q", "@ada@example.com"}, {"resolve", "true"}}) ==
        "?q=%40ada%40example.com&resolve=true");
}

TEST_CASE("query parameters are found and decoded") {
  const std::string url = "https://example.com/api/v1/bookmarks?limit=20&max_id=10%2B1#top";
  CHECK(http::queryParameter(url, "max_id") == "10+1");
  CHECK(http::queryParameter(url, "limit") == "20");
  CHECK_FALSE(http::queryParameter(url, "top"));
  CHECK_FALSE(http::queryParameter("https://example.com/", "max_id"));
  CHECK(http::queryParameter("https://example.com/?flag", "flag") == "");
}

TEST_CASE("Link headers yield the target of a relation") {
  const std::string mastodon =
      "<https://mastodon.example/api/v1/favourites?max_id=1234>; rel=\"next\", "
      "<https://mastodon.example/api/v1/favourites?min_id=5678>; rel=\"prev\"";
  CHECK(http::linkTarget(mastodon, "next") == "https://mastodon.example/api/v1/favourites?max_id=1234");
  CHECK(http::linkTarget(mastodon, "prev") == "https://mastodon.example/api/v1/favourites?min_id=5678");
  CHECK_FALSE(http::linkTarget(mastodon, "last"));

  // Quoted commas, extra parameters, several relations and odd spacing.
  const std::string odd = "<https://a.example/1>;title=\"x, y\";rel=prev ,"
                          "<https://a.example/2,3> ; rel=\"last NEXT\"";
  CHECK(http::linkTarget(odd, "next") == "https://a.example/2,3");
  CHECK(http::linkTarget(odd, "prev") == "https://a.example/1");
  CHECK_FALSE(http::linkTarget("", "next"));
  CHECK_FALSE(http::linkTarget("<https://broken.example/", "next"));
}

TEST_CASE("headers are looked up ignoring case") {
  http::Response response;
  response.headers = {{"Content-Type", "application/json"}, {"link", "<a>; rel=next"}};
  CHECK(response.header("content-type") == "application/json");
  CHECK(response.header("Link") == "<a>; rel=next");
  CHECK_FALSE(response.header("Retry-After"));
}

TEST_CASE("rate limits say when to try again") {
  const auto now = std::chrono::system_clock::time_point(*timefmt::parse("2026-12-09T10:00:00Z"));
  http::Response response;
  CHECK_FALSE(http::retryAfter(response, now));

  response.headers = {{"X-RateLimit-Reset", "2026-12-09T10:04:59.500000Z"}};
  CHECK(http::retryAfter(response, now) == 299s);
  response.headers = {{"X-RateLimit-Reset", "2026-12-09T09:00:00Z"}};
  CHECK(http::retryAfter(response, now) == 1s);

  // Retry-After wins over X-RateLimit-Reset.
  response.headers.emplace_back("Retry-After", " 42 ");
  CHECK(http::retryAfter(response, now) == 42s);
  response.headers = {{"Retry-After", "Wed, 09 Dec 2026 10:05:00 GMT"}};
  CHECK_FALSE(http::retryAfter(response, now));
}
