#include "core/oauth.h"

#include <doctest.h>

#include "fake_http.h"

using namespace turbotoot;
using namespace turbotoot::testing;

namespace {

const std::string base = "https://mastodon.example";
const oauth::AppCredentials app{"the id", "the secret"};

// The value of a field in a form-encoded body.
std::optional<std::string> field(const http::Request& request, std::string_view name) {
  return http::queryParameter("?" + request.body, name);
}

}  // namespace

TEST_CASE("registering the app") {
  FakeClient client;
  client.reply(200, R"({"id": "5", "name": "turbotoot", "client_id": "abc", "client_secret": "xyz"})");

  const oauth::AppCredentials credentials =
      oauth::registerApp(client, base, "turbotoot", "https://example.org/turbotoot");

  CHECK(credentials.clientId == "abc");
  CHECK(credentials.clientSecret == "xyz");
  const http::Request& request = client.last();
  CHECK(request.method == "POST");
  CHECK(request.url == base + "/api/v1/apps");
  CHECK(header(request, "Content-Type") == "application/x-www-form-urlencoded");
  CHECK(field(request, "client_name") == "turbotoot");
  CHECK(field(request, "redirect_uris") == "urn:ietf:wg:oauth:2.0:oob");
  CHECK(field(request, "scopes") == "read write:statuses write:favourites write:bookmarks");
  CHECK(field(request, "website") == "https://example.org/turbotoot");
}

TEST_CASE("registration failures") {
  FakeClient client;
  client.reply(422, R"({"error": "Validation failed: Redirect URI must be an absolute URI."})");
  Error error = failure([&] { oauth::registerApp(client, base, "turbotoot", ""); });
  CHECK(error.kind == ErrorKind::Http);
  CHECK(error.message == "Validation failed: Redirect URI must be an absolute URI.");

  client.reply(200, R"({"client_id": "abc"})");
  error = failure([&] { oauth::registerApp(client, base, "turbotoot", ""); });
  CHECK(error.kind == ErrorKind::Parse);

  client.reply(200, "<html>");
  CHECK(failure([&] { oauth::registerApp(client, base, "turbotoot", ""); }).kind == ErrorKind::Parse);
}

TEST_CASE("the authorization page") {
  const std::string url = oauth::authorizationUrl(base, app);
  CHECK(url.starts_with(base + "/oauth/authorize?"));
  CHECK(http::queryParameter(url, "response_type") == "code");
  CHECK(http::queryParameter(url, "client_id") == "the id");
  CHECK(http::queryParameter(url, "redirect_uri") == "urn:ietf:wg:oauth:2.0:oob");
  CHECK(http::queryParameter(url, "scope") == "read write:statuses write:favourites write:bookmarks");
  CHECK(url.find("client_secret") == std::string::npos);
  CHECK(url.find(' ') == std::string::npos);
}

TEST_CASE("exchanging the code for a token") {
  FakeClient client;
  client.reply(200, R"({"access_token": "t0k3n", "token_type": "Bearer", "scope": "read"})");

  CHECK(oauth::requestToken(client, base, app, "c0de") == "t0k3n");

  const http::Request& request = client.last();
  CHECK(request.method == "POST");
  CHECK(request.url == base + "/oauth/token");
  CHECK(field(request, "grant_type") == "authorization_code");
  CHECK(field(request, "code") == "c0de");
  CHECK(field(request, "client_id") == "the id");
  CHECK(field(request, "client_secret") == "the secret");
  CHECK(field(request, "redirect_uri") == "urn:ietf:wg:oauth:2.0:oob");
  CHECK_FALSE(header(request, "Authorization"));
}

TEST_CASE("a rejected code") {
  for (int status : {400, 401}) {
    FakeClient client;
    client.reply(status, R"({"error": "invalid_grant",
                             "error_description": "The provided authorization grant is invalid."})");
    const Error error = failure([&] { oauth::requestToken(client, base, app, "wrong"); });
    CHECK(error.kind == ErrorKind::Unauthorized);
    CHECK(error.message == "the instance did not accept the code");
  }

  FakeClient client;
  client.reply(503, "");
  CHECK(failure([&] { oauth::requestToken(client, base, app, "c0de"); }).kind == ErrorKind::Http);
  client.reply(200, R"({"token_type": "Bearer"})");
  CHECK(failure([&] { oauth::requestToken(client, base, app, "c0de"); }).kind == ErrorKind::Parse);
}

TEST_CASE("revoking a token") {
  FakeClient client;
  client.reply(200, "{}");
  oauth::revokeToken(client, base, app, "t0k3n");
  const http::Request& request = client.last();
  CHECK(request.url == base + "/oauth/revoke");
  CHECK(field(request, "token") == "t0k3n");
  CHECK(field(request, "client_id") == "the id");
  CHECK(field(request, "client_secret") == "the secret");

  client.reply(403, R"({"error": "unauthorized_client"})");
  CHECK(failure([&] { oauth::revokeToken(client, base, app, "t0k3n"); }).kind == ErrorKind::Unauthorized);
}
