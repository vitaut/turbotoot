#include "platform/keychains.h"
#include "platform/platform.h"

namespace turbotoot::platform {

std::shared_ptr<SecretStore> systemSecretStore(const std::filesystem::path& fallbackFile) {
#if defined(__APPLE__)
  static_cast<void>(fallbackFile);
  return makeKeychainStore();
#elif defined(TURBOTOOT_HAVE_LIBSECRET)
  return std::make_shared<FallbackSecretStore>(makeLibsecretStore(),
                                               std::make_shared<FileSecretStore>(fallbackFile));
#else
  return std::make_shared<FileSecretStore>(fallbackFile);
#endif
}

}  // namespace turbotoot::platform
