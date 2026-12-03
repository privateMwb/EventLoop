// Minimal smoke test: confirms the vcpkg-installed package's headers are
// reachable and the library links, by running one real EventLoop
// operation end to end: a coroutine sleeps on a fake clock, the clock is
// moved past its deadline, and the Reactor resumes it.
//
// Same scope as the Conan test_package smoke test -- proves the package
// is installable and linkable, not exhaustively correct. EventLoop's public API is a set of concrete classes
// (Reactor, Task, Socket) rather than a templated container shape, and a
// fake clock makes the run instant and deterministic, with no sockets
// or real waiting involved.

#include <EventLoop/EventLoop.h>

#include <chrono>
#include <iostream>

using namespace EventLoop;
using namespace std::chrono_literals;

namespace {

Task<void> nap(Reactor& reactor, bool& woke) {
    co_await sleepFor(reactor, 100ms);
    woke = true;
}

} // namespace

int main() {
    // The Reactor reads time from this variable, so no real time passes.
    Reactor::Clock::time_point now{std::chrono::hours(1000)};
    Reactor reactor([&now] { return now; });

    bool woke = false;
    spawn(nap(reactor, woke));

    if (reactor.timerCount() != 1 || woke) {
        std::cerr << "the sleeping task should be parked on one timer\n";
        return 1;
    }

    now += 100ms;
    reactor.runOnce(0);

    if (!woke || reactor.timerCount() != 0) {
        std::cerr << "EventLoop did not resume the task when its timer fired\n";
        return 1;
    }

    std::cout << "EventLoop linked, ran a coroutine sleep on a fake clock, and resumed it.\n";
    return 0;
}
