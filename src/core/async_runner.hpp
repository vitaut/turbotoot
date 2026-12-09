#pragma once

#include <condition_variable>
#include <cstddef>
#include <deque>
#include <exception>
#include <functional>
#include <mutex>
#include <optional>
#include <thread>
#include <type_traits>
#include <variant>
#include <vector>

#include "core/error.hpp"

namespace turbotoot {

enum class Priority {
  Normal,      // API requests the user is waiting for.
  Background,  // Image downloads; only run when no Normal job is queued.
};

// Runs blocking work such as network requests on background threads and hands
// the results back to the thread that calls drainCompletions(), which is the
// UI thread. Exceptions thrown by the work become failed Results.
//
// stop() (also called by the destructor) joins the workers and discards
// completions that have not been drained, so a completion callback never runs
// after its runner has been stopped.
class AsyncRunner {
 public:
  // `wakeUp` is called from a worker thread whenever a completion is ready so
  // that the UI thread can stop waiting for input and drain it.
  explicit AsyncRunner(std::function<void()> wakeUp = {}, unsigned threads = 4);
  ~AsyncRunner();

  AsyncRunner(const AsyncRunner&) = delete;
  AsyncRunner& operator=(const AsyncRunner&) = delete;

  // Calls `work()` on a worker thread and later `done(Result<T>)` from
  // drainCompletions(), where T is the type `work` returns (std::monostate if
  // it returns void).
  template <typename Work, typename Done>
  void submit(Work work, Done done, Priority priority = Priority::Normal);

  // Runs the callbacks of finished work on the calling thread and returns how
  // many there were.
  std::size_t drainCompletions();

  // Returns the number of submitted jobs whose callbacks have not run yet.
  std::size_t pending() const;

  void stop();

 private:
  void enqueue(std::function<void()> job, Priority priority);
  void complete(std::function<void()> completion);
  void run();

  std::function<void()> wakeUp_;
  mutable std::mutex mutex_;
  std::condition_variable jobAvailable_;
  std::deque<std::function<void()>> jobs_;
  std::deque<std::function<void()>> backgroundJobs_;
  std::deque<std::function<void()>> completions_;
  std::size_t pending_ = 0;
  bool stopping_ = false;
  std::vector<std::thread> workers_;
};

template <typename Work, typename Done>
void AsyncRunner::submit(Work work, Done done, Priority priority) {
  using Returned = std::invoke_result_t<Work&>;
  using Value = std::conditional_t<std::is_void_v<Returned>, std::monostate, Returned>;
  enqueue(
      [this, work = std::move(work), done = std::move(done)]() mutable {
        std::optional<Result<Value>> result;
        try {
          if constexpr (std::is_void_v<Returned>) {
            work();
            result.emplace(std::monostate{});
          } else {
            result.emplace(work());
          }
        } catch (const ApiError& e) {
          result.emplace(e.error());
        } catch (const std::exception& e) {
          result.emplace(Error{ErrorKind::Internal, e.what(), 0, std::nullopt});
        } catch (...) {
          result.emplace(Error{ErrorKind::Internal, "unknown exception", 0, std::nullopt});
        }
        complete([done = std::move(done), result = std::move(*result)]() mutable {
          done(std::move(result));
        });
      },
      priority);
}

}  // namespace turbotoot
