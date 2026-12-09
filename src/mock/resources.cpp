#include "mock/resources.hpp"

#include <algorithm>
#include <stdexcept>
#include <string>

namespace turbotoot::resources {

std::optional<std::span<const std::uint8_t>> find(std::string_view name) noexcept {
  const auto resources = all();
  const auto it = std::find_if(resources.begin(), resources.end(),
                               [&](const Resource& r) { return r.name == name; });
  if (it == resources.end()) return std::nullopt;
  return it->data;
}

std::string_view text(std::string_view name) {
  const auto data = find(name);
  if (!data) throw std::out_of_range("missing resource " + std::string(name));
  return {reinterpret_cast<const char*>(data->data()), data->size()};
}

}  // namespace turbotoot::resources
