#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace turbotoot::files {

// Returns the contents of the file, or nothing if it does not exist. Throws
// ApiError with ErrorKind::Storage if it exists but cannot be read.
std::optional<std::string> read(const std::filesystem::path& path);

// Replaces the file with `contents` so that readers see either the old or the
// new version, creating the directory if needed. A private file can only be
// read and written by its owner. Throws ApiError with ErrorKind::Storage.
void writeAtomically(const std::filesystem::path& path, std::string_view contents,
                     bool privateFile = false);

}  // namespace turbotoot::files
