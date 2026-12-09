// Access tokens in the Secret Service (GNOME Keyring, KWallet) via libsecret.

#include <libsecret/secret.h>

#include <mutex>
#include <string>

#include "core/error.h"
#include "platform/keychains.h"

namespace turbotoot::platform {
namespace {

const SecretSchema* schema() {
  static const SecretSchema instance = [] {
    SecretSchema result{};
    result.name = "io.github.vitaut.turbotoot";
    result.flags = SECRET_SCHEMA_NONE;
    result.attributes[0] = {"instance", SECRET_SCHEMA_ATTRIBUTE_STRING};
    result.attributes[1] = {"service", SECRET_SCHEMA_ATTRIBUTE_STRING};
    return result;
  }();
  return &instance;
}

void check(GError* error, std::string_view what) {
  if (!error) return;
  std::string message = std::string(what) + ": " + error->message;
  g_error_free(error);
  throw ApiError(ErrorKind::Storage, message);
}

class LibsecretStore final : public SecretStore {
 public:
  std::string name() const override { return "the Secret Service"; }

  std::optional<std::string> load(const std::string& key) override {
    std::lock_guard lock(mutex_);
    GError* error = nullptr;
    gchar* secret = secret_password_lookup_sync(schema(), nullptr, &error, "instance", key.c_str(),
                                                "service", secretService, nullptr);
    check(error, "cannot read from the Secret Service");
    if (!secret) return std::nullopt;
    std::string result = secret;
    secret_password_free(secret);
    return result;
  }

  void save(const std::string& key, const std::string& secret) override {
    std::lock_guard lock(mutex_);
    const std::string label = "turbotoot access token for " + key;
    GError* error = nullptr;
    secret_password_store_sync(schema(), SECRET_COLLECTION_DEFAULT, label.c_str(), secret.c_str(),
                               nullptr, &error, "instance", key.c_str(), "service", secretService,
                               nullptr);
    check(error, "cannot save to the Secret Service");
  }

  void remove(const std::string& key) override {
    std::lock_guard lock(mutex_);
    GError* error = nullptr;
    secret_password_clear_sync(schema(), nullptr, &error, "instance", key.c_str(), "service",
                               secretService, nullptr);
    check(error, "cannot delete from the Secret Service");
  }

 private:
  std::mutex mutex_;
};

}  // namespace

std::shared_ptr<SecretStore> makeLibsecretStore() { return std::make_shared<LibsecretStore>(); }

}  // namespace turbotoot::platform
