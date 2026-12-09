#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

// Files compiled into the binary by turbotoot_embed_resources(), keyed by
// their path relative to the source tree, e.g. "data/mock/home.json".
namespace turbotoot::resources {

struct Resource {
  std::string_view name;
  std::span<const std::uint8_t> data;
};

std::span<const Resource> all() noexcept;

std::optional<std::span<const std::uint8_t>> find(std::string_view name) noexcept;

// Returns a text resource. Throws std::out_of_range if there is none.
std::string_view text(std::string_view name);

}  // namespace turbotoot::resources
