// Run blocking work off the loop.
//
// Demonstrates:
// - offload(): run a function on a ThreadPoolPro pool and co_await its result
// - the loop staying free while the work runs
// - the coroutine resuming back on the loop thread

#include <support/framework.h>

// clang-format off
#include <thread>  // std::this_thread::get_id, std::thread::id — which thread ran what
// clang-format on

using namespace EventLoop;

static Task<void> demo(Reactor& reactor, ThreadPoolPro::ThreadPool& pool, bool& done) {
    const std::thread::id loopThread = std::this_thread::get_id();

    // The lambda runs on a pool thread. Anything slow or blocking belongs
    // there, never inside a loop callback.
    setTitle("Offload A Computation");

    const auto [sum, workerThread] = co_await offload(reactor, pool, [] {
        long total = 0;
        for (long i = 1; i <= 1'000'000; ++i)
            total += i;
        return std::pair<long, std::thread::id>{total, std::this_thread::get_id()};
    });

    std::cout << "sum of 1..1000000       : " << sum << "\n";
    std::cout << "ran off the loop thread : " << (workerThread != loopThread ? "yes" : "no")
              << "\n";

    // The coroutine continues on the loop thread, so it can touch loop state.
    std::cout << "resumed on loop thread  : "
              << (std::this_thread::get_id() == loopThread ? "yes" : "no") << "\n";

    done = true;
}

static void run_examples() {
    Reactor reactor;
    ThreadPoolPro::ThreadPool pool(2);
    bool done = false;

    spawn(demo(reactor, pool, done));
    pumpUntil(reactor, [&] { return done; });
}

REGISTER_EXAMPLE_SUITE();
