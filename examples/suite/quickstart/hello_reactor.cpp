// Hello, Reactor.
//
// Demonstrates:
// - creating a Reactor, the epoll loop everything else runs on
// - scheduling work with defer() and after()
// - running the loop and stopping it from inside a callback
// - timers being removed once they have fired

#include <support/framework.h>

using namespace EventLoop;
using namespace std::chrono_literals;

static void run_examples() {
    // A Reactor owns one epoll instance. It does nothing until you run it.
    setTitle("Create a Reactor");

    Reactor reactor;

    std::cout << "registered descriptors : " << reactor.size() << "\n";
    std::cout << "pending timers         : " << reactor.timerCount() << "\n\n";

    // defer() queues a callback for the next pass of the loop; after() arms
    // a timer. Neither runs yet -- the loop is not running.
    setTitle("Schedule Work");

    reactor.defer([] { std::cout << "deferred callback ran\n"; });
    reactor.after(20ms, [&reactor] {
        std::cout << "timer fired after 20 ms\n";
        reactor.stop(); // Asks run() to return once this callback finishes.
    });

    std::cout << "pending timers : " << reactor.timerCount() << "\n\n";

    // run() dispatches until stop() is called. The deferred callback runs on
    // the first pass, the timer when its deadline arrives.
    setTitle("Run the Loop");

    reactor.run();

    std::cout << "\nloop stopped, pending timers : " << reactor.timerCount() << "\n";
}

REGISTER_EXAMPLE_SUITE();
