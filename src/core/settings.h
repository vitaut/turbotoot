#pragma once

#include <map>
#include <string>
#include <string_view>

namespace turbotoot {

// What turbotoot remembers about an instance. The access token is kept
// separately in a SecretStore.
struct InstanceSettings {
  // The credentials from registering turbotoot with the instance.
  std::string clientId;
  std::string clientSecret;
  // The signed-in account, e.g. "gargron", or empty if signed out.
  std::string account;
};

struct Settings {
  // The instance to open on start, e.g. "mastodon.social".
  std::string lastInstance;
  std::map<std::string, InstanceSettings, std::less<>> instances;
};

// Reads settings saved by formatSettings, ignoring anything it does not know.
// Returns default settings if `json` is not a JSON object.
Settings parseSettings(std::string_view json);
std::string formatSettings(const Settings& settings);

}  // namespace turbotoot
