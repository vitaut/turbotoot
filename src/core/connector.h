#pragma once

#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>

#include "core/backend.h"
#include "core/error.h"
#include "core/http.h"
#include "core/model.h"
#include "core/secret_store.h"
#include "core/settings.h"

namespace turbotoot {

// Opens Mastodon instances, signs in and out of them and remembers the
// accounts: the access tokens in a SecretStore and everything else in a
// settings file. Instances are addresses such as "mastodon.social". The
// methods are thread-safe; the ones that talk to a server block and throw
// ApiError.
class Connector {
 public:
  // Makes a new HTTP client. Each backend gets its own because shutting a
  // backend down stops its client.
  using HttpFactory = std::function<std::shared_ptr<http::Client>()>;

  struct SignedIn {
    std::shared_ptr<Backend> backend;
    mastodon::Account account;
  };

  Connector(HttpFactory makeClient, std::shared_ptr<SecretStore> secrets,
            std::filesystem::path settingsFile);

  // Connects to `instance` with HTTP instead of HTTPS, for testing.
  void allowPlainHttp(const std::string& instance);
  // Uses `token` for `instance` instead of the saved one, without saving it.
  void overrideToken(const std::string& instance, std::string token);

  // The instance opened most recently, or "" if none.
  std::string lastInstance() const;
  // The account turbotoot is signed in to on `instance`, if any.
  std::optional<std::string> savedAccount(const std::string& instance) const;
  // Where access tokens are kept, for messages.
  std::string secretStoreName() const { return secrets_->name(); }

  // Returns a backend for `instance`, signed in if there is a token for it.
  std::shared_ptr<Backend> connect(const std::string& instance);

  // Starts signing in to `instance`, registering turbotoot with it if this is
  // the first time. Returns the address of the page where the user approves
  // turbotoot and gets a code for finishSignIn.
  std::string startSignIn(const std::string& instance);
  // Exchanges the code for an access token and saves it.
  SignedIn finishSignIn(const std::string& instance, const std::string& code);
  // Forgets the account on `instance`. Returns the error if the instance could
  // not be asked to invalidate the token; it is forgotten anyway.
  std::optional<Error> signOut(const std::string& instance);

  // Cancels the requests in progress; later ones fail.
  void shutDown() { client_->shutDown(); }

 private:
  std::string baseUrl(const std::string& instance) const;
  // Writes settings_; called with mutex_ held.
  void saveSettings();

  const HttpFactory makeClient_;
  const std::shared_ptr<http::Client> client_;
  const std::shared_ptr<SecretStore> secrets_;
  const std::filesystem::path settingsFile_;

  mutable std::mutex mutex_;
  Settings settings_;
  std::set<std::string, std::less<>> plainHttp_;
  std::map<std::string, std::string, std::less<>> tokenOverrides_;
};

}  // namespace turbotoot
