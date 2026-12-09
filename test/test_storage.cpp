#include <doctest.h>

#include <filesystem>

#include "core/error.h"
#include "core/files.h"
#include "core/secret_store.h"
#include "core/settings.h"
#include "fake_http.h"
#include "memory_store.h"
#include "temp_dir.h"

using namespace turbotoot;
using namespace turbotoot::testing;
namespace fs = std::filesystem;

TEST_CASE("files are replaced atomically") {
  TempDir dir;
  const fs::path file = dir / "nested/dir/settings.json";
  CHECK_FALSE(files::read(file));

  files::writeAtomically(file, "one");
  CHECK(files::read(file) == "one");
  files::writeAtomically(file, std::string("two\0three", 9));
  CHECK(files::read(file) == std::string("two\0three", 9));
  CHECK_FALSE(fs::exists(dir / "nested/dir/settings.json.tmp"));
}

TEST_CASE("private files can only be read by their owner") {
  TempDir dir;
  const fs::path file = dir / "secret";
  files::writeAtomically(file, "x", true);
  CHECK(fs::status(file).permissions() == (fs::perms::owner_read | fs::perms::owner_write));
}

TEST_CASE("file errors are storage errors") {
  TempDir dir;
  files::writeAtomically(dir / "file", "x");
  const Error error = failure([&] { files::writeAtomically(dir / "file/inside", "y"); });
  CHECK(error.kind == ErrorKind::Storage);
  CHECK(error.message.find("file/inside") != std::string::npos);
}

TEST_CASE("settings round trip") {
  Settings settings;
  settings.lastInstance = "mastodon.social";
  settings.instances["mastodon.social"] = {"id1", "secret1", "ada"};
  settings.instances["fosstodon.org"] = {"id2", "secret2", ""};

  const Settings parsed = parseSettings(formatSettings(settings));
  CHECK(parsed.lastInstance == "mastodon.social");
  REQUIRE(parsed.instances.size() == 2);
  CHECK(parsed.instances.at("mastodon.social").clientId == "id1");
  CHECK(parsed.instances.at("mastodon.social").clientSecret == "secret1");
  CHECK(parsed.instances.at("mastodon.social").account == "ada");
  CHECK(parsed.instances.at("fosstodon.org").account.empty());
}

TEST_CASE("damaged settings are ignored") {
  CHECK(parseSettings("").lastInstance.empty());
  CHECK(parseSettings("[1, 2]").instances.empty());
  CHECK(parseSettings("{\"last_instance\": ").lastInstance.empty());

  const Settings settings = parseSettings(R"({"last_instance": 42, "future": true,
      "instances": {"a.example": {"client_id": "x", "account": ["ada"]}, "b.example": 7}})");
  CHECK(settings.lastInstance.empty());
  REQUIRE(settings.instances.size() == 1);
  CHECK(settings.instances.at("a.example").clientId == "x");
  CHECK(settings.instances.at("a.example").account.empty());
}

TEST_CASE("the secrets file") {
  TempDir dir;
  const fs::path file = dir / "tokens.json";
  FileSecretStore store(file);
  CHECK(store.name() == file.string());

  CHECK_FALSE(store.load("mastodon.social"));
  store.remove("mastodon.social");
  CHECK_FALSE(fs::exists(file));

  store.save("mastodon.social", "one");
  store.save("fosstodon.org", "two");
  CHECK(fs::status(file).permissions() == (fs::perms::owner_read | fs::perms::owner_write));
  CHECK(FileSecretStore(file).load("mastodon.social") == "one");
  CHECK(store.load("fosstodon.org") == "two");

  store.save("mastodon.social", "three");
  store.remove("fosstodon.org");
  CHECK(store.load("mastodon.social") == "three");
  CHECK_FALSE(store.load("fosstodon.org"));
}

TEST_CASE("a damaged secrets file") {
  TempDir dir;
  const fs::path file = dir / "tokens.json";
  files::writeAtomically(file, "garbage");
  FileSecretStore store(file);
  CHECK(failure([&] { store.load("a"); }).kind == ErrorKind::Storage);
  store.save("a", "fresh");
  CHECK(store.load("a") == "fresh");
}

TEST_CASE("falling back to another secret store") {
  auto primary = std::make_shared<MemoryStore>();
  auto fallback = std::make_shared<MemoryStore>();
  FallbackSecretStore store(primary, fallback);

  store.save("a", "1");
  CHECK(primary->secrets.at("a") == "1");
  CHECK(store.load("a") == "1");

  primary->broken = true;
  CHECK_FALSE(store.load("a"));
  store.save("b", "2");
  CHECK(fallback->secrets.at("b") == "2");
  CHECK(store.name() == "memory");

  // Once the primary store fails, it is not asked again.
  const int calls = primary->calls;
  primary->broken = false;
  CHECK(store.load("b") == "2");
  store.remove("b");
  CHECK(primary->calls == calls);
  CHECK(fallback->secrets.empty());
}

TEST_CASE("secrets saved while the primary store was unavailable are found") {
  auto primary = std::make_shared<MemoryStore>();
  auto fallback = std::make_shared<MemoryStore>();
  fallback->secrets["a"] = "old";
  FallbackSecretStore store(primary, fallback);
  CHECK(store.load("a") == "old");

  store.save("a", "new");
  CHECK(primary->secrets.at("a") == "new");
  CHECK(fallback->secrets.empty());
}
