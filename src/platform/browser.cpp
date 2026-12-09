#include "platform/platform.h"

#ifdef _WIN32
#  include <windows.h>
#  include <shellapi.h>
#else
#  include <fcntl.h>
#  include <spawn.h>
#  include <sys/wait.h>

#  include <cstdlib>
#  include <thread>

extern char** environ;
#endif

namespace turbotoot::platform {

#ifdef _WIN32

bool openInBrowser(const std::string& url) {
  const auto result = reinterpret_cast<INT_PTR>(
      ShellExecuteA(nullptr, "open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL));
  return result > 32;
}

#else

bool openInBrowser(const std::string& url) {
  std::string program;
  if (const char* browser = std::getenv("BROWSER"); browser && *browser) {
    program = browser;
  } else {
#  ifdef __APPLE__
    program = "open";
#  else
    program = "xdg-open";
#  endif
  }

  // The browser must not draw over the user interface.
  posix_spawn_file_actions_t actions;
  posix_spawn_file_actions_init(&actions);
  posix_spawn_file_actions_addopen(&actions, 0, "/dev/null", O_RDONLY, 0);
  posix_spawn_file_actions_addopen(&actions, 1, "/dev/null", O_WRONLY, 0);
  posix_spawn_file_actions_addopen(&actions, 2, "/dev/null", O_WRONLY, 0);
  std::string argument = url;
  char* argv[] = {program.data(), argument.data(), nullptr};
  pid_t pid = 0;
  const int result = posix_spawnp(&pid, program.c_str(), &actions, nullptr, argv, environ);
  posix_spawn_file_actions_destroy(&actions);
  if (result != 0) return false;

  std::thread([pid] {
    int status = 0;
    waitpid(pid, &status, 0);
  }).detach();
  return true;
}

#endif

}  // namespace turbotoot::platform
