// Time-limit a task.
//
// Demonstrates:
// - withTimeout(): a task that finishes in time returns its value
// - a task that runs over is cancelled and TimeoutError is thrown
// - the cancelled task's timer is gone afterwards, nothing leaks

#include <support/framework.h>

using namespace EventLoop;
using namespace std::chrono_literals;

static Task<int> fastAnswer(Reactor& reactor) {
    co_await sleepFor(reactor, 5ms);
    co_return 7;
}

static Task<int> slowAnswer(Reactor& reactor) {
    co_await sleepFor(reactor, 500ms);
    co_return 42; // Never reached: the limit below passes first.
}

static Task<void> demo(Reactor& reactor, bool& done) {
    setTitle("Finishes In Time");

    const int fast = co_await withTimeout(reactor, fastAnswer(reactor), 100ms);
    std::cout << "fast task returned " << fast << " (limit 100 ms)\n\n";

    setTitle("Runs Over");

    bool timedOut = false;
    try {
        (void)co_await withTimeout(reactor, slowAnswer(reactor), 20ms);
    } catch (const TimeoutError&) {
        timedOut = true;
    }
    std::cout << "slow task timed out (limit 20 ms) : " << (timedOut ? "yes" : "no") << "\n";

    // The slow task was destroyed at the limit; its sleep timer went with it.
    std::cout << "pending timers                    : " << reactor.timerCount() << "\n";

    done = true;
}

static void run_examples() {
    Reactor reactor;
    bool done = false;

    spawn(demo(reactor, done));
    pumpUntil(reactor, [&] { return done; });
}

REGISTER_EXAMPLE_SUITE();
