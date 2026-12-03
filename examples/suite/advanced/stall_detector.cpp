// Find handlers that block the loop.
//
// Demonstrates:
// - setStallHandler(): report any callback that runs longer than a threshold
// - which kind of callback ran long (event, timer, posted, deferred)
// - why a blocked loop matters: every other connection waits behind it

#include <support/framework.h>

// clang-format off
#include <thread>  // std::this_thread::sleep_for — the deliberate block
// clang-format on

using namespace EventLoop;
using namespace std::chrono_literals;

static const char* kindName(Reactor::StallInfo::Kind kind) {
    switch (kind) {
    case Reactor::StallInfo::Kind::Event:
        return "Event";
    case Reactor::StallInfo::Kind::Timer:
        return "Timer";
    case Reactor::StallInfo::Kind::Posted:
        return "Posted";
    case Reactor::StallInfo::Kind::Deferred:
        return "Deferred";
    }
    return "?";
}

static void run_examples() {
    setTitle("Arm The Detector");

    Reactor reactor;
    constexpr auto threshold = 10ms;

    // Called on the loop thread, right after the slow callback returns.
    reactor.setStallHandler(threshold, [threshold](const Reactor::StallInfo& stall) {
        std::cout << "stall reported : kind=" << kindName(stall.kind)
                  << " over threshold=" << (stall.duration >= threshold ? "yes" : "no") << "\n";
    });

    std::cout << "threshold : 10 ms\n\n";

    // A fast callback is ignored; a slow one is reported. The sleep stands in
    // for the usual culprits: blocking I/O, a lock, heavy computation.
    setTitle("Run A Fast And A Slow Callback");

    reactor.defer([] { std::cout << "fast deferred callback\n"; });
    reactor.after(0ms, [] {
        std::cout << "slow timer callback (blocks for 30 ms)\n";
        std::this_thread::sleep_for(30ms);
    });

    reactor.runOnce(0);

    std::cout << "\nFix reported stalls with offload() -- see patterns/offload_work.cpp.\n";
}

REGISTER_EXAMPLE_SUITE();
