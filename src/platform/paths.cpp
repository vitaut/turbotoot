#include <cstdlib>

#include "platform/platform.h"

namespace turbotoot::platform {
namespace {

std::filesystem::path environmentPath(const char* name) {
  const char* value = std::getenv(name);
  return value ? std::filesystem::path(value) : std::filesystem::path();
}

}  // namespace

std::filesystem::path configDirectory() {
#ifdef _WIN32
  std::filesystem::path base = environmentPath("APPDATA");
#else
  std::filesystem::path base = environmentPath("XDG_CONFIG_HOME");
  // The XDG specification says to ignore relative paths.
  if (base.empty() || base.is_relative()) {
    base = environmentPath("HOME");
    if (!base.empty()) base /= ".config";
  }
#endif
  if (base.empty()) base = std::filesystem::current_path();
  return base / "turbotoot";
}

}  // namespace turbotoot::platform
