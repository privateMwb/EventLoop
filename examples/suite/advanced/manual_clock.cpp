// Drive timers with a fake clock.
//
// Demonstrates:
// - the Reactor constructor's replaceable clock
// - timers firing in deadline order as fake time advances
// - no sleeping: a 10-second timer fires instantly when time is moved
// - why tests of timer code never need to wait

#include <support/framework.h>

// clang-format off
#include <string>  // std::string — fire order
// clang-format on

using namespace EventLoop;
using namespace std::chrono_literals;

static void run_examples() {
    setTitle("Replace The Clock");

    // Start well away from the epoch so subtracting never underflows.
    Reactor::Clock::time_point fakeNow{std::chrono::hours(1000)};

    // The Reactor asks this function for "now" instead of the real clock.
    Reactor reactor([&fakeNow] { return fakeNow; });

    std::string order;
    reactor.after(10s, [&] { order += "C"; });
    reactor.after(2s, [&] { order += "A"; });
    reactor.after(5s, [&] { order += "B"; });

    std::cout << "armed 3 timers (2 s, 5 s, 10 s), pending : " << reactor.timerCount() << "\n\n";

    // Fake time stands still until told otherwise, so nothing is due.
    setTitle("Move Time Forward");

    const std::size_t early = reactor.runOnce(0);
    std::cout << "t+0 s  : fired " << early << "\n";

    fakeNow += 2s;
    const std::size_t first = reactor.runOnce(0);
    std::cout << "t+2 s  : fired " << first << "  (order so far: " << order << ")\n";

    // One step past both of the others: they fire together, earliest first.
    fakeNow += 8s;
    const std::size_t rest = reactor.runOnce(0);
    std::cout << "t+10 s : fired " << rest << "  (order so far: " << order << ")\n\n";

    std::cout << "pending timers : " << reactor.timerCount() << "\n";
}

REGISTER_EXAMPLE_SUITE();
