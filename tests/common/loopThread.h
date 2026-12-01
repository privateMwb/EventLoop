#pragma once

// Test helpers for code that runs a Reactor on another thread.

// clang-format off
#include <EventLoop/Reactor.h> // Reactor — the loop being run

#include <chrono>              // std::chrono::milliseconds — waits and limits
#include <exception>           // std::exception_ptr — a failure that escaped the loop
#include <thread>              // std::thread, std::this_thread — the loop thread and polling
// clang-format on

/// Polls `predicate` until it is true or `limit` passes. Returns whether it became true.
template <typename Predicate>
bool waitFor(Predicate predicate, std::chrono::milliseconds limit = std::chrono::seconds(5)) {
    const auto deadline = std::chrono::steady_clock::now() + limit;
    while (!predicate()) {
        if (std::chrono::steady_clock::now() >= deadline) {
            return false;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return true;
}

/// Runs the reactor's loop on its own thread for the object's lifetime.
/// The loop waits at most 2 s per iteration, so even a broken wakeup makes a
/// test fail by timing instead of hanging.
class LoopThread {
  public:
    explicit LoopThread(EventLoop::Reactor& reactor) : reactor_(reactor) {
        thread_ = std::thread([this] {
            try {
                reactor_.run(2000);
            } catch (...) {
                failure_ = std::current_exception();
            }
        });
        // The loop is "running" once another thread is recorded as its owner.
        waitFor([this] { return !reactor_.onLoopThread(); });
    }

    ~LoopThread() {
        stop();
    }

    LoopThread(const LoopThread&) = delete;
    LoopThread& operator=(const LoopThread&) = delete;

    /// Stops the loop and joins its thread. Safe to call more than once.
    void stop() {
        if (thread_.joinable()) {
            reactor_.stop();
            thread_.join();
        }
    }

    /// An exception that escaped the loop, if any. Valid after stop().
    [[nodiscard]] std::exception_ptr failure() const {
        return failure_;
    }

  private:
    EventLoop::Reactor& reactor_;
    std::thread thread_;
    std::exception_ptr failure_;
};
