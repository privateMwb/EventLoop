// EventLoop::Reactor::post / stop across threads.
//
// Coverage:
// - post() wakes a loop that is blocked waiting
// - Order, posting from the loop itself, and from many threads at once
// - Round trips between two threads (no lost wakeup)
// - stop() from another thread, and stop() before run()
// - A throwing posted callback leaves the rest queued

#include <support/framework.h>

// clang-format off
#include <atomic>    // std::atomic — cross-thread counters
#include <chrono>    // std::chrono::steady_clock — measuring wake latency
#include <stdexcept> // std::invalid_argument, std::runtime_error — expected failures
#include <string>    // std::string — ordering log
#include <thread>    // std::thread — posting threads
#include <vector>    // std::vector — the posting threads
// clang-format on

using namespace EventLoop;
using ms = std::chrono::milliseconds;

// Verifies a post wakes a loop that is blocked waiting, promptly.
static void post_wakes_blocked_loop() {
    Reactor reactor;
    LoopThread loop(reactor);
    std::atomic<bool> ran{false};

    std::this_thread::sleep_for(ms(50)); // Let the loop settle into its wait.
    const auto start = std::chrono::steady_clock::now();
    reactor.post([&] { ran = true; });

    CHK(waitFor([&] { return ran.load(); }, ms(1500)));
    CHK(std::chrono::steady_clock::now() - start < ms(1000)); // Not the loop's 2 s wait.
}

// Verifies posted callbacks run in the order they were posted.
static void post_runs_in_order() {
    Reactor reactor;
    std::string order;
    for (char tag : std::string("abcde")) {
        reactor.post([&order, tag] { order += tag; });
    }

    reactor.runOnce(0);

    CHK(order == "abcde");
}

// Verifies posting from inside a posted callback waits for the next iteration.
static void post_from_post_waits() {
    Reactor reactor;
    int first = 0;
    int second = 0;
    reactor.post([&] {
        ++first;
        reactor.post([&] { ++second; });
    });

    reactor.runOnce(0);
    CHK(first == 1);
    CHK(second == 0);

    reactor.runOnce(0);
    CHK(second == 1);
}

// Verifies an empty callback is rejected.
static void empty_post_is_rejected() {
    Reactor reactor;
    CHK_THROWS(reactor.post(MoveOnlyFunction<void()>{}), std::invalid_argument);
}

// Verifies many threads posting at once lose nothing.
static void many_threads_post_safely() {
    constexpr int threadCount = 8;
    constexpr int perThread = 500;
    Reactor reactor;
    LoopThread loop(reactor);
    std::atomic<int> ran{0};

    std::vector<std::thread> posters;
    for (int t = 0; t < threadCount; ++t) {
        posters.emplace_back([&] {
            for (int i = 0; i < perThread; ++i) {
                reactor.post([&] { ++ran; });
            }
        });
    }
    for (std::thread& poster : posters) {
        poster.join();
    }

    CHK(waitFor([&] { return ran.load() == threadCount * perThread; }));
}

// Verifies two threads handing work back and forth never lose a wakeup.
static void ping_pong_loses_nothing() {
    constexpr int rounds = 2000;
    Reactor reactor;
    LoopThread loop(reactor);
    std::atomic<int> loopTurns{0};
    std::atomic<int> mainTurns{0};

    // Each round: this thread posts, the loop posts nothing back but bumps a
    // counter; the main thread only posts again once the previous ran. If a
    // wakeup were ever lost, the loop would sleep through a pending task and
    // the wait below would time out.
    for (int i = 0; i < rounds; ++i) {
        reactor.post([&] { ++loopTurns; });
        if (!waitFor([&] { return loopTurns.load() == i + 1; }, ms(1500))) {
            break;
        }
        ++mainTurns;
    }

    CHK(mainTurns.load() == rounds);
}

// Verifies stop() from another thread ends a blocked run().
static void stop_from_other_thread() {
    Reactor reactor;
    LoopThread loop(reactor);
    std::this_thread::sleep_for(ms(50));

    const auto start = std::chrono::steady_clock::now();
    loop.stop(); // Joins the loop thread.

    CHK(std::chrono::steady_clock::now() - start < ms(1000));
    CHK(!loop.failure());
}

// Verifies a stop requested before run() makes run() return at once.
static void stop_before_run_returns() {
    Reactor reactor;
    reactor.stop();

    const auto start = std::chrono::steady_clock::now();
    reactor.run(2000);

    CHK(std::chrono::steady_clock::now() - start < ms(500));
}

// Verifies a throwing posted callback leaves the later ones queued, in order.
static void throwing_post_keeps_rest() {
    Reactor reactor;
    std::string order;
    reactor.post([&] { order += 'a'; });
    reactor.post([] { throw std::runtime_error("boom"); });
    reactor.post([&] { order += 'c'; });
    reactor.post([&] { order += 'd'; });

    CHK_THROWS(reactor.runOnce(0), std::runtime_error);
    CHK(order == "a");

    reactor.runOnce(0);
    CHK(order == "acd");
}

static void run_tests() {
    RUN(post_wakes_blocked_loop);
    RUN(post_runs_in_order);
    RUN(post_from_post_waits);
    RUN(empty_post_is_rejected);
    RUN(many_threads_post_safely);
    RUN(ping_pong_loses_nothing);
    RUN(stop_from_other_thread);
    RUN(stop_before_run_returns);
    RUN(throwing_post_keeps_rest);
}

REGISTER_TEST_SUITE();
