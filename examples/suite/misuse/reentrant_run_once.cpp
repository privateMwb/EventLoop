// Running the loop from inside a callback.
//
// Demonstrates:
// - what you might expect: a nested loop that "waits" for something
// - what EventLoop does: runOnce() rejects re-entry with std::logic_error
// - the fix: finish the callback and let the outer loop do the waiting;
//   to wait inside a handler, make it a coroutine and co_await

#include <support/framework.h>

// clang-format off
#include <string>  // std::string — outcome text
// clang-format on

using namespace EventLoop;

static void run_examples() {
    setTitle("Call runOnce() From A Callback");

    Reactor reactor;
    std::string outcome = "not reached";

    reactor.defer([&] {
        try {
            reactor.runOnce(0);
            outcome = "accepted";
        } catch (const std::logic_error&) {
            outcome = "rejected with std::logic_error";
        }
        reactor.stop();
    });

    reactor.run();

    std::cout << "nested runOnce() : " << outcome << "\n";
}

REGISTER_EXAMPLE_SUITE();
