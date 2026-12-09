#include "core/error.h"

#include <fmt/format.h>

namespace turbotoot {

std::string describe(const Error& error) {
  switch (error.kind) {
    case ErrorKind::Network:
      return fmt::format("Network error: {}", error.message);
    case ErrorKind::Http:
      return fmt::format("Server error {}: {}", error.httpStatus, error.message);
    case ErrorKind::RateLimited:
      if (error.retryAfter)
        return fmt::format("Rate limited by the server, try again in {} s", error.retryAfter->count());
      return "Rate limited by the server, try again later";
    case ErrorKind::Unauthorized:
      if (error.message.empty()) return "Not authorized, please sign in again";
      return fmt::format("Not authorized: {}", error.message);
    case ErrorKind::NotFound:
      return fmt::format("Not found: {}", error.message);
    case ErrorKind::Parse:
      return fmt::format("Unexpected response: {}", error.message);
    case ErrorKind::Storage:
      return fmt::format("Storage error: {}", error.message);
    case ErrorKind::Internal:
      return fmt::format("Internal error: {}", error.message);
  }
  return error.message;
}

}  // namespace turbotoot
