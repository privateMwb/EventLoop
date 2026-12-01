/**
 * @file LoopGroup.cpp
 * @brief LoopGroup implementation.
 *
 * Contains construction, start-up with per-loop setup, the thread body, and
 * shutdown.
 */

// ============================================================
// Implementation for EventLoop::LoopGroup.
// ============================================================
//
//  Sections:
//   1. Construction
//   2. Start & Thread Body
//   3. Shutdown
//
// ============================================================

// clang-format off
#include <EventLoop/LoopGroup.h> // LoopGroup — the class this file implements

#include <algorithm>             // std::max — at least one loop
#include <stdexcept>             // std::logic_error — starting twice
#include <utility>               // std::move, std::exchange — handing hooks and failures over
// clang-format on

namespace EventLoop {

// ============================================================
// Section 1 — Construction
// ============================================================

LoopGroup::LoopGroup(std::size_t loops) {
    if (loops == 0) {
        loops = std::max<std::size_t>(1, std::thread::hardware_concurrency());
    }
    loops_.reserve(loops);
    for (std::size_t i = 0; i < loops; ++i) {
        loops_.push_back(std::make_unique<Reactor>());
    }
}

LoopGroup::~LoopGroup() {
    stop();
    for (std::thread& thread : threads_) {
        if (thread.joinable()) {
            thread.join();
        }
    }
}

// ============================================================
// Section 2 — Start & Thread Body
// ============================================================

void LoopGroup::start(Hook setup, Hook teardown) {
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        if (started_) {
            throw std::logic_error("LoopGroup::start: already started");
        }
        started_ = true;
    }
    setup_ = std::move(setup);
    teardown_ = std::move(teardown);

    try {
        threads_.reserve(loops_.size());
        for (std::size_t i = 0; i < loops_.size(); ++i) {
            threads_.emplace_back([this, i] { threadMain(i); });
        }
    } catch (...) {
        // Could not create every thread: unwind the ones that exist. A stop
        // requested before a loop runs makes its run() return immediately, so
        // the threads that did start finish promptly.
        stop();
        for (std::thread& thread : threads_) {
            thread.join();
        }
        throw;
    }

    {
        std::unique_lock<std::mutex> lock(mutex_);
        setupFinished_.wait(lock, [this] { return setupsDone_ == loops_.size(); });
        if (!failure_) {
            return;
        }
    }
    // A setup hook failed: take everything down and report it.
    stop();
    join();
}

void LoopGroup::threadMain(std::size_t index) {
    Reactor& reactor = *loops_[index];

    bool setupOk = true;
    try {
        if (setup_) {
            setup_(reactor, index);
        }
    } catch (...) {
        setupOk = false;
        recordFailure(std::current_exception());
    }
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        ++setupsDone_;
    }
    setupFinished_.notify_all();

    if (setupOk) {
        try {
            reactor.run();
        } catch (...) {
            recordFailure(std::current_exception());
            stop(); // A loop that died should not leave the others serving half a service.
        }
    } else {
        stop();
    }

    // Teardown runs even after a failure, so loop-confined objects are
    // destroyed on their own thread.
    try {
        if (teardown_) {
            teardown_(reactor, index);
        }
    } catch (...) {
        recordFailure(std::current_exception());
    }
}

void LoopGroup::recordFailure(std::exception_ptr failure) noexcept {
    const std::lock_guard<std::mutex> lock(mutex_);
    if (!failure_) {
        failure_ = std::move(failure); // Keep the first; later ones are usually fallout.
    }
}

// ============================================================
// Section 3 — Shutdown
// ============================================================

void LoopGroup::stop() noexcept {
    for (const std::unique_ptr<Reactor>& loop : loops_) {
        loop->stop();
    }
}

void LoopGroup::join() {
    for (std::thread& thread : threads_) {
        if (thread.joinable()) {
            thread.join();
        }
    }
    std::exception_ptr failure;
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        failure = std::exchange(failure_, nullptr);
    }
    if (failure) {
        std::rethrow_exception(failure);
    }
}

} // namespace EventLoop
