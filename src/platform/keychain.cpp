// Access tokens in the macOS keychain, as generic passwords, kept through
// Apple's security tool. Keychain items trust the program that created them,
// which macOS recognizes by its code signature. Builds of turbotoot are only
// ad hoc signed, so every rebuild would be a stranger asking for the keychain
// password; the security tool stays the same.

#include <fcntl.h>
#include <poll.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "core/error.h"
#include "platform/keychains.h"

extern char** environ;

namespace turbotoot::platform {
namespace {

constexpr const char* securityTool = "/usr/bin/security";
// The security tool's exit status when there is no such item.
constexpr int itemNotFound = 44;

class FileDescriptor {
 public:
  FileDescriptor() = default;
  FileDescriptor(const FileDescriptor&) = delete;
  FileDescriptor& operator=(const FileDescriptor&) = delete;
  ~FileDescriptor() { reset(); }

  int get() const { return fd_; }
  void reset(int fd = -1) {
    if (fd_ >= 0) close(fd_);
    fd_ = fd;
  }

 private:
  int fd_ = -1;
};

struct Pipe {
  FileDescriptor read;
  FileDescriptor write;
};

[[noreturn]] void failToRun(int error) {
  throw ApiError(ErrorKind::Storage, std::string("cannot run ") + securityTool + ": " + std::strerror(error));
}

void makePipe(Pipe& pipe) {
  int fds[2];
  if (::pipe(fds) != 0) failToRun(errno);
  pipe.read.reset(fds[0]);
  pipe.write.reset(fds[1]);
}

struct Result {
  int status = -1;  // The exit status, or -1 if the tool did not exit normally.
  std::string output;
  std::string errors;
};

// Runs the security tool with `arguments` and `input` on its standard input,
// which keeps secrets out of the process list.
Result runSecurity(const std::vector<std::string>& arguments, const std::string& input = {}) {
  Pipe in, out, err;
  makePipe(in);
  makePipe(out);
  makePipe(err);

  posix_spawn_file_actions_t actions;
  posix_spawn_file_actions_init(&actions);
  posix_spawn_file_actions_adddup2(&actions, in.read.get(), 0);
  posix_spawn_file_actions_adddup2(&actions, out.write.get(), 1);
  posix_spawn_file_actions_adddup2(&actions, err.write.get(), 2);
  posix_spawnattr_t attributes;
  posix_spawnattr_init(&attributes);
  // Other descriptors, such as pipes of other threads, stay out of the child.
  posix_spawnattr_setflags(&attributes, POSIX_SPAWN_CLOEXEC_DEFAULT);

  std::vector<std::string> words{"security"};
  words.insert(words.end(), arguments.begin(), arguments.end());
  std::vector<char*> argv;
  for (std::string& word : words) argv.push_back(word.data());
  argv.push_back(nullptr);
  pid_t pid = 0;
  const int spawned = posix_spawn(&pid, securityTool, &actions, &attributes, argv.data(), environ);
  posix_spawn_file_actions_destroy(&actions);
  posix_spawnattr_destroy(&attributes);
  if (spawned != 0) failToRun(spawned);
  in.read.reset();
  out.write.reset();
  err.write.reset();

  // The input is far smaller than a pipe's buffer, so writing it all before
  // reading cannot deadlock.
  fcntl(in.write.get(), F_SETNOSIGPIPE, 1);
  for (std::size_t written = 0; written < input.size();) {
    const ssize_t n = write(in.write.get(), input.data() + written, input.size() - written);
    if (n < 0 && errno == EINTR) continue;
    if (n <= 0) break;
    written += std::size_t(n);
  }
  in.write.reset();

  Result result;
  std::array<pollfd, 2> fds{{{out.read.get(), POLLIN, 0}, {err.read.get(), POLLIN, 0}}};
  std::array<std::string*, 2> sinks{&result.output, &result.errors};
  for (int open = 2; open > 0;) {
    if (poll(fds.data(), fds.size(), -1) < 0) {
      if (errno == EINTR) continue;
      break;
    }
    for (std::size_t i = 0; i < fds.size(); ++i) {
      if (fds[i].fd < 0 || fds[i].revents == 0) continue;
      char buffer[4096];
      const ssize_t n = read(fds[i].fd, buffer, sizeof(buffer));
      if (n > 0) {
        sinks[i]->append(buffer, std::size_t(n));
      } else if (n == 0 || errno != EINTR) {
        fds[i].fd = -1;
        --open;
      }
    }
  }

  int status = 0;
  while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
  if (WIFEXITED(status)) result.status = WEXITSTATUS(status);
  return result;
}

[[noreturn]] void fail(std::string_view what, const Result& result) {
  std::string reason = result.errors;
  while (!reason.empty() && (reason.back() == '\n' || reason.back() == ' ')) reason.pop_back();
  if (const auto newline = reason.rfind('\n'); newline != std::string::npos) reason.erase(0, newline + 1);
  if (reason.empty()) reason = "the security tool failed with status " + std::to_string(result.status);
  throw ApiError(ErrorKind::Storage, std::string(what) + ": " + reason);
}

// Quotes a word for the security tool's interactive mode, which has no
// escapes. Instance addresses and access tokens never need them.
std::string quote(const std::string& word) {
  for (const char c : word) {
    if (c == '"' || c == '\\' || static_cast<unsigned char>(c) < ' ' || c == '\x7F')
      throw ApiError(ErrorKind::Storage, "cannot save to the keychain: unexpected character");
  }
  return '"' + word + '"';
}

class KeychainStore final : public SecretStore {
 public:
  std::string name() const override { return "the macOS keychain"; }

  std::optional<std::string> load(const std::string& key) override {
    const Result result = runSecurity({"find-generic-password", "-s", secretService, "-a", key, "-w"});
    if (result.status == itemNotFound) return std::nullopt;
    if (result.status != 0) fail("cannot read from the keychain", result);
    std::string secret = result.output;
    if (!secret.empty() && secret.back() == '\n') secret.pop_back();
    return secret;
  }

  void save(const std::string& key, const std::string& secret) override {
    const std::string command = "add-generic-password -U -s " + quote(secretService) + " -a " + quote(key) +
                                " -l " + quote("turbotoot access token for " + key) + " -w " + quote(secret) +
                                "\n";
    const Result result = runSecurity({"-i"}, command);
    if (result.status != 0) fail("cannot save to the keychain", result);
  }

  void remove(const std::string& key) override {
    const Result result = runSecurity({"delete-generic-password", "-s", secretService, "-a", key});
    if (result.status != 0 && result.status != itemNotFound) fail("cannot delete from the keychain", result);
  }
};

}  // namespace

std::shared_ptr<SecretStore> makeKeychainStore() { return std::make_shared<KeychainStore>(); }

}  // namespace turbotoot::platform
