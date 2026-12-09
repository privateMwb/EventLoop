// EventLoop::Reactor stall detector test suite.
//
// Coverage:
// - A callback that blocks the loop is reported, with its kind and duration
// - Fast callbacks and a disabled detector report nothing
// - Event, timer, posted and deferred callbacks are each attributed correctly
// - The handler may change the detector, and exceptions are not reported

#include <support/framework.h>

// clang-format off
#include <chrono>    // std::chrono::milliseconds — thresholds and durations
#include <stdexcept> // std::runtime_error — a callback that throws
#include <thread>    // std::this_thread::sleep_for — blocking the loop on purpose
#include <vector>    // std::vector — collected reports
// clang-format on

using namespace EventLoop;
using ms = std::chrono::milliseconds;
using Kind = Reactor::StallInfo::Kind;

static void blockFor(ms duration) {
    std::this_thread::sleep_for(duration);
}

// Verifies a blocking I/O callback is reported with its descriptor.
static void blocking_event_is_reported() {
    Reactor reactor;
    Pipe pipe = makePipe();
    std::vector<Reactor::StallInfo> seen;
    reactor.setStallHandler(ms(10), [&](const Reactor::StallInfo& info) { seen.push_back(info); });
    reactor.add(pipe.readEnd.get(), Event::Readable, [&](int fd, Event) {
        drain(fd);
        blockFor(ms(40));
    });
    writeByte(pipe.writeEnd.get());

    reactor.runOnce(1000);

    CHK(seen.size() == 1);
    CHK(seen[0].kind == Kind::Event);
    CHK(seen[0].fd == pipe.readEnd.get());
    CHK(seen[0].duration >= ms(40));
}

// Verifies a blocking timer callback is reported as a timer.
static void blocking_timer_is_reported() {
    Reactor reactor;
    std::vector<Reactor::StallInfo> seen;
    reactor.setStallHandler(ms(10), [&](const Reactor::StallInfo& info) { seen.push_back(info); });
    reactor.after(ms(0), [] { blockFor(ms(40)); });

    reactor.runOnce(0);

    CHK(seen.size() == 1);
    CHK(seen[0].kind == Kind::Timer);
    CHK(seen[0].fd == -1);
}

// Verifies blocking posted and deferred callbacks are attributed to their kind.
static void blocking_post_and_defer_are_reported() {
    Reactor reactor;
    std::vector<Reactor::StallInfo> seen;
    reactor.setStallHandler(ms(10), [&](const Reactor::StallInfo& info) { seen.push_back(info); });
    reactor.post([] { blockFor(ms(30)); });
    reactor.defer([] { blockFor(ms(30)); });

    reactor.runOnce(0);

    CHK(seen.size() == 2);
    CHK(seen[0].kind == Kind::Posted);
    CHK(seen[1].kind == Kind::Deferred);
}

// Verifies a coroutine that blocks after a sleep is caught as a timer stall.
static void blocking_coroutine_is_caught() {
    Reactor reactor;
    std::vector<Reactor::StallInfo> seen;
    reactor.setStallHandler(ms(10), [&](const Reactor::StallInfo& info) { seen.push_back(info); });
    auto body = [](Reactor& r) -> Task<void> {
        co_await sleepFor(r, ms(5));
        blockFor(ms(40)); // The bug: blocking inside a handler.
    };
    Task<void> task = body(reactor);
    task.start();

    while (!task.done()) {
        reactor.runOnce(100);
    }

    CHK(seen.size() == 1);
    CHK(seen[0].kind == Kind::Timer); // The coroutine was resumed by its sleep's timer.
}

// Verifies fast callbacks and a disabled detector report nothing.
static void quiet_when_fast_or_off() {
    Reactor reactor;
    int reports = 0;
    reactor.setStallHandler(ms(500), [&](const Reactor::StallInfo&) { ++reports; });
    reactor.post([] { blockFor(ms(5)); });
    reactor.runOnce(0);
    CHK(reports == 0); // Under the threshold.

    reactor.setStallHandler(ms(1), {}); // Empty handler turns it off.
    reactor.post([] { blockFor(ms(20)); });
    reactor.runOnce(0);
    CHK(reports == 0);

    reactor.setStallHandler(ms(0),
                            [&](const Reactor::StallInfo&) { ++reports; }); // Zero threshold too.
    reactor.post([] { blockFor(ms(20)); });
    reactor.runOnce(0);
    CHK(reports == 0);
}

// Verifies the handler may reconfigure the detector from inside a report.
static void handler_may_clear_itself() {
    Reactor reactor;
    int reports = 0;
    reactor.setStallHandler(ms(10), [&](const Reactor::StallInfo&) {
        ++reports;
        reactor.setStallHandler(ms(10), {}); // Destroys the handler that is running.
    });
    reactor.post([] { blockFor(ms(30)); });
    reactor.post([] { blockFor(ms(30)); });

    reactor.runOnce(0);

    CHK(reports == 1); // Reported once, then switched off.
}

// Verifies a callback that throws is not reported as a stall.
static void throwing_callback_is_not_reported() {
    Reactor reactor;
    int reports = 0;
    reactor.setStallHandler(ms(10), [&](const Reactor::StallInfo&) { ++reports; });
    reactor.post([] {
        blockFor(ms(30));
        throw std::runtime_error("boom");
    });

    CHK_THROWS(reactor.runOnce(0), std::runtime_error);
    CHK(reports == 0);
}

static void run_tests() {
    RUN(blocking_event_is_reported);
    RUN(blocking_timer_is_reported);
    RUN(blocking_post_and_defer_are_reported);
    RUN(blocking_coroutine_is_caught);
    RUN(quiet_when_fast_or_off);
    RUN(handler_may_clear_itself);
    RUN(throwing_callback_is_not_reported);
}

REGISTER_TEST_SUITE();
