#include "core/connector.h"

#include <string_view>

#include "core/api_backend.h"
#include "core/files.h"
#include "core/oauth.h"

namespace turbotoot {
namespace {

constexpr std::string_view appName = "turbotoot";
constexpr std::string_view website = "https://github.com/vitaut/turbotoot";

std::string_view trim(std::string_view text) {
  constexpr std::string_view space = " \t\r\n";
  const auto begin = text.find_first_not_of(space);
  if (begin == std::string_view::npos) return {};
  return text.substr(begin, text.find_last_not_of(space) - begin + 1);
}

Settings loadSettings(const std::filesystem::path& file) {
  try {
    if (const auto contents = files::read(file)) return parseSettings(*contents);
  } catch (const ApiError&) {
  }
  return {};
}

}  // namespace

Connector::Connector(HttpFactory makeClient, std::shared_ptr<SecretStore> secrets,
                     std::filesystem::path settingsFile)
    : makeClient_(std::move(makeClient)),
      client_(makeClient_()),
      secrets_(std::move(secrets)),
      settingsFile_(std::move(settingsFile)),
      settings_(loadSettings(settingsFile_)) {}

void Connector::allowPlainHttp(const std::string& instance) {
  std::lock_guard lock(mutex_);
  plainHttp_.insert(instance);
}

void Connector::overrideToken(const std::string& instance, std::string token) {
  std::lock_guard lock(mutex_);
  tokenOverrides_[instance] = std::move(token);
}

std::string Connector::lastInstance() const {
  std::lock_guard lock(mutex_);
  return settings_.lastInstance;
}

std::optional<std::string> Connector::savedAccount(const std::string& instance) const {
  std::lock_guard lock(mutex_);
  const auto it = settings_.instances.find(instance);
  if (it == settings_.instances.end() || it->second.account.empty()) return std::nullopt;
  return it->second.account;
}

std::string Connector::baseUrl(const std::string& instance) const {
  std::lock_guard lock(mutex_);
  return (plainHttp_.contains(instance) ? "http://" : "https://") + instance;
}

void Connector::saveSettings() {
  files::writeAtomically(settingsFile_, formatSettings(settings_), true);
}

std::shared_ptr<Backend> Connector::connect(const std::string& instance) {
  std::optional<std::string> token;
  {
    std::lock_guard lock(mutex_);
    if (const auto it = tokenOverrides_.find(instance); it != tokenOverrides_.end()) token = it->second;
    settings_.lastInstance = instance;
    try {
      saveSettings();
    } catch (const ApiError&) {
      // Not remembering the instance is no reason to refuse to open it.
    }
  }
  // Outside the lock because a keychain may ask the user for permission.
  if (!token && savedAccount(instance)) token = secrets_->load(instance);
  return std::make_shared<ApiBackend>(makeClient_(), baseUrl(instance), token.value_or(""));
}

std::string Connector::startSignIn(const std::string& instance) {
  const std::string base = baseUrl(instance);
  oauth::AppCredentials app;
  {
    std::lock_guard lock(mutex_);
    const InstanceSettings& saved = settings_.instances[instance];
    app = {saved.clientId, saved.clientSecret};
  }
  if (app.clientId.empty() || app.clientSecret.empty()) {
    app = oauth::registerApp(*client_, base, appName, website);
    std::lock_guard lock(mutex_);
    InstanceSettings& saved = settings_.instances[instance];
    saved.clientId = app.clientId;
    saved.clientSecret = app.clientSecret;
    saveSettings();
  }
  return oauth::authorizationUrl(base, app);
}

Connector::SignedIn Connector::finishSignIn(const std::string& instance, const std::string& code) {
  const std::string base = baseUrl(instance);
  oauth::AppCredentials app;
  {
    std::lock_guard lock(mutex_);
    const InstanceSettings& saved = settings_.instances[instance];
    app = {saved.clientId, saved.clientSecret};
  }
  if (app.clientId.empty()) throw ApiError(ErrorKind::Internal, "signing in has not been started");

  std::string token;
  try {
    token = oauth::requestToken(*client_, base, app, trim(code));
  } catch (const ApiError& error) {
    if (error.error().kind == ErrorKind::Unauthorized) {
      // The instance may have forgotten the registration, so make a new one
      // next time.
      std::lock_guard lock(mutex_);
      InstanceSettings& saved = settings_.instances[instance];
      saved.clientId.clear();
      saved.clientSecret.clear();
      try {
        saveSettings();
      } catch (const ApiError&) {
      }
    }
    throw;
  }

  auto backend = std::make_shared<ApiBackend>(makeClient_(), base, token);
  mastodon::Account account = backend->verifyCredentials();
  secrets_->save(instance, token);
  {
    std::lock_guard lock(mutex_);
    settings_.instances[instance].account = account.acct;
    settings_.lastInstance = instance;
    tokenOverrides_.erase(instance);
    saveSettings();
  }
  return {std::move(backend), std::move(account)};
}

std::optional<Error> Connector::signOut(const std::string& instance) {
  oauth::AppCredentials app;
  {
    std::lock_guard lock(mutex_);
    const InstanceSettings& saved = settings_.instances[instance];
    app = {saved.clientId, saved.clientSecret};
  }
  std::optional<Error> problem;
  if (const std::optional<std::string> token = secrets_->load(instance); token && !app.clientId.empty()) {
    try {
      oauth::revokeToken(*client_, baseUrl(instance), app, *token);
    } catch (const ApiError& error) {
      problem = error.error();
    }
  }
  secrets_->remove(instance);
  std::lock_guard lock(mutex_);
  settings_.instances[instance].account.clear();
  tokenOverrides_.erase(instance);
  saveSettings();
  return problem;
}

}  // namespace turbotoot
