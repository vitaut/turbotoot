#include "core/api_backend.hpp"

#include <doctest.h>
#include <fmt/format.h>

#include <deque>
#include <functional>

#include "core/error.hpp"
#include "core/strings.hpp"
#include "mock/resources.hpp"

using namespace turbotoot;
using namespace std::chrono_literals;

namespace {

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

std::optional<std::string> header(const http::Request& request, std::string_view name) {
  for (const auto& [key, value] : request.headers)
    if (strings::equalsIgnoreCase(key, name)) return value;
  return std::nullopt;
}

std::string statusJson(std::string_view id, bool reblogged = false) {
  return fmt::format(R"({{"id": "{}", "content": "<p>hi</p>", "reblogged": {},
                          "account": {{"id": "1", "acct": "ada"}}}})",
                     id, reblogged);
}

std::string sample(std::string_view file) {
  return std::string(resources::text("data/mock/" + std::string(file)));
}

Error failure(auto call) {
  try {
    call();
  } catch (const ApiError& e) {
    return e.error();
  }
  FAIL("expected an ApiError");
  return {};
}

struct Fixture {
  explicit Fixture(std::string token = {})
      : client(std::make_shared<FakeClient>()),
        backend(client, "https://mastodon.example", std::move(token)) {}

  std::shared_ptr<FakeClient> client;
  ApiBackend backend;
};

}  // namespace

TEST_CASE("public timelines are read without an account") {
  Fixture f;
  CHECK_FALSE(f.backend.signedIn());
  f.client->reply(200, sample("local.json"),
                  {{"Link", "<https://mastodon.example/api/v1/timelines/public?local=true&max_id=999>; "
                            "rel=\"next\""}});
  const Page<mastodon::Status> page = f.backend.timeline(TimelineKind::Local, {});
  const http::Request& request = f.client->last();
  CHECK(request.method == "GET");
  CHECK(request.url == "https://mastodon.example/api/v1/timelines/public?local=true&limit=20");
  CHECK(header(request, "Accept") == "application/json");
  CHECK_FALSE(header(request, "Authorization"));
  CHECK(page.items.size() == 10);
  CHECK(page.next == "999");

  // Without a Link header, id-ordered timelines continue from the last id.
  f.client->reply(200, sample("federated.json"));
  const auto federated = f.backend.timeline(TimelineKind::Federated, {"500", 40});
  CHECK(f.client->last().url == "https://mastodon.example/api/v1/timelines/public?max_id=500&limit=40");
  REQUIRE_FALSE(federated.items.empty());
  CHECK(federated.next == federated.items.back().id);

  f.client->reply(200, "[]");
  const auto end = f.backend.timeline(TimelineKind::Federated, {federated.next, 20});
  CHECK(end.items.empty());
  CHECK(end.next.empty());
}

TEST_CASE("account requests need a token, which is sent along") {
  Fixture signedOut;
  const Error error = failure([&] { signedOut.backend.timeline(TimelineKind::Home, {}); });
  CHECK(error.kind == ErrorKind::Unauthorized);
  CHECK(signedOut.client->requests.empty());
  CHECK(failure([&] { signedOut.backend.notifications({}); }).kind == ErrorKind::Unauthorized);
  CHECK(failure([&] { signedOut.backend.post({}); }).kind == ErrorKind::Unauthorized);
  CHECK(signedOut.client->requests.empty());

  Fixture f("s3cret");
  CHECK(f.backend.signedIn());
  f.client->reply(200, sample("home.json"));
  f.backend.timeline(TimelineKind::Home, {"123", 20});
  CHECK(f.client->last().url == "https://mastodon.example/api/v1/timelines/home?max_id=123&limit=20");
  CHECK(header(f.client->last(), "Authorization") == "Bearer s3cret");

  f.client->reply(200, sample("account.json"));
  CHECK(f.backend.verifyCredentials().username == "sysop");
  CHECK(f.client->last().url == "https://mastodon.example/api/v1/accounts/verify_credentials");

  f.client->reply(200, sample("notifications.json"));
  CHECK(f.backend.notifications({}).items.size() == 11);
  CHECK(f.client->last().url == "https://mastodon.example/api/v1/notifications?limit=20");
}

TEST_CASE("bookmarks and favourites follow the Link header only") {
  Fixture f("token");
  f.client->reply(200, sample("home.json"),
                  {{"link", "<https://mastodon.example/api/v1/bookmarks?max_id=77>; rel=\"next\", "
                            "<https://mastodon.example/api/v1/bookmarks?min_id=99>; rel=\"prev\""}});
  const auto bookmarks = f.backend.timeline(TimelineKind::Bookmarks, {});
  CHECK(f.client->last().url == "https://mastodon.example/api/v1/bookmarks?limit=20");
  CHECK(bookmarks.next == "77");

  f.client->reply(200, sample("home.json"));
  const auto favourites = f.backend.timeline(TimelineKind::Favourites, {"77", 20});
  CHECK(f.client->last().url == "https://mastodon.example/api/v1/favourites?max_id=77&limit=20");
  CHECK_FALSE(favourites.items.empty());
  CHECK(favourites.next.empty());
}

TEST_CASE("the instance falls back to the first API version") {
  Fixture f;
  f.client->reply(404, R"({"error": "Record not found"})");
  f.client->reply(200, R"({"uri": "https://old.example/", "title": "Old", "max_toot_chars": 1000})");
  const mastodon::Instance instance = f.backend.instance();
  REQUIRE(f.client->requests.size() == 2);
  CHECK(f.client->requests[0].url == "https://mastodon.example/api/v2/instance");
  CHECK(f.client->requests[1].url == "https://mastodon.example/api/v1/instance");
  CHECK(instance.domain == "old.example");
  CHECK(instance.maxCharacters == 1000);

  f.client->reply(200, sample("instance.json"));
  CHECK(f.backend.instance().domain == "turbotoot.example");
  CHECK(f.client->requests.size() == 3);

  f.client->reply(503, "<html>down</html>");
  CHECK(failure([&] { f.backend.instance(); }).kind == ErrorKind::Http);
  CHECK(f.client->requests.size() == 4);
}

TEST_CASE("HTTP errors become API errors") {
  Fixture f("token");
  auto fail = [&](int status, std::string body, http::Headers headers = {}) {
    f.client->reply(status, std::move(body), std::move(headers));
    return failure([&] { f.backend.customEmojis(); });
  };

  Error error = fail(401, R"({"error": "The access token is invalid"})");
  CHECK(error.kind == ErrorKind::Unauthorized);
  CHECK(error.httpStatus == 401);
  CHECK(error.message == "The access token is invalid");
  CHECK(describe(error) == "Not authorized: The access token is invalid");

  error = fail(429, R"({"error": "Too many requests"})", {{"Retry-After", "30"}});
  CHECK(error.kind == ErrorKind::RateLimited);
  CHECK(error.retryAfter == 30s);

  error = fail(422, R"({"error": "Validation failed", "error_description": "Text can't be blank"})");
  CHECK(error.kind == ErrorKind::Http);
  CHECK(error.message == "Validation failed: Text can't be blank");

  error = fail(502, "<html><body>Bad gateway\x01</body></html>");
  CHECK(error.kind == ErrorKind::Http);
  CHECK(error.message == "Bad Gateway");

  error = fail(500, R"({"error": "line one\nline\ttwo \u0007"})");
  CHECK(error.message == "line one line two");

  CHECK(fail(404, "").kind == ErrorKind::NotFound);
  CHECK(fail(410, "").kind == ErrorKind::NotFound);
  CHECK(fail(200, "<html>").kind == ErrorKind::Parse);
  CHECK(fail(200, "{}").kind == ErrorKind::Parse);

  // No queued response: the client cannot reach the server.
  error = failure([&] { f.backend.customEmojis(); });
  CHECK(error.kind == ErrorKind::Network);
  CHECK(error.message == "Could not resolve host");
}

TEST_CASE("servers that want an account for public timelines say so") {
  Fixture f;
  f.client->reply(422, R"({"error": "This method requires an authenticated user"})");
  const Error error = failure([&] { f.backend.timeline(TimelineKind::Local, {}); });
  CHECK(error.kind == ErrorKind::Unauthorized);
  CHECK(describe(error) == "Not authorized: This method requires an authenticated user");

  // With a token, 422 is a validation error.
  Fixture signedIn("token");
  signedIn.client->reply(422, R"({"error": "Validation failed"})");
  CHECK(failure([&] { signedIn.backend.post({}); }).kind == ErrorKind::Http);
}

TEST_CASE("posting sends JSON with an idempotency key") {
  Fixture f("token");
  NewStatus draft;
  draft.text = "Hello, \"world\" \xF0\x9F\x91\x8B";
  draft.visibility = mastodon::Visibility::Unlisted;
  f.client->reply(200, statusJson("42"));
  CHECK(f.backend.post(draft).id == "42");
  const http::Request& request = f.client->last();
  CHECK(request.method == "POST");
  CHECK(request.url == "https://mastodon.example/api/v1/statuses");
  CHECK(header(request, "Content-Type") == "application/json");
  const auto key = header(request, "Idempotency-Key");
  REQUIRE(key);
  CHECK(key->size() == 32);
  CHECK(request.body ==
        R"({"status":"Hello, \"world\" )" "\xF0\x9F\x91\x8B" R"(","visibility":"unlisted"})");

  draft.spoilerText = "spoilers";
  draft.inReplyToId = "7";
  draft.sensitive = true;
  f.client->reply(200, statusJson("43"));
  f.backend.post(draft);
  CHECK(f.client->last().body ==
        R"({"in_reply_to_id":"7","sensitive":true,"spoiler_text":"spoilers","status":"Hello, \"world\" )"
        "\xF0\x9F\x91\x8B" R"(","visibility":"unlisted"})");
  CHECK(header(f.client->last(), "Idempotency-Key") != key);

  // Malformed UTF-8 is replaced rather than failing the post.
  draft = {};
  draft.text = "bad \xFF byte";
  f.client->reply(200, statusJson("44"));
  f.backend.post(draft);
  CHECK(f.client->last().body.find("bad \xEF\xBF\xBD byte") != std::string::npos);
}

TEST_CASE("interactions return the status, not the boost") {
  Fixture f("token");
  f.client->reply(200, fmt::format(R"({{"id": "900", "reblog": {}}})", statusJson("12", true)));
  const mastodon::Status boosted = f.backend.setReblogged("12", true);
  CHECK(f.client->last().method == "POST");
  CHECK(f.client->last().url == "https://mastodon.example/api/v1/statuses/12/reblog");
  CHECK(boosted.id == "12");
  CHECK(boosted.reblogged);

  f.client->reply(200, statusJson("12"));
  CHECK(f.backend.setReblogged("12", false).id == "12");
  CHECK(f.client->last().url == "https://mastodon.example/api/v1/statuses/12/unreblog");

  const std::vector<std::pair<std::string, std::function<void()>>> actions = {
      {"favourite", [&] { f.backend.setFavourited("12", true); }},
      {"unfavourite", [&] { f.backend.setFavourited("12", false); }},
      {"bookmark", [&] { f.backend.setBookmarked("12", true); }},
      {"unbookmark", [&] { f.backend.setBookmarked("12", false); }},
  };
  for (const auto& [action, call] : actions) {
    f.client->reply(200, statusJson("12"));
    call();
    CHECK(f.client->last().url == "https://mastodon.example/api/v1/statuses/12/" + action);
  }

  f.client->reply(200, statusJson("x"));
  f.backend.setFavourited("../x?y", true);
  CHECK(f.client->last().url == "https://mastodon.example/api/v1/statuses/..%2Fx%3Fy/favourite");
}

TEST_CASE("search resolves remote results only for accounts") {
  Fixture f;
  f.client->reply(200, fmt::format(R"({{"accounts": [{{"id": "3", "acct": "ada@example.com"}}],
                                       "statuses": [{}],
                                       "hashtags": [{{"name": "vga", "url": "https://x/tags/vga"}}]}})",
                                   statusJson("5")));
  const SearchResults results = f.backend.search("#VGA cards");
  CHECK(f.client->last().url == "https://mastodon.example/api/v2/search?q=%23VGA%20cards&limit=20");
  REQUIRE(results.accounts.size() == 1);
  CHECK(results.accounts[0].acct == "ada@example.com");
  REQUIRE(results.statuses.size() == 1);
  CHECK(results.statuses[0].id == "5");
  REQUIRE(results.hashtags.size() == 1);
  CHECK(results.hashtags[0].name == "vga");

  Fixture signedIn("token");
  signedIn.client->reply(200, "{}");
  CHECK(signedIn.backend.search("@ada@example.com").accounts.empty());
  CHECK(signedIn.client->last().url ==
        "https://mastodon.example/api/v2/search?q=%40ada%40example.com&resolve=true&limit=20");
}

TEST_CASE("media is fetched without the access token") {
  Fixture f("token");
  f.client->reply(200, std::string("\x89PNG", 4));
  const auto bytes = f.backend.fetchMedia("https://files.example/avatar.png");
  CHECK(bytes == std::vector<std::uint8_t>{0x89, 'P', 'N', 'G'});
  CHECK(f.client->last().url == "https://files.example/avatar.png");
  CHECK_FALSE(header(f.client->last(), "Authorization"));

  f.client->reply(404, "");
  CHECK(failure([&] { f.backend.fetchMedia("https://files.example/gone.png"); }).kind ==
        ErrorKind::NotFound);
  const std::size_t sent = f.client->requests.size();
  CHECK(failure([&] { f.backend.fetchMedia("file:///etc/passwd"); }).kind == ErrorKind::NotFound);
  CHECK(f.client->requests.size() == sent);
}

TEST_CASE("shutting down reaches the HTTP client") {
  Fixture f;
  f.backend.shutDown();
  CHECK(f.client->stopped);
}
