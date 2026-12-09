#include "core/async_runner.hpp"

namespace turbotoot {

AsyncRunner::AsyncRunner(std::function<void()> wakeUp, unsigned threads)
    : wakeUp_(std::move(wakeUp)) {
  workers_.reserve(threads);
  for (unsigned i = 0; i < std::max(threads, 1u); ++i) workers_.emplace_back([this] { run(); });
}

AsyncRunner::~AsyncRunner() { stop(); }

void AsyncRunner::enqueue(std::function<void()> job, Priority priority) {
  {
    std::lock_guard lock(mutex_);
    if (stopping_) return;
    (priority == Priority::Normal ? jobs_ : backgroundJobs_).push_back(std::move(job));
    ++pending_;
  }
  jobAvailable_.notify_one();
}

void AsyncRunner::complete(std::function<void()> completion) {
  {
    std::lock_guard lock(mutex_);
    if (stopping_) return;
    completions_.push_back(std::move(completion));
  }
  if (wakeUp_) wakeUp_();
}

void AsyncRunner::run() {
  for (;;) {
    std::function<void()> job;
    {
      std::unique_lock lock(mutex_);
      jobAvailable_.wait(lock,
                         [this] { return stopping_ || !jobs_.empty() || !backgroundJobs_.empty(); });
      if (stopping_) return;
      auto& queue = jobs_.empty() ? backgroundJobs_ : jobs_;
      job = std::move(queue.front());
      queue.pop_front();
    }
    job();
  }
}

std::size_t AsyncRunner::drainCompletions() {
  std::deque<std::function<void()>> ready;
  {
    std::lock_guard lock(mutex_);
    ready.swap(completions_);
    pending_ -= ready.size();
  }
  for (auto& completion : ready) completion();
  return ready.size();
}

std::size_t AsyncRunner::pending() const {
  std::lock_guard lock(mutex_);
  return pending_;
}

void AsyncRunner::stop() {
  {
    std::lock_guard lock(mutex_);
    stopping_ = true;
    jobs_.clear();
    backgroundJobs_.clear();
    completions_.clear();
    pending_ = 0;
  }
  jobAvailable_.notify_all();
  for (std::thread& worker : workers_)
    if (worker.joinable()) worker.join();
  workers_.clear();
}

}  // namespace turbotoot
