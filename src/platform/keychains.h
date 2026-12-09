#pragma once

#include <memory>

#include "core/secret_store.h"

namespace turbotoot::platform {

// The service name under which access tokens are filed, keyed by instance.
inline constexpr const char* secretService = "turbotoot";

#ifdef __APPLE__
std::shared_ptr<SecretStore> makeKeychainStore();
#endif
#ifdef TURBOTOOT_HAVE_LIBSECRET
std::shared_ptr<SecretStore> makeLibsecretStore();
#endif

}  // namespace turbotoot::platform
