#pragma once

#include <filesystem>
#include <random>
#include <string>
#include <system_error>

namespace turbotoot::testing {

// A fresh directory that is deleted with everything in it at the end of the
// test.
class TempDir {
 public:
  TempDir() {
    std::random_device random;
    do {
      path_ = std::filesystem::temp_directory_path() / ("turbotoot-test-" + std::to_string(random()));
    } while (!std::filesystem::create_directories(path_));
  }
  ~TempDir() {
    std::error_code ignored;
    std::filesystem::remove_all(path_, ignored);
  }
  TempDir(const TempDir&) = delete;
  TempDir& operator=(const TempDir&) = delete;

  const std::filesystem::path& path() const { return path_; }
  std::filesystem::path operator/(const std::string& name) const { return path_ / name; }

 private:
  std::filesystem::path path_;
};

}  // namespace turbotoot::testing
