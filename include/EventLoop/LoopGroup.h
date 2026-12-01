/**
 * @file            LoopGroup.h
 *
 * @date            2026-11-25
 *
 * @version         0.1.0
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
#include <EventLoop/Reactor.h> // Reactor — one per loop

#include <condition_variable> // std::condition_variable — start() waits for every setup to finish
#include <cstddef>            // std::size_t — loop count and index
#include <exception>          // std::exception_ptr — the first failure of any loop
#include <functional>         // std::function — per-loop hooks shared by every thread
#include <memory>             // std::unique_ptr — the reactors
#include <mutex>              // std::mutex — guards start-up and failure state
#include <thread>             // std::thread — one per loop
#include <vector>             // std::vector — loops and threads
// clang-format on

namespace EventLoop {

/**
 * @brief N event loops, each on its own thread.
 *
 * @details Every loop is an independent Reactor. Sockets, timers and
 * coroutines belong to the loop they were created on and never move. To
 * serve one port from all of them, each loop listens on the same address
 * with `ListenOptions::reusePort`, and the kernel spreads incoming
 * connections across the listeners. A connection then stays on the loop that
 * accepted it for its whole life.
 *
 * Work is set up on the loop's own thread, so everything an application
 * creates is confined to it from the start:
 *
 * ```cpp
 * LoopGroup group(4);
 * group.start(
 *     [&](Reactor& reactor, std::size_t index) { servers[index] = makeServer(reactor); },
 *     [&](Reactor&, std::size_t index) { servers[index].reset(); });
 * // ... later, from any thread:
 * group.stop();
 * group.join();
 * ```
 *
 * The setup hook runs on each loop's thread before its loop starts running;
 * the teardown hook runs on the same thread after the loop stops. Hooks run
 * concurrently on different threads, so shared state they touch needs its
 * own synchronisation.
 *
 * **Failures.** If a setup hook throws, every loop is stopped and `start()`
 * rethrows the first failure. If a callback throws out of a running loop,
 * that loop stops, so do the others, and `join()` rethrows it. A handler
 * that can fail should catch its own exceptions: a thrown one ends the loop.
 *
 * **Blocking work.** Loops must not block. Use `offload()` with a
 * ThreadPoolPro pool that outlives the group, and `Reactor::setStallHandler()`
 * on each loop to find the handlers that do.
 */
class LoopGroup {
  public:
    /// Called with a loop and its index, on that loop's thread.
    using Hook = std::function<void(Reactor&, std::size_t)>;

    /// @param loops Number of loops. 0 means one per hardware thread.
    explicit LoopGroup(std::size_t loops = 0);

    /// Stops and joins. Swallows loop failures; call `join()` to see them.
    ~LoopGroup();

    LoopGroup(const LoopGroup&) = delete;
    LoopGroup& operator=(const LoopGroup&) = delete;

    /// @brief Number of loops.
    [[nodiscard]] std::size_t size() const noexcept {
        return loops_.size();
    }

    /// @brief The reactor of loop `index`. Treat it as loop-thread-only
    /// except `post()`/`stop()` once the group is running.
    [[nodiscard]] Reactor& loop(std::size_t index) {
        return *loops_.at(index);
    }

    /**
     * @brief Starts every loop on its own thread.
     *
     * Blocks until every setup hook has finished. If any hook threw, stops
     * everything, joins, and rethrows the first failure.
     *
     * @param setup Runs on each loop's thread before the loop starts running.
     * @param teardown Runs on each loop's thread after the loop stops.
     * @throws std::logic_error if already started.
     */
    void start(Hook setup = {}, Hook teardown = {});

    /// @brief Asks every loop to stop. Safe from any thread, idempotent.
    void stop() noexcept;

    /// @brief Waits for every loop thread to finish, then rethrows the first
    /// failure of any loop (once). Call `stop()` first, or the loops run on.
    void join();

  private:
    void threadMain(std::size_t index);
    void recordFailure(std::exception_ptr failure) noexcept;

    std::vector<std::unique_ptr<Reactor>> loops_; ///< One reactor per loop.
    std::vector<std::thread> threads_;            ///< One thread per loop, once started.
    Hook setup_;                            ///< Per-loop setup, shared read-only by the threads.
    Hook teardown_;                         ///< Per-loop teardown, shared read-only by the threads.
    std::mutex mutex_;                      ///< Guards the fields below.
    std::condition_variable setupFinished_; ///< Signalled as each loop's setup completes.
    std::size_t setupsDone_ = 0;            ///< Loops whose setup has finished.
    std::exception_ptr failure_;            ///< First failure of any loop, if any.
    bool started_ = false;                  ///< start() has been called.
};

} // namespace EventLoop
