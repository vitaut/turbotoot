#include "core/files.h"

#include <fstream>
#include <iterator>
#include <system_error>

#include "core/error.h"

namespace turbotoot::files {
namespace {

namespace fs = std::filesystem;

[[noreturn]] void fail(std::string_view what, const fs::path& path, std::error_code error = {}) {
  std::string message = std::string(what) + " " + path.string();
  if (error) message += ": " + error.message();
  throw ApiError(ErrorKind::Storage, message);
}

}  // namespace

std::optional<std::string> read(const fs::path& path) {
  std::error_code error;
  if (!fs::exists(path, error)) {
    if (error) fail("cannot access", path, error);
    return std::nullopt;
  }
  std::ifstream in(path, std::ios::binary);
  std::string contents{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
  if (in.bad() || !in.is_open()) fail("cannot read", path);
  return contents;
}

void writeAtomically(const fs::path& path, std::string_view contents, bool privateFile) {
  std::error_code error;
  if (path.has_parent_path()) {
    fs::create_directories(path.parent_path(), error);
    if (error) fail("cannot create the directory for", path, error);
  }
  fs::path temporary = path;
  temporary += ".tmp";
  {
    std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
    if (!out) fail("cannot write", temporary);
    // Restricted before anything is written.
    if (privateFile) {
      fs::permissions(temporary, fs::perms::owner_read | fs::perms::owner_write,
                      fs::perm_options::replace, error);
      if (error) fail("cannot restrict access to", temporary, error);
    }
    out.write(contents.data(), std::streamsize(contents.size()));
    out.close();
    if (!out) fail("cannot write", temporary);
  }
  fs::rename(temporary, path, error);
  if (error) fail("cannot replace", path, error);
}

}  // namespace turbotoot::files
