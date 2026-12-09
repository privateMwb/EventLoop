// Starting or reading a Task at the wrong time.
//
// Demonstrates:
// - what you might expect: a second start() re-runs the body, or result()
//   waits for it
// - what EventLoop does: both throw std::logic_error
// - the fix: start a Task once, and read result() only when done()

#include <support/framework.h>

// clang-format off
#include <string>  // std::string — outcome text
// clang-format on

using namespace EventLoop;
using namespace std::chrono_literals;

static Task<int> slow(Reactor& reactor) {
    co_await sleepFor(reactor, 10s);
    co_return 1;
}

static Task<int> instant() {
    co_return 5;
}

static void run_examples() {
    Reactor reactor;

    setTitle("Read A Result Too Early");

    Task<int> pending = slow(reactor);
    pending.start(); // Suspends on the sleep; the task is not done.

    std::string early;
    try {
        (void)pending.result();
        early = "accepted";
    } catch (const std::logic_error&) {
        early = "rejected with std::logic_error";
    }
    std::cout << "result() before done : " << early << "\n\n";
    pending.cancel();

    setTitle("Start A Task Twice");

    Task<int> once = instant();
    once.start();

    std::string again;
    try {
        once.start();
        again = "accepted";
    } catch (const std::logic_error&) {
        again = "rejected with std::logic_error";
    }
    std::cout << "second start() : " << again << "\n";
}

REGISTER_EXAMPLE_SUITE();
