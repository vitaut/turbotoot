#include "core/settings.h"

#include <nlohmann/json.hpp>

namespace turbotoot {
namespace {

std::string stringAt(const nlohmann::json& object, const char* key) {
  const auto it = object.find(key);
  return it != object.end() && it->is_string() ? it->get<std::string>() : std::string();
}

}  // namespace

Settings parseSettings(std::string_view json) {
  Settings settings;
  const nlohmann::json document = nlohmann::json::parse(json, nullptr, false);
  if (!document.is_object()) return settings;
  settings.lastInstance = stringAt(document, "last_instance");
  const auto instances = document.find("instances");
  if (instances == document.end() || !instances->is_object()) return settings;
  for (const auto& [name, value] : instances->items()) {
    if (!value.is_object()) continue;
    settings.instances[name] = {stringAt(value, "client_id"), stringAt(value, "client_secret"),
                                stringAt(value, "account")};
  }
  return settings;
}

std::string formatSettings(const Settings& settings) {
  nlohmann::json instances = nlohmann::json::object();
  for (const auto& [name, instance] : settings.instances) {
    nlohmann::json value = nlohmann::json::object();
    if (!instance.clientId.empty()) value["client_id"] = instance.clientId;
    if (!instance.clientSecret.empty()) value["client_secret"] = instance.clientSecret;
    if (!instance.account.empty()) value["account"] = instance.account;
    instances[name] = std::move(value);
  }
  nlohmann::json document = nlohmann::json::object();
  if (!settings.lastInstance.empty()) document["last_instance"] = settings.lastInstance;
  document["instances"] = std::move(instances);
  return document.dump(2) + "\n";
}

}  // namespace turbotoot
