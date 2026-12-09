// EventLoop::Reactor thread-ownership test suite.
//
// Coverage:
// - While a loop runs, loop-thread-only members refuse other threads
// - post() and stop() stay available to every thread
// - Before run() and after it ends, any thread may set up or tear down
// - A second thread cannot run a reactor that is already running

#include <support/framework.h>

// clang-format off
#include <atomic>    // std::atomic — results from other threads
#include <stdexcept> // std::logic_error — expected refusals
#include <thread>    // std::thread — the "other" thread
// clang-format on

using namespace EventLoop;
using ms = std::chrono::milliseconds;

/// Runs `body` on another thread and returns whether it threw std::logic_error.
template <typename Body> static bool refusedOnOtherThread(Body body) {
    std::atomic<bool> refused{false};
    std::thread other([&] {
        try {
            body();
        } catch (const std::logic_error&) {
            refused = true;
        }
    });
    other.join();
    return refused.load();
}

// Verifies each loop-thread-only member refuses another thread while the loop runs.
static void running_loop_refuses_others() {
    Reactor reactor;
    Pipe pipe = makePipe();
    LoopThread loop(reactor);

    CHK(!reactor.onLoopThread()); // This thread is not the loop thread now.
    CHK(refusedOnOtherThread(
        [&] { reactor.add(pipe.readEnd.get(), Event::Readable, [](int, Event) {}); }));
    CHK(refusedOnOtherThread([&] { reactor.remove(pipe.readEnd.get()); }));
    CHK(refusedOnOtherThread([&] { reactor.modify(pipe.readEnd.get(), Event::Readable); }));
    CHK(refusedOnOtherThread([&] { reactor.after(ms(10), [] {}); }));
    CHK(refusedOnOtherThread([&] { reactor.defer([] {}); }));
    CHK(refusedOnOtherThread(
        [&] { reactor.setStallHandler(ms(1), [](const Reactor::StallInfo&) {}); }));
    CHK(refusedOnOtherThread([&] { reactor.runOnce(0); }));
}

// Verifies post() and stop() are open to every thread.
static void post_and_stop_stay_open() {
    Reactor reactor;
    LoopThread loop(reactor);
    std::atomic<bool> ran{false};

    std::thread other([&] { reactor.post([&] { ran = true; }); });
    other.join();

    CHK(waitFor([&] { return ran.load(); }));
}

// Verifies setup before run() and teardown after it may use any thread.
static void setup_and_teardown_are_free() {
    Reactor reactor;
    Pipe pipe = makePipe();
    CHK(reactor.onLoopThread()); // Nothing is running yet.

    // Setup on this thread...
    reactor.add(pipe.readEnd.get(), Event::Readable, [](int, Event) {});
    {
        LoopThread loop(reactor); // ...the loop runs elsewhere...
        CHK(!reactor.onLoopThread());
    } // ...and stops.

    // Teardown on this thread again.
    CHK(reactor.onLoopThread());
    reactor.remove(pipe.readEnd.get());
    CHK(reactor.size() == 0);
}

// Verifies a second thread cannot run a reactor that is already running.
static void second_runner_is_refused() {
    Reactor reactor;
    LoopThread loop(reactor);

    CHK(refusedOnOtherThread([&] { reactor.run(0); }));
}

// Verifies the loop thread itself is always allowed.
static void loop_thread_is_allowed() {
    Reactor reactor;
    bool onLoop = false;
    bool added = false;
    reactor.post([&] {
        onLoop = reactor.onLoopThread();
        reactor.after(ms(0), [] {}); // Loop-thread-only member, from the loop thread.
        added = true;
    });

    reactor.runOnce(0);

    CHK(onLoop);
    CHK(added);
}

static void run_tests() {
    RUN(running_loop_refuses_others);
    RUN(post_and_stop_stay_open);
    RUN(setup_and_teardown_are_free);
    RUN(second_runner_is_refused);
    RUN(loop_thread_is_allowed);
}

REGISTER_TEST_SUITE();
