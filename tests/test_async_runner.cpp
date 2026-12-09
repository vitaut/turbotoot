#include "core/async_runner.hpp"

#include <doctest.h>

#include <atomic>
#include <chrono>
#include <future>
#include <stdexcept>
#include <string>
#include <thread>

using namespace turbotoot;
using namespace std::chrono_literals;

namespace {

// Drains completions until `done` returns true or a generous timeout expires.
template <typename Predicate>
bool drainUntil(AsyncRunner& runner, Predicate done) {
  const auto deadline = std::chrono::steady_clock::now() + 5s;
  while (!done()) {
    if (std::chrono::steady_clock::now() > deadline) return false;
    runner.drainCompletions();
    std::this_thread::sleep_for(1ms);
  }
  return true;
}

}  // namespace

TEST_CASE("work runs in the background and its result is delivered on drain") {
  AsyncRunner runner;
  const auto caller = std::this_thread::get_id();
  std::thread::id workerThread, doneThread;
  std::optional<int> value;
  runner.submit(
      [&] {
        workerThread = std::this_thread::get_id();
        return 6 * 7;
      },
      [&](Result<int> result) {
        doneThread = std::this_thread::get_id();
        value = result.value();
      });
  REQUIRE(drainUntil(runner, [&] { return value.has_value(); }));
  CHECK(*value == 42);
  CHECK(workerThread != caller);
  CHECK(doneThread == caller);
  CHECK(runner.pending() == 0);
}

TEST_CASE("callbacks only run inside drainCompletions") {
  AsyncRunner runner;
  std::promise<void> finished;
  std::atomic<bool> called = false;
  runner.submit([&] { finished.set_value(); }, [&](Result<std::monostate>) { called = true; });
  finished.get_future().wait();
  std::this_thread::sleep_for(20ms);
  CHECK_FALSE(called);
  CHECK(runner.pending() == 1);
  REQUIRE(drainUntil(runner, [&] { return called.load(); }));
}

TEST_CASE("exceptions become failed results") {
  AsyncRunner runner;
  std::optional<Error> apiError, otherError;
  runner.submit([]() -> int { throw ApiError(ErrorKind::RateLimited, "slow down"); },
                [&](Result<int> r) { apiError = r.error(); });
  runner.submit([]() -> std::string { throw std::runtime_error("boom"); },
                [&](Result<std::string> r) { otherError = r.error(); });
  REQUIRE(drainUntil(runner, [&] { return apiError && otherError; }));
  CHECK(apiError->kind == ErrorKind::RateLimited);
  CHECK(apiError->message == "slow down");
  CHECK(otherError->kind == ErrorKind::Internal);
  CHECK(otherError->message == "boom");
}

TEST_CASE("the wake-up hook fires when a result is ready") {
  std::atomic<int> wakeUps = 0;
  AsyncRunner runner([&] { ++wakeUps; });
  bool done = false;
  runner.submit([] { return 1; }, [&](Result<int>) { done = true; });
  REQUIRE(drainUntil(runner, [&] { return done; }));
  CHECK(wakeUps >= 1);
}

TEST_CASE("normal jobs overtake queued background jobs") {
  AsyncRunner runner({}, 1);
  std::promise<void> release;
  std::shared_future<void> gate = release.get_future().share();
  std::vector<std::string> order;
  runner.submit([gate] { gate.wait(); }, [&](Result<std::monostate>) { order.push_back("blocker"); });
  runner.submit([] {}, [&](Result<std::monostate>) { order.push_back("image"); },
                Priority::Background);
  runner.submit([] {}, [&](Result<std::monostate>) { order.push_back("timeline"); });
  release.set_value();
  REQUIRE(drainUntil(runner, [&] { return order.size() == 3; }));
  CHECK(order == std::vector<std::string>{"blocker", "timeline", "image"});
}

TEST_CASE("stop discards undelivered completions and rejects new work") {
  AsyncRunner runner;
  std::promise<void> finished;
  bool called = false;
  runner.submit([&] { finished.set_value(); }, [&](Result<std::monostate>) { called = true; });
  finished.get_future().wait();
  std::this_thread::sleep_for(20ms);
  runner.stop();
  CHECK(runner.drainCompletions() == 0);
  runner.submit([] {}, [&](Result<std::monostate>) { called = true; });
  CHECK(runner.drainCompletions() == 0);
  CHECK_FALSE(called);
}
