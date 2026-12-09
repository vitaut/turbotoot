#pragma once

#include <chrono>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <variant>

namespace turbotoot {

enum class ErrorKind {
  Network,       // The server could not be reached.
  Http,          // The server answered with an error status.
  RateLimited,   // HTTP 429; see Error::retryAfter.
  Unauthorized,  // HTTP 401/403: the token is missing, invalid or lacks a scope.
  NotFound,      // HTTP 404.
  Parse,         // The response was not the expected JSON.
  Storage,       // Settings or credentials could not be read or saved.
  Internal,      // A bug or an unexpected exception.
};

struct Error {
  ErrorKind kind = ErrorKind::Internal;
  std::string message;
  int httpStatus = 0;
  std::optional<std::chrono::seconds> retryAfter;
};

// Returns a one-line description of `error` suitable for showing to the user.
std::string describe(const Error& error);

// Thrown by backends; converted into a failed Result by AsyncRunner.
class ApiError : public std::runtime_error {
 public:
  explicit ApiError(Error error) : std::runtime_error(error.message), error_(std::move(error)) {}
  ApiError(ErrorKind kind, std::string message)
      : ApiError(Error{kind, std::move(message), 0, std::nullopt}) {}

  const Error& error() const noexcept { return error_; }

 private:
  Error error_;
};

// Either a value or the Error explaining why there is none.
template <typename T>
class Result {
 public:
  Result(T value) : data_(std::in_place_index<0>, std::move(value)) {}
  Result(Error error) : data_(std::in_place_index<1>, std::move(error)) {}

  bool ok() const noexcept { return data_.index() == 0; }
  explicit operator bool() const noexcept { return ok(); }

  T& value() & { return std::get<0>(data_); }
  const T& value() const& { return std::get<0>(data_); }
  T&& value() && { return std::get<0>(std::move(data_)); }

  const Error& error() const { return std::get<1>(data_); }

 private:
  std::variant<T, Error> data_;
};

}  // namespace turbotoot
