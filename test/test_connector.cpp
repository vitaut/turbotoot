#include "core/connector.h"

#include <doctest.h>

#include "core/files.h"
#include "fake_http.h"
#include "memory_store.h"
#include "temp_dir.h"

using namespace turbotoot;
using namespace turbotoot::testing;

namespace {

constexpr const char* instance = "mastodon.example";
constexpr const char* appJson = R"({"client_id": "the id", "client_secret": "the secret"})";
constexpr const char* tokenJson = R"({"access_token": "t0k3n", "token_type": "Bearer"})";
constexpr const char* accountJson = R"({"id": "1", "username": "ada", "acct": "ada"})";

struct Fixture {
  Connector makeConnector() const {
    return Connector([client = client] { return client; }, secrets, dir / "settings.json");
  }

  // Signs in to `instance` as @ada with the token "t0k3n" for the first time.
  void signIn(Connector& connector) const {
    client->reply(200, appJson);
    connector.startSignIn(instance);
    client->reply(200, tokenJson);
    client->reply(200, accountJson);
    connector.finishSignIn(instance, "c0de");
  }

  std::string settingsFile() const { return files::read(dir / "settings.json").value_or(""); }

  TempDir dir;
  std::shared_ptr<FakeClient> client = std::make_shared<FakeClient>();
  std::shared_ptr<MemoryStore> secrets = std::make_shared<MemoryStore>();
};

}  // namespace

TEST_CASE("connecting without an account") {
  Fixture f;
  Connector connector = f.makeConnector();
  CHECK(connector.lastInstance().empty());

  const auto backend = connector.connect(instance);
  CHECK_FALSE(backend->signedIn());
  CHECK_FALSE(connector.savedAccount(instance));
  CHECK(connector.lastInstance() == instance);
  CHECK(f.makeConnector().lastInstance() == instance);

  f.client->reply(200, R"({"domain": "mastodon.example", "title": "Example"})");
  backend->instance();
  CHECK(f.client->last().url == "https://mastodon.example/api/v2/instance");
}

TEST_CASE("signing in") {
  Fixture f;
  Connector connector = f.makeConnector();

  f.client->reply(200, appJson);
  const std::string url = connector.startSignIn(instance);
  CHECK(f.client->last().url == "https://mastodon.example/api/v1/apps");
  CHECK(url.starts_with("https://mastodon.example/oauth/authorize?"));
  CHECK(http::queryParameter(url, "client_id") == "the id");

  // The registration is reused.
  const std::size_t requests = f.client->requests.size();
  CHECK(connector.startSignIn(instance) == url);
  CHECK(f.client->requests.size() == requests);

  f.client->reply(200, tokenJson);
  f.client->reply(200, accountJson);
  const Connector::SignedIn signedIn = connector.finishSignIn(instance, "  c0de\n");
  CHECK(http::queryParameter("?" + f.client->requests[requests].body, "code") == "c0de");
  CHECK(header(f.client->last(), "Authorization") == "Bearer t0k3n");
  CHECK(signedIn.backend->signedIn());
  CHECK(signedIn.account.acct == "ada");
  CHECK(connector.savedAccount(instance) == "ada");
  CHECK(f.secrets->secrets.at(instance) == "t0k3n");
  CHECK(f.settingsFile().find("t0k3n") == std::string::npos);
}

TEST_CASE("the account is remembered") {
  Fixture f;
  {
    Connector connector = f.makeConnector();
    f.signIn(connector);
  }
  Connector connector = f.makeConnector();
  CHECK(connector.lastInstance() == instance);
  CHECK(connector.savedAccount(instance) == "ada");

  const auto backend = connector.connect(instance);
  CHECK(backend->signedIn());
  f.client->reply(200, accountJson);
  backend->verifyCredentials();
  CHECK(header(f.client->last(), "Authorization") == "Bearer t0k3n");
}

TEST_CASE("a token missing from the keychain means signed out") {
  Fixture f;
  Connector connector = f.makeConnector();
  f.signIn(connector);
  f.secrets->secrets.clear();
  CHECK_FALSE(connector.connect(instance)->signedIn());
}

TEST_CASE("a rejected code") {
  Fixture f;
  Connector connector = f.makeConnector();
  f.client->reply(200, appJson);
  connector.startSignIn(instance);

  f.client->reply(400, R"({"error": "invalid_grant"})");
  const Error error = failure([&] { connector.finishSignIn(instance, "wrong"); });
  CHECK(error.kind == ErrorKind::Unauthorized);
  CHECK_FALSE(connector.savedAccount(instance));
  CHECK(f.secrets->secrets.empty());

  // The instance may have dropped the registration, so it is made again.
  f.client->reply(200, R"({"client_id": "new id", "client_secret": "new secret"})");
  const std::string url = connector.startSignIn(instance);
  CHECK(f.client->last().url == "https://mastodon.example/api/v1/apps");
  CHECK(http::queryParameter(url, "client_id") == "new id");
}

TEST_CASE("finishing a sign-in that was not started") {
  Fixture f;
  Connector connector = f.makeConnector();
  CHECK(failure([&] { connector.finishSignIn(instance, "c0de"); }).kind == ErrorKind::Internal);
  CHECK(f.client->requests.empty());
}

TEST_CASE("the token is not saved if it does not work") {
  Fixture f;
  Connector connector = f.makeConnector();
  f.client->reply(200, appJson);
  connector.startSignIn(instance);
  f.client->reply(200, tokenJson);
  f.client->reply(401, R"({"error": "The access token is invalid"})");
  CHECK(failure([&] { connector.finishSignIn(instance, "c0de"); }).kind == ErrorKind::Unauthorized);
  CHECK(f.secrets->secrets.empty());
  CHECK_FALSE(connector.savedAccount(instance));
}

TEST_CASE("a keychain failure fails the sign-in") {
  Fixture f;
  Connector connector = f.makeConnector();
  f.client->reply(200, appJson);
  connector.startSignIn(instance);
  f.client->reply(200, tokenJson);
  f.client->reply(200, accountJson);
  f.secrets->broken = true;
  CHECK(failure([&] { connector.finishSignIn(instance, "c0de"); }).kind == ErrorKind::Storage);
  CHECK_FALSE(connector.savedAccount(instance));
}

TEST_CASE("signing out") {
  Fixture f;
  Connector connector = f.makeConnector();
  f.signIn(connector);

  f.client->reply(200, "{}");
  CHECK_FALSE(connector.signOut(instance));
  CHECK(f.client->last().url == "https://mastodon.example/oauth/revoke");
  CHECK(http::queryParameter("?" + f.client->last().body, "token") == "t0k3n");
  CHECK_FALSE(connector.savedAccount(instance));
  CHECK(f.secrets->secrets.empty());
  CHECK_FALSE(connector.connect(instance)->signedIn());
  CHECK_FALSE(f.makeConnector().savedAccount(instance));
}

TEST_CASE("signing out of an unreachable instance") {
  Fixture f;
  Connector connector = f.makeConnector();
  f.signIn(connector);

  const std::optional<Error> problem = connector.signOut(instance);
  REQUIRE(problem);
  CHECK(problem->kind == ErrorKind::Network);
  CHECK_FALSE(connector.savedAccount(instance));
  CHECK(f.secrets->secrets.empty());
}

TEST_CASE("a token given on the command line") {
  Fixture f;
  Connector connector = f.makeConnector();
  connector.overrideToken(instance, "from the environment");
  const auto backend = connector.connect(instance);
  CHECK(backend->signedIn());
  CHECK_FALSE(connector.savedAccount(instance));
  CHECK(f.secrets->secrets.empty());
  CHECK_FALSE(connector.connect("other.example")->signedIn());

  f.client->reply(200, accountJson);
  backend->verifyCredentials();
  CHECK(header(f.client->last(), "Authorization") == "Bearer from the environment");
}

TEST_CASE("plain HTTP") {
  Fixture f;
  Connector connector = f.makeConnector();
  connector.allowPlainHttp("localhost:3000");
  f.client->reply(200, appJson);
  CHECK(connector.startSignIn("localhost:3000").starts_with("http://localhost:3000/oauth/authorize?"));
  CHECK(f.client->last().url == "http://localhost:3000/api/v1/apps");
  f.client->reply(200, R"({"domain": "mastodon.example"})");
  connector.connect(instance)->instance();
  CHECK(f.client->last().url.starts_with("https://mastodon.example/"));
}

TEST_CASE("an unwritable settings file does not stop connecting") {
  Fixture f;
  files::writeAtomically(f.dir / "settings.json", "{}");
  std::filesystem::create_directories(f.dir / "settings.json.tmp");
  Connector connector = f.makeConnector();
  CHECK_FALSE(connector.connect(instance)->signedIn());
}

TEST_CASE("shutting down cancels requests") {
  Fixture f;
  f.makeConnector().shutDown();
  CHECK(f.client->stopped);
}
