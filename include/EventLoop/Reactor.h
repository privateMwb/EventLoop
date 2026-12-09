/**
 * @file            Reactor.h
 *
 * @date            2026-11-23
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
#include <EventLoop/Event.h>              // Event — interest and readiness flags
#include <EventLoop/Fd.h>                 // UniqueFd — owns the epoll descriptor
#include <EventLoop/detail/TimerHeap.h>   // TimerHeap, TimerId, TimerClock — the timer queue

#include <FunctionPro/MoveOnlyFunction.h> // MoveOnlyFunction — type-erased, move-only callback

#include <atomic>                         // std::atomic — cross-thread flags and the loop-thread id
#include <chrono>                         // std::chrono::steady_clock — timer time base
#include <cstddef>                        // std::size_t — event counts
#include <deque>                          // std::deque — queues of deferred and posted callbacks
#include <memory>                         // std::shared_ptr — keeps a running callback alive
#include <mutex>                          // std::mutex — guards the posted queue
#include <thread>                         // std::thread::id — which thread runs the loop
#include <unordered_map>                  // std::unordered_map — fd to registration
// clang-format on

namespace EventLoop {

using namespace FunctionPro;

/**
 * @brief Single-threaded `epoll` reactor: register a descriptor, wait for
 * readiness, dispatch a callback, remove it.
 *
 * @details
 * **Threading.** A Reactor belongs to the one thread that runs it. Exactly
 * two members are safe to call from any other thread: `post()`, which hands
 * the loop a callback to run, and `stop()`. Everything else (registering
 * descriptors, timers, `defer()`, and so on) must happen on the loop thread.
 * That is enforced while the loop is running: calling one of them from
 * another thread throws `std::logic_error` (or aborts, from a `noexcept`
 * function). Before `run()` starts and after it ends, setup and teardown may
 * use the reactor from whichever thread is doing them. See docs/Threading.md.
 *
 * **Level- vs edge-triggered.** Registrations are level-triggered by
 * default: while the descriptor stays ready the callback keeps firing, so a
 * handler that reads only part of the data is called again rather than
 * stalling. Add `Event::Edge` to the interest to opt in to edge-triggered
 * delivery, where the callback fires once per readiness change and must
 * drain the descriptor to `EAGAIN` itself. Edge mode costs fewer wakeups
 * but makes an unread descriptor silent forever, which is why it is opt-in.
 *
 * **Callbacks may mutate the reactor.** A callback can `remove()` its own
 * descriptor or any other, `add()` new ones, and `modify()` interest. A
 * removed descriptor never receives a late event, even from the batch
 * currently being dispatched, and a descriptor number that is closed and
 * reused inside one batch is not confused with its predecessor.
 *
 * **Timers.** `at()`/`after()` schedule a callback for a point in time and
 * return a handle for `cancelTimer()`. They run on the loop thread after the
 * events of a wait have been dispatched, so when an I/O completion and a
 * timeout fall in the same iteration the completion is processed first and
 * can cancel the timer. Timers use a binary heap, chosen over a timing
 * wheel by benchmark (docs/Timers.md). Resolution is the 1 ms of the epoll
 * timeout: a timer never fires early and may fire about a millisecond late.
 * The clock can be replaced (see the constructor) so tests control time.
 *
 * **Not re-entrant.** `runOnce()` must not be called from inside a callback,
 * timer or coroutine run by the same reactor. Cancellation relies on this:
 * a timer callback that destroys a suspended coroutine is only safe because
 * no coroutine can be executing at that moment.
 *
 * **Posted work.** `post()` is the thread-safe way in. It queues a callback
 * and wakes the loop (through an `eventfd`) if it is blocked in `epoll_wait`;
 * the callback then runs on the loop thread, after that iteration's I/O and
 * timers. A callback posted from inside a posted callback runs in the next
 * iteration.
 *
 * **Stalls.** Nothing in a reactor can stop a handler that blocks: every
 * connection on that loop freezes while it does. `setStallHandler()` turns on
 * a check that reports any callback that ran longer than a threshold, so a
 * blocking call in a handler is found instead of guessed at. The fix is to
 * `offload()` it (Offload.h).
 *
 * **Deferred work.** `defer()` queues a callback to run later on the loop
 * thread, after the events of the current wait have been dispatched. It is
 * how code yields to the rest of the loop without waiting for I/O, for
 * example a coroutine that has used up its fair share of immediate results.
 *
 * **Exceptions.** An exception thrown by a callback propagates out of
 * `runOnce()`/`run()`; the reactor stays consistent and can be run again.
 * Deferred callbacks not yet run stay queued.
 *
 * **Lifetime.** The reactor does not own the descriptors it watches. Call
 * `remove()` before closing one. (If a descriptor is closed first the
 * kernel drops it from the epoll set on its own, and `remove()` still
 * cleans up the bookkeeping.)
 */
class Reactor {
  public:
    /// @brief Callback invoked as `callback(fd, ready)` when `fd` is ready.
    using Callback = MoveOnlyFunction<void(int, Event)>;

    /// @brief Clock timers are measured on.
    using Clock = detail::TimerClock;

    /// @brief Handle to a scheduled timer; see cancelTimer().
    using TimerId = detail::TimerId;

    /// @brief Replacement time source, for tests that need to control time.
    using ClockSource = MoveOnlyFunction<Clock::time_point()>;

    /// @brief Describes a callback that kept the loop busy longer than the stall threshold.
    struct StallInfo {
        /// What kind of callback it was.
        enum class Kind {
            Event,  ///< An I/O readiness callback (`fd` is set).
            Timer,  ///< A timer callback, which includes a coroutine resumed by a sleep or timeout.
            Posted, ///< A callback handed over with post().
            Deferred ///< A callback queued with defer().
        };
        Kind kind;                         ///< Which kind of callback ran long.
        int fd;                            ///< The descriptor for `Kind::Event`, otherwise -1.
        std::chrono::nanoseconds duration; ///< How long it ran.
    };

    /// @brief Called on the loop thread for each callback that ran too long.
    using StallHandler = MoveOnlyFunction<void(const StallInfo&)>;

    /// @brief Creates the epoll instance.
    /// @param clock Time source for timers; empty means `Clock::now()`. A
    /// replacement clock that does not advance with real time only makes
    /// sense together with `runOnce(0)`, because waits are still real.
    /// @throws std::system_error if `epoll_create1` fails.
    explicit Reactor(ClockSource clock = {});

    ~Reactor();

    Reactor(const Reactor&) = delete;
    Reactor& operator=(const Reactor&) = delete;

    // Callbacks commonly capture `this`-style references to the reactor, so
    // it must keep a stable address.
    Reactor(Reactor&&) = delete;
    Reactor& operator=(Reactor&&) = delete;

    /**
     * @brief Starts watching `fd` for `interest`.
     * @param fd Descriptor to watch. Should already be non-blocking.
     * @param interest `Readable`/`Writable`, optionally with `Edge`.
     * @param callback Called with the descriptor and the readiness reported.
     * @throws std::invalid_argument if `callback` is empty.
     * @throws std::system_error if `fd` is invalid or already registered,
     * or if `epoll_ctl` fails.
     */
    void add(int fd, Event interest, Callback callback);

    /**
     * @brief Changes the interest of an already-registered descriptor.
     * @throws std::system_error if `fd` is not registered or `epoll_ctl` fails.
     */
    void modify(int fd, Event interest);

    /// @brief Stops watching `fd`. Does nothing if it is not registered.
    void remove(int fd);

    /// @brief True if `fd` is currently registered.
    [[nodiscard]] bool contains(int fd) const noexcept;

    /// @brief Queues `task` to run on the loop thread after the current wait's
    /// events have been dispatched. A callback deferred while deferred
    /// callbacks are running waits for the next `runOnce()`, so a task that
    /// keeps re-deferring itself cannot starve I/O. While anything is
    /// queued, waits do not block.
    /// @throws std::invalid_argument if `task` is empty.
    void defer(MoveOnlyFunction<void()> task);

    /// @brief True if the calling thread may use the loop-thread-only members
    /// right now: the loop is not running, or this is the thread running it.
    [[nodiscard]] bool onLoopThread() const noexcept;

    /**
     * @brief Queues `task` to run on the loop thread. Safe to call from any thread.
     *
     * @details Wakes the loop if it is blocked waiting. Tasks run in the order
     * posted, after the I/O and timers of the iteration that picks them up. If
     * the loop never runs again, the task is destroyed with the reactor
     * without having run.
     *
     * The reactor must outlive every thread that may still call `post()`.
     * @throws std::invalid_argument if `task` is empty.
     */
    void post(MoveOnlyFunction<void()> task);

    /**
     * @brief Reports callbacks that ran longer than `threshold`.
     *
     * @details The time is real time (`steady_clock`), measured around each
     * callback the loop runs, regardless of the replaceable timer clock. A
     * callback that throws is not reported. Pass an empty handler or a
     * non-positive threshold to turn the check off. Loop thread only.
     */
    void setStallHandler(std::chrono::nanoseconds threshold, StallHandler handler);

    /// @brief The reactor's current time (its clock source, or `Clock::now()`).
    [[nodiscard]] Clock::time_point now();

    /**
     * @brief Runs `callback` once on the loop thread at or after `deadline`.
     * @return A handle for cancelTimer(). It stays safe to use after the timer
     * fires or is cancelled; it is then simply no longer pending.
     * @throws std::invalid_argument if `callback` is empty.
     */
    TimerId at(Clock::time_point deadline, MoveOnlyFunction<void()> callback);

    /// @brief Runs `callback` once, `delay` from now. A zero or negative delay
    /// runs it on the next `runOnce()`.
    TimerId after(Clock::duration delay, MoveOnlyFunction<void()> callback);

    /// @brief Cancels a timer. Returns false if it already fired or was cancelled.
    bool cancelTimer(TimerId id) noexcept;

    /// @brief Number of timers waiting to fire.
    [[nodiscard]] std::size_t timerCount() const noexcept {
        return timers_.size();
    }

    /// @brief Number of registered descriptors.
    [[nodiscard]] std::size_t size() const noexcept {
        return entries_.size();
    }

    /**
     * @brief Waits once and dispatches whatever is ready.
     * @param timeoutMs Milliseconds to wait; 0 polls, -1 waits indefinitely.
     * The wait never outlasts the earliest timer, so a due timer is not
     * delayed by a long or unbounded `timeoutMs`.
     * @return Number of callbacks invoked, timers and deferred ones included.
     * A wait interrupted by a signal returns 0.
     * @throws std::logic_error if called from inside this reactor's own dispatch.
     * @throws std::system_error if `epoll_wait` fails.
     */
    std::size_t runOnce(int timeoutMs = -1);

    /**
     * @brief Runs `runOnce(timeoutMs)` repeatedly until `stop()` is called.
     * @param timeoutMs Per-iteration wait. Use a finite value if the loop
     * must notice a stop request that arrives from outside a callback.
     */
    void run(int timeoutMs = -1);

    /**
     * @brief Makes `run()` return after the current iteration finishes. Safe to
     * call from any thread, and wakes a loop that is blocked waiting.
     *
     * @details A request made before `run()` starts makes the next `run()`
     * return immediately; either way it is consumed when `run()` returns.
     */
    void stop() noexcept;

  private:
    /// One registration. Held by shared_ptr so a callback that removes its
    /// own descriptor keeps running on a live object.
    struct Entry {
        Callback callback;            ///< What to invoke on readiness.
        std::uint32_t generation = 0; ///< Distinguishes reuses of the same fd number.
    };

    /// Callback threshold and handler for the stall check.
    struct Stall {
        std::chrono::nanoseconds threshold; ///< Report callbacks at least this long.
        StallHandler handler;               ///< What to call.
    };

    /// Throws std::logic_error if the loop runs on another thread.
    void requireLoopThread(const char* member) const;

    /// Wakes a loop blocked in epoll_wait. Safe from any thread.
    void wake() noexcept;

    /// Runs posted callbacks; returns how many.
    std::size_t runPosted();

    /// Runs `call`, reporting it as a stall if it took too long.
    template <typename Callable> void timed(StallInfo::Kind kind, int fd, Callable&& call);

    UniqueFd epollFd_;                                        ///< The epoll instance.
    std::unordered_map<int, std::shared_ptr<Entry>> entries_; ///< Registrations by fd.
    detail::TimerHeap timers_;                                ///< Pending timers.
    ClockSource clock_;                             ///< Replacement time source, or empty.
    bool running_ = false;                          ///< Inside runOnce(); guards against re-entry.
    std::deque<MoveOnlyFunction<void()>> deferred_; ///< Callbacks waiting for the next dispatch.
    std::uint32_t nextGeneration_ = 1;              ///< Next generation to hand out.
    std::shared_ptr<Stall> stall_;                  ///< Stall check, or empty when off.

    UniqueFd wakeFd_;                             ///< eventfd that wakes a blocked loop.
    std::mutex postedMutex_;                      ///< Guards `posted_`.
    std::deque<MoveOnlyFunction<void()>> posted_; ///< Callbacks handed over from other threads.
    std::atomic<bool> hasPosted_{false};          ///< `posted_` is non-empty (fast check).
    std::atomic<bool> wakePending_{false}; ///< The eventfd has been signalled and not yet consumed.
    std::atomic<bool> stopRequested_{false}; ///< Set by stop(), cleared when run() returns.
    std::atomic<std::thread::id> owner_{};   ///< The thread running the loop, or none.
};

} // namespace EventLoop
