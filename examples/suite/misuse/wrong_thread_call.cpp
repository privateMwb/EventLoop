// Using a Reactor from the wrong thread.
//
// Demonstrates:
// - what you might expect: a race that corrupts the timer heap now and then
// - what EventLoop does: loop-thread-only members throw std::logic_error
//   while the loop runs
// - the fix: post() the work to the loop instead

#include <support/framework.h>

// clang-format off
#include <string>   // std::string — outcome text
#include <thread>   // std::thread — the other thread
// clang-format on

using namespace EventLoop;
using namespace std::chrono_literals;

static void run_examples() {
    setTitle("Call after() From Another Thread");

    Reactor reactor;
    std::string direct;
    std::string posted;
    std::thread other;

    // Start the other thread from inside the loop, so the loop is certainly
    // running when it makes its calls.
    reactor.defer([&] {
        other = std::thread([&] {
            try {
                reactor.after(1ms, [] {});
                direct = "accepted";
            } catch (const std::logic_error&) {
                direct = "rejected with std::logic_error";
            }

            // post() is the thread-safe way in: the callback runs on the loop,
            // where after() is allowed.
            reactor.post([&] {
                try {
                    reactor.after(1ms, [] {});
                    posted = "accepted on the loop thread";
                } catch (const std::logic_error&) {
                    posted = "rejected";
                }
                reactor.stop();
            });
        });
    });

    reactor.run();
    other.join();

    std::cout << "after() called directly   : " << direct << "\n";
    std::cout << "after() called via post() : " << posted << "\n";
}

REGISTER_EXAMPLE_SUITE();
