/**
 * @file            Offload.h
 *
 * @date            2026-11-25
 *
 * @version         1.0.0
 *
 * @copyright       Copyright (c) 2026 privateMwb
 *                  All rights reserved.
 *                  https://github.com/privateMwb/EventLoop
 *
 * @attention       This source is released under the MIT license
 *                  SPDX-License-Identifier: MIT
 *                  <http://opensource.org/licenses/MIT>
 */

#pragma once

// clang-format off
#include <EventLoop/Reactor.h>        // Reactor — where the coroutine resumes

#include <ThreadPoolPro/ThreadPool.h> // ThreadPoolPro::ThreadPool — runs the blocking work

#include <coroutine>                  // std::coroutine_handle — the awaiting coroutine
#include <exception>                  // std::exception_ptr, std::current_exception — carrying failures back
#include <memory>                     // std::shared_ptr, std::make_shared — state shared with the pool thread
#include <optional>                   // std::optional — result storage
#include <stdexcept>                  // std::logic_error — wrong-thread misuse
#include <type_traits>                // std::invoke_result_t, std::decay_t — result type
#include <utility>                    // std::move, std::forward — handing the callable over
// clang-format on

namespace EventLoop {

namespace detail {

/// Where the pool thread leaves the outcome for the loop thread to collect.
template <typename T> struct OffloadOutcome {
    std::optional<T> value;
    std::exception_ptr error;
};

template <> struct OffloadOutcome<void> {
    std::exception_ptr error;
};

/**
 * @brief State shared between the awaiting coroutine (loop thread) and the
 * pool thread running the work.
 *
 * @details It is shared, not owned by the awaitable, because the two sides
 * can finish in either order: the coroutine may be cancelled while the pool
 * thread is still running, and the pool thread must never write into a dead
 * coroutine frame. The pool thread touches only this object; `cancelled` is
 * read and written on the loop thread alone.
 */
template <typename F, typename T = std::invoke_result_t<F&>>
struct OffloadState : OffloadOutcome<T> {
    OffloadState(Reactor& loop, F&& callable) : reactor(loop), function(std::move(callable)) {}

    Reactor& reactor;                 ///< The loop to hand the result back to.
    F function;                       ///< The blocking work.
    std::coroutine_handle<> handle{}; ///< The coroutine to resume. Loop thread only.
    bool cancelled = false;           ///< The awaiting coroutine was destroyed. Loop thread only.

    /// Pool thread: runs the work and posts the completion to the loop.
    static void execute(const std::shared_ptr<OffloadState>& self) noexcept {
        try {
            if constexpr (std::is_void_v<T>) {
                self->function();
            } else {
                self->value.emplace(self->function());
            }
        } catch (...) {
            self->error = std::current_exception();
        }
        // If this cannot be posted (out of memory) the coroutine could never be
        // resumed, so this deliberately terminates instead of hanging it forever.
        self->reactor.post([state = self] { state->complete(); });
    }

    /// Loop thread: resumes the coroutine unless it was cancelled meanwhile.
    void complete() {
        if (!cancelled) {
            handle.resume();
        }
    }
};

} // namespace detail

/**
 * @brief Awaitable that runs a callable on a ThreadPoolPro pool and resumes
 * the awaiting coroutine on its own loop thread with the result.
 *
 * @details This is how a handler uses blocking work (a database save, a hash,
 * a slow parse) without freezing every connection on its loop: the loop
 * thread suspends the coroutine and goes back to serving others, a pool
 * thread blocks instead, and the result comes back through `Reactor::post()`.
 *
 * Created by offload(). Not copyable or movable.
 *
 * **Cancellation does not stop the work.** If the awaiting coroutine is
 * destroyed (a `withTimeout()` fired, its Task was cancelled), the callable
 * keeps running to completion on the pool and its result is discarded. It
 * keeps occupying a pool thread until then. A blocking call cannot be
 * interrupted from here.
 *
 * **The callable must own everything it uses.** Capture by value or through
 * `shared_ptr`. A reference into the awaiting coroutine's frame dangles the
 * moment that coroutine is cancelled, while the pool thread is still using it
 * (docs/Threading.md; demonstrated by tests/misuse/offload_dangling_capture.cpp).
 *
 * **Ordering at shutdown.** The reactor must outlive the work: drain or
 * shut down the pool before destroying the reactors.
 */
template <typename F> class OffloadOp {
  public:
    using Result = std::invoke_result_t<F&>;

    OffloadOp(Reactor& reactor, ThreadPoolPro::ThreadPool& pool, F function)
        : pool_(pool), state_(std::make_shared<State>(reactor, std::move(function))) {}

    OffloadOp(const OffloadOp&) = delete;
    OffloadOp& operator=(const OffloadOp&) = delete;

    /// Marks the work as no longer awaited, so a late completion is dropped.
    ~OffloadOp() {
        state_->cancelled = true;
    }

    [[nodiscard]] bool await_ready() const noexcept {
        return false;
    }

    /// Hands the work to the pool.
    /// @throws std::logic_error if awaited from a thread other than the reactor's loop thread.
    /// @throws std::runtime_error if the pool is shutting down (thrown at the `co_await`).
    void await_suspend(std::coroutine_handle<> handle) {
        if (!state_->reactor.onLoopThread()) {
            throw std::logic_error("offload: awaited from a thread other than its loop's");
        }
        state_->handle = handle;
        pool_.detach([state = state_] { State::execute(state); });
        // From here the work may finish at any moment on another thread; this
        // object is only touched again on the loop thread.
    }

    /// The callable's result, or its exception rethrown.
    [[nodiscard]] Result await_resume() {
        if (state_->error) {
            std::rethrow_exception(state_->error);
        }
        if constexpr (!std::is_void_v<Result>) {
            return std::move(*state_->value);
        }
    }

  private:
    using State = detail::OffloadState<F>;

    ThreadPoolPro::ThreadPool& pool_; ///< Where the work runs.
    std::shared_ptr<State> state_;    ///< Shared with the pool thread.
};

/**
 * @brief Runs `function` on `pool` and returns the result on the loop thread.
 *
 * ```cpp
 * auto digest = co_await offload(reactor, pool, [data] { return slowHash(data); });
 * ```
 *
 * @param reactor The loop the awaiting coroutine runs on. Must be the
 * calling thread's loop.
 * @param pool Runs the callable. Must outlive the work.
 * @param function A no-argument callable. Taken by value and owned by the
 * operation. See OffloadOp for the ownership and cancellation rules.
 */
template <typename F>
[[nodiscard]] auto offload(Reactor& reactor, ThreadPoolPro::ThreadPool& pool, F&& function) {
    return OffloadOp<std::decay_t<F>>(reactor, pool, std::forward<F>(function));
}

} // namespace EventLoop
