/**
 * @file offload_dangling_capture.cpp
 * @brief Misuse: an offloaded callable that points into the coroutine that was cancelled.
 *
 * Cancelling the awaiting coroutine does not stop the work, so a reference
 * into the coroutine's frame outlives the frame. The job then writes freed
 * memory, on whichever thread runs it (a pool worker, or the caller of
 * `waitIdle()`, which helps drain the pool). AddressSanitizer must report
 * heap-use-after-free.
 */

// clang-format off
#include <EventLoop/EventLoop.h> // offload, Reactor, Task — the pieces being misused

#include <array>                 // std::array — the buffer in the coroutine's frame
#include <chrono>                // std::chrono::milliseconds — keeping the job running past the cancel
#include <thread>                // std::this_thread::sleep_for — the blocking work
// clang-format on

using namespace EventLoop;

static Task<void> work(Reactor& reactor, ThreadPoolPro::ThreadPool& pool) {
    std::array<char, 64> buffer{}; // Lives in this coroutine's frame.
    // The capture is by reference: the pool thread keeps using `buffer` after
    // the frame is gone.
    co_await offload(reactor, pool, [&buffer] {
        std::this_thread::sleep_for(std::chrono::milliseconds(150));
        buffer[0] = 1; // Writes the freed frame.
    });
}

int main() {
    Reactor reactor;
    ThreadPoolPro::ThreadPool pool(1);
    {
        Task<void> task = work(reactor, pool);
        task.start();
    } // Cancelled: the frame, and `buffer` with it, are freed. The job is still running.

    pool.waitIdle(); // The job runs to the end, writing into freed memory.
    return 0;
}
