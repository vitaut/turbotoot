#include "core/secret_store.h"

#include <nlohmann/json.hpp>

#include "core/error.h"
#include "core/files.h"

namespace turbotoot {
namespace {

// Returns the secrets in the file, an empty object if there is no file.
nlohmann::json readSecrets(const std::filesystem::path& path) {
  const std::optional<std::string> contents = files::read(path);
  if (!contents) return nlohmann::json::object();
  nlohmann::json secrets = nlohmann::json::parse(*contents, nullptr, false);
  if (!secrets.is_object()) throw ApiError(ErrorKind::Storage, path.string() + " is damaged");
  return secrets;
}

}  // namespace

std::string FileSecretStore::name() const { return path_.string(); }

std::optional<std::string> FileSecretStore::load(const std::string& key) {
  std::lock_guard lock(mutex_);
  const nlohmann::json secrets = readSecrets(path_);
  const auto it = secrets.find(key);
  if (it == secrets.end() || !it->is_string()) return std::nullopt;
  return it->get<std::string>();
}

void FileSecretStore::save(const std::string& key, const std::string& secret) {
  std::lock_guard lock(mutex_);
  nlohmann::json secrets;
  try {
    secrets = readSecrets(path_);
  } catch (const ApiError&) {
    secrets = nlohmann::json::object();
  }
  secrets[key] = secret;
  files::writeAtomically(path_, secrets.dump(2) + "\n", true);
}

void FileSecretStore::remove(const std::string& key) {
  std::lock_guard lock(mutex_);
  nlohmann::json secrets = readSecrets(path_);
  if (secrets.erase(key) == 0) return;
  files::writeAtomically(path_, secrets.dump(2) + "\n", true);
}

SecretStore& FallbackSecretStore::current() const {
  std::lock_guard lock(mutex_);
  return failedOver_ ? *fallback_ : *primary_;
}

std::string FallbackSecretStore::name() const { return current().name(); }

std::optional<std::string> FallbackSecretStore::load(const std::string& key) {
  if (&current() == primary_.get()) {
    try {
      if (auto secret = primary_->load(key)) return secret;
    } catch (const ApiError&) {
      std::lock_guard lock(mutex_);
      failedOver_ = true;
    }
  }
  // A secret may have been saved while the primary store was unavailable.
  return fallback_->load(key);
}

void FallbackSecretStore::save(const std::string& key, const std::string& secret) {
  if (&current() == primary_.get()) {
    try {
      primary_->save(key, secret);
      try {
        fallback_->remove(key);
      } catch (const ApiError&) {
      }
      return;
    } catch (const ApiError&) {
      std::lock_guard lock(mutex_);
      failedOver_ = true;
    }
  }
  fallback_->save(key, secret);
}

void FallbackSecretStore::remove(const std::string& key) {
  if (&current() == primary_.get()) {
    try {
      primary_->remove(key);
    } catch (const ApiError&) {
      std::lock_guard lock(mutex_);
      failedOver_ = true;
    }
  }
  fallback_->remove(key);
}

}  // namespace turbotoot
