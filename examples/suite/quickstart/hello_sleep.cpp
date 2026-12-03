// Hello, Sleep.
//
// Demonstrates:
// - sleepFor(), an awaitable delay that does not block the thread
// - spawn(), which starts a Task<void> with no one waiting on it
// - several tasks sharing one thread, interleaved by the Reactor
// - driving the loop only for as long as the tasks need

#include <support/framework.h>

using namespace EventLoop;
using namespace std::chrono_literals;

// Prints `count` ticks, `step` apart, then marks itself finished.
static Task<void> ticker(Reactor& reactor, const char* name, std::chrono::milliseconds step,
                         int count, int& running) {
    for (int i = 1; i <= count; ++i) {
        // Suspends this coroutine and arms a timer. The thread is free to run
        // other tasks until the timer resumes it.
        co_await sleepFor(reactor, step);
        std::cout << name << " tick " << i << "\n";
    }
    --running;
}

static void run_examples() {
    setTitle("Two Tickers, One Thread");

    Reactor reactor;
    int running = 2;

    // A ticks every 20 ms (at 20, 40, 60); B ticks once, at 50 ms.
    spawn(ticker(reactor, "A", 20ms, 3, running));
    spawn(ticker(reactor, "B", 50ms, 1, running));

    // Both are suspended on timers; the loop is what wakes them.
    pumpUntil(reactor, [&] { return running == 0; });

    std::cout << "\nall tickers finished, pending timers : " << reactor.timerCount() << "\n";
}

REGISTER_EXAMPLE_SUITE();
