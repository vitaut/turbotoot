#pragma once

#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <string>

namespace turbotoot {

// Keeps secrets such as access tokens under a key. Implementations are
// thread-safe and throw ApiError with ErrorKind::Storage when they fail.
class SecretStore {
 public:
  virtual ~SecretStore() = default;

  // Where the secrets are kept, for messages, e.g. "the macOS keychain".
  virtual std::string name() const = 0;
  virtual std::optional<std::string> load(const std::string& key) = 0;
  virtual void save(const std::string& key, const std::string& secret) = 0;
  // Does nothing if there is no secret under `key`.
  virtual void remove(const std::string& key) = 0;
};

// Keeps secrets in a JSON file that only its owner can read, for systems
// without a keychain.
class FileSecretStore final : public SecretStore {
 public:
  explicit FileSecretStore(std::filesystem::path path) : path_(std::move(path)) {}

  std::string name() const override;
  std::optional<std::string> load(const std::string& key) override;
  void save(const std::string& key, const std::string& secret) override;
  void remove(const std::string& key) override;

 private:
  const std::filesystem::path path_;
  std::mutex mutex_;
};

// Uses `primary` and switches to `fallback` for good once `primary` fails,
// for keychains that may be missing, such as a Secret Service over SSH.
class FallbackSecretStore final : public SecretStore {
 public:
  FallbackSecretStore(std::shared_ptr<SecretStore> primary, std::shared_ptr<SecretStore> fallback)
      : primary_(std::move(primary)), fallback_(std::move(fallback)) {}

  std::string name() const override;
  std::optional<std::string> load(const std::string& key) override;
  void save(const std::string& key, const std::string& secret) override;
  void remove(const std::string& key) override;

 private:
  SecretStore& current() const;

  std::shared_ptr<SecretStore> primary_;
  std::shared_ptr<SecretStore> fallback_;
  mutable std::mutex mutex_;
  bool failedOver_ = false;
};

}  // namespace turbotoot
