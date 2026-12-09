// Hand work to a loop from another thread.
//
// Demonstrates:
// - post(): the thread-safe way to run a callback on a loop
// - the callback running on the loop thread, not the caller's
// - stop() from a posted callback to end run()

#include <support/framework.h>

// clang-format off
#include <thread>  // std::thread, std::this_thread — a second thread to post from
// clang-format on

using namespace EventLoop;
using namespace std::chrono_literals;

static void run_examples() {
    setTitle("Post From Another Thread");

    Reactor reactor;
    const std::thread::id loopThread = std::this_thread::get_id();

    // Every Reactor member except post() and stop() is loop-thread-only.
    // post() queues the callback and wakes the loop if it is waiting.
    std::thread poster([&reactor, loopThread] {
        std::this_thread::sleep_for(20ms);
        reactor.post([&reactor, loopThread] {
            std::cout << "posted callback ran\n";
            std::cout << "on the loop thread : "
                      << (std::this_thread::get_id() == loopThread ? "yes" : "no") << "\n";
            reactor.stop();
        });
    });

    reactor.run();
    poster.join();
}

REGISTER_EXAMPLE_SUITE();
