// Access tokens in the macOS keychain, as generic passwords.

#include <CoreFoundation/CoreFoundation.h>
// Not Security/Security.h, which GCC cannot parse.
#include <Security/SecItem.h>

#include <memory>
#include <string>
#include <type_traits>

#include "core/error.h"
#include "platform/keychains.h"

namespace turbotoot::platform {
namespace {

struct Releaser {
  void operator()(CFTypeRef ref) const {
    if (ref) CFRelease(ref);
  }
};
template <typename Ref>
using Owned = std::unique_ptr<std::remove_pointer_t<Ref>, Releaser>;

Owned<CFStringRef> makeString(const std::string& text) {
  return Owned<CFStringRef>(CFStringCreateWithBytes(nullptr, reinterpret_cast<const UInt8*>(text.data()),
                                                    CFIndex(text.size()), kCFStringEncodingUTF8, false));
}

Owned<CFDataRef> makeData(const std::string& bytes) {
  return Owned<CFDataRef>(
      CFDataCreate(nullptr, reinterpret_cast<const UInt8*>(bytes.data()), CFIndex(bytes.size())));
}

std::string toString(CFStringRef text) {
  const CFIndex length = CFStringGetLength(text);
  std::string result(std::size_t(CFStringGetMaximumSizeForEncoding(length, kCFStringEncodingUTF8)) + 1, '\0');
  if (!CFStringGetCString(text, result.data(), CFIndex(result.size()), kCFStringEncodingUTF8)) return {};
  result.resize(std::char_traits<char>::length(result.c_str()));
  return result;
}

[[noreturn]] void fail(std::string_view what, OSStatus status) {
  std::string message = std::string(what) + ": ";
  if (const Owned<CFStringRef> text(SecCopyErrorMessageString(status, nullptr)); text)
    message += toString(text.get());
  else
    message += "error " + std::to_string(status);
  throw ApiError(ErrorKind::Storage, message);
}

class KeychainStore final : public SecretStore {
 public:
  std::string name() const override { return "the macOS keychain"; }

  std::optional<std::string> load(const std::string& key) override {
    const auto query = makeQuery(key);
    CFDictionarySetValue(query.get(), kSecReturnData, kCFBooleanTrue);
    CFDictionarySetValue(query.get(), kSecMatchLimit, kSecMatchLimitOne);
    CFTypeRef result = nullptr;
    const OSStatus status = SecItemCopyMatching(query.get(), &result);
    const Owned<CFTypeRef> owned(result);
    if (status == errSecItemNotFound) return std::nullopt;
    if (status != errSecSuccess) fail("cannot read from the keychain", status);
    if (!result || CFGetTypeID(result) != CFDataGetTypeID()) return std::nullopt;
    const auto data = static_cast<CFDataRef>(result);
    return std::string(reinterpret_cast<const char*>(CFDataGetBytePtr(data)),
                       std::size_t(CFDataGetLength(data)));
  }

  void save(const std::string& key, const std::string& secret) override {
    const auto query = makeQuery(key);
    const Owned<CFDataRef> data = makeData(secret);
    const Owned<CFMutableDictionaryRef> changes(CFDictionaryCreateMutable(
        nullptr, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks));
    CFDictionarySetValue(changes.get(), kSecValueData, data.get());
    OSStatus status = SecItemUpdate(query.get(), changes.get());
    if (status == errSecItemNotFound) {
      const Owned<CFStringRef> label = makeString("turbotoot access token for " + key);
      CFDictionarySetValue(query.get(), kSecValueData, data.get());
      CFDictionarySetValue(query.get(), kSecAttrLabel, label.get());
      status = SecItemAdd(query.get(), nullptr);
    }
    if (status != errSecSuccess) fail("cannot save to the keychain", status);
  }

  void remove(const std::string& key) override {
    const OSStatus status = SecItemDelete(makeQuery(key).get());
    if (status != errSecSuccess && status != errSecItemNotFound)
      fail("cannot delete from the keychain", status);
  }

 private:
  static Owned<CFMutableDictionaryRef> makeQuery(const std::string& key) {
    Owned<CFMutableDictionaryRef> query(CFDictionaryCreateMutable(
        nullptr, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks));
    const Owned<CFStringRef> service = makeString(secretService);
    const Owned<CFStringRef> account = makeString(key);
    CFDictionarySetValue(query.get(), kSecClass, kSecClassGenericPassword);
    CFDictionarySetValue(query.get(), kSecAttrService, service.get());
    CFDictionarySetValue(query.get(), kSecAttrAccount, account.get());
    return query;
  }
};

}  // namespace

std::shared_ptr<SecretStore> makeKeychainStore() { return std::make_shared<KeychainStore>(); }

}  // namespace turbotoot::platform
