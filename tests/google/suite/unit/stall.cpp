// EventLoop::Reactor stall detector test suite (GoogleTest).
//
// Coverage:
// - A callback that blocks the loop is reported, with its kind and duration
// - Fast callbacks and a disabled detector report nothing
// - Event, timer, posted and deferred callbacks are each attributed correctly
// - The handler may change the detector, and exceptions are not reported

#include <gtest/gtest.h>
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
TEST(StallTest, BlockingEventIsReported) {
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

    EXPECT_EQ(seen.size(), 1);
    EXPECT_EQ(seen[0].kind, Kind::Event);
    EXPECT_EQ(seen[0].fd, pipe.readEnd.get());
    EXPECT_TRUE(seen[0].duration >= ms(40));
}

// Verifies a blocking timer callback is reported as a timer.
TEST(StallTest, BlockingTimerIsReported) {
    Reactor reactor;
    std::vector<Reactor::StallInfo> seen;
    reactor.setStallHandler(ms(10), [&](const Reactor::StallInfo& info) { seen.push_back(info); });
    reactor.after(ms(0), [] { blockFor(ms(40)); });

    reactor.runOnce(0);

    EXPECT_EQ(seen.size(), 1);
    EXPECT_EQ(seen[0].kind, Kind::Timer);
    EXPECT_EQ(seen[0].fd, -1);
}

// Verifies blocking posted and deferred callbacks are attributed to their kind.
TEST(StallTest, BlockingPostAndDeferAreReported) {
    Reactor reactor;
    std::vector<Reactor::StallInfo> seen;
    reactor.setStallHandler(ms(10), [&](const Reactor::StallInfo& info) { seen.push_back(info); });
    reactor.post([] { blockFor(ms(30)); });
    reactor.defer([] { blockFor(ms(30)); });

    reactor.runOnce(0);

    EXPECT_EQ(seen.size(), 2);
    EXPECT_EQ(seen[0].kind, Kind::Posted);
    EXPECT_EQ(seen[1].kind, Kind::Deferred);
}

// Verifies a coroutine that blocks after a sleep is caught as a timer stall.
TEST(StallTest, BlockingCoroutineIsCaught) {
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

    EXPECT_EQ(seen.size(), 1);
    EXPECT_EQ(seen[0].kind, Kind::Timer); // The coroutine was resumed by its sleep's timer.
}

// Verifies fast callbacks and a disabled detector report nothing.
TEST(StallTest, QuietWhenFastOrOff) {
    Reactor reactor;
    int reports = 0;
    reactor.setStallHandler(ms(500), [&](const Reactor::StallInfo&) { ++reports; });
    reactor.post([] { blockFor(ms(5)); });
    reactor.runOnce(0);
    EXPECT_EQ(reports, 0); // Under the threshold.

    reactor.setStallHandler(ms(1), {}); // Empty handler turns it off.
    reactor.post([] { blockFor(ms(20)); });
    reactor.runOnce(0);
    EXPECT_EQ(reports, 0);

    reactor.setStallHandler(ms(0),
                            [&](const Reactor::StallInfo&) { ++reports; }); // Zero threshold too.
    reactor.post([] { blockFor(ms(20)); });
    reactor.runOnce(0);
    EXPECT_EQ(reports, 0);
}

// Verifies the handler may reconfigure the detector from inside a report.
TEST(StallTest, HandlerMayClearItself) {
    Reactor reactor;
    int reports = 0;
    reactor.setStallHandler(ms(10), [&](const Reactor::StallInfo&) {
        ++reports;
        reactor.setStallHandler(ms(10), {}); // Destroys the handler that is running.
    });
    reactor.post([] { blockFor(ms(30)); });
    reactor.post([] { blockFor(ms(30)); });

    reactor.runOnce(0);

    EXPECT_EQ(reports, 1); // Reported once, then switched off.
}

// Verifies a callback that throws is not reported as a stall.
TEST(StallTest, ThrowingCallbackIsNotReported) {
    Reactor reactor;
    int reports = 0;
    reactor.setStallHandler(ms(10), [&](const Reactor::StallInfo&) { ++reports; });
    reactor.post([] {
        blockFor(ms(30));
        throw std::runtime_error("boom");
    });

    EXPECT_THROW((void)(reactor.runOnce(0)), std::runtime_error);
    EXPECT_EQ(reports, 0);
}
