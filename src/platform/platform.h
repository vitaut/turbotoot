#pragma once

#include <filesystem>
#include <memory>
#include <string>

#include "core/secret_store.h"

namespace turbotoot::platform {

// The directory for turbotoot's settings: $XDG_CONFIG_HOME/turbotoot or
// ~/.config/turbotoot, %APPDATA%\turbotoot on Windows.
std::filesystem::path configDirectory();

// The system keychain: the macOS keychain, the Secret Service on Linux if
// turbotoot is built with libsecret. Elsewhere, and where the Secret Service
// is not running, a private file named `fallbackFile`.
std::shared_ptr<SecretStore> systemSecretStore(const std::filesystem::path& fallbackFile);

// Opens `url` in the web browser without waiting for it: the program named by
// $BROWSER if set, the system's default browser otherwise. Returns false if
// the browser could not be started.
bool openInBrowser(const std::string& url);

}  // namespace turbotoot::platform
