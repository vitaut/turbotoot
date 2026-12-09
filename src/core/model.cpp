#include "core/model.hpp"

namespace turbotoot::mastodon {

std::string_view apiName(Visibility visibility) {
  switch (visibility) {
    case Visibility::Public: return "public";
    case Visibility::Unlisted: return "unlisted";
    case Visibility::Private: return "private";
    case Visibility::Direct: return "direct";
  }
  return "public";
}

std::optional<Visibility> parseVisibility(std::string_view text) {
  for (Visibility v : {Visibility::Public, Visibility::Unlisted, Visibility::Private,
                       Visibility::Direct})
    if (apiName(v) == text) return v;
  return std::nullopt;
}

bool olderId(std::string_view a, std::string_view b) noexcept {
  if (a.size() != b.size()) return a.size() < b.size();
  return a < b;
}

}  // namespace turbotoot::mastodon
