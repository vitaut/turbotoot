#pragma once

#include <map>
#include <optional>
#include <string>

#include "core/error.h"
#include "core/secret_store.h"

namespace turbotoot::testing {

// Remembers secrets in memory, or fails every call when broken.
class MemoryStore : public SecretStore {
 public:
  std::string name() const override { return "memory"; }
  std::optional<std::string> load(const std::string& key) override {
    checkWorking();
    const auto it = secrets.find(key);
    return it == secrets.end() ? std::nullopt : std::optional(it->second);
  }
  void save(const std::string& key, const std::string& secret) override {
    checkWorking();
    secrets[key] = secret;
  }
  void remove(const std::string& key) override {
    checkWorking();
    secrets.erase(key);
  }

  std::map<std::string, std::string> secrets;
  bool broken = false;
  int calls = 0;

 private:
  void checkWorking() {
    ++calls;
    if (broken) throw ApiError(ErrorKind::Storage, "the keychain is locked");
  }
};

}  // namespace turbotoot::testing
