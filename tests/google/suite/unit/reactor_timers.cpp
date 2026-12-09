// EventLoop::Reactor timer test suite (GoogleTest).
//
// Coverage:
// - at/after/cancelTimer with a controllable clock
// - Timers run after I/O in the same iteration
// - Ordering, never early, handle safety
// - Waits are capped by the next timer
// - A timer that arms a timer, a throwing timer, and the re-entrancy guard

#include <gtest/gtest.h>
#include <support/framework.h>

// clang-format off
#include <chrono>    // std::chrono::steady_clock, milliseconds — real-time checks
#include <stdexcept> // std::invalid_argument, std::logic_error, std::runtime_error — expected failures
#include <string>    // std::string — ordering log
// clang-format on

using namespace EventLoop;
using ms = std::chrono::milliseconds;

// Verifies a timer fires once its time has come, and not before.
TEST(ReactorTimersTest, TimerFiresWhenDue) {
    ManualClock clock;
    Reactor reactor(clock.source());
    int fired = 0;
    reactor.after(ms(10), [&] { ++fired; });

    EXPECT_EQ(reactor.runOnce(0), 0);
    clock.advance(ms(9));
    EXPECT_EQ(reactor.runOnce(0), 0);
    EXPECT_EQ(fired, 0);

    clock.advance(ms(1));
    EXPECT_EQ(reactor.runOnce(0), 1);
    EXPECT_EQ(fired, 1);
    EXPECT_EQ(reactor.runOnce(0), 0); // One-shot.
}

// Verifies timers fire in deadline order, whatever the insertion order.
TEST(ReactorTimersTest, TimersFireInOrder) {
    ManualClock clock;
    Reactor reactor(clock.source());
    std::string order;
    reactor.after(ms(30), [&] { order += 'c'; });
    reactor.after(ms(10), [&] { order += 'a'; });
    reactor.after(ms(20), [&] { order += 'b'; });

    clock.advance(ms(100));
    reactor.runOnce(0);

    EXPECT_EQ(order, "abc");
}

// Verifies timers run after the I/O events of the same iteration.
TEST(ReactorTimersTest, TimersRunAfterEvents) {
    ManualClock clock;
    Reactor reactor(clock.source());
    Pipe pipe = makePipe();
    std::string order;
    reactor.add(pipe.readEnd.get(), Event::Readable, [&](int fd, Event) {
        order += 'E';
        drain(fd);
    });
    reactor.after(ms(5), [&] { order += 'T'; });
    clock.advance(ms(5));
    writeByte(pipe.writeEnd.get());

    EXPECT_EQ(reactor.runOnce(1000), 2);
    EXPECT_EQ(order, "ET");
}

// Verifies a cancelled timer never fires and its handle is then inert.
TEST(ReactorTimersTest, CancelTimerPreventsFire) {
    ManualClock clock;
    Reactor reactor(clock.source());
    int fired = 0;
    const auto keep = reactor.after(ms(10), [&] { fired += 1; });
    const auto drop = reactor.after(ms(10), [&] { fired += 100; });
    (void)keep;

    EXPECT_EQ(reactor.timerCount(), 2);
    EXPECT_TRUE(reactor.cancelTimer(drop));
    EXPECT_TRUE(!reactor.cancelTimer(drop));
    EXPECT_EQ(reactor.timerCount(), 1);

    clock.advance(ms(10));
    reactor.runOnce(0);

    EXPECT_EQ(fired, 1);
    EXPECT_EQ(reactor.timerCount(), 0);
}

// Verifies a handle for a timer that already fired is harmless to cancel.
TEST(ReactorTimersTest, StaleHandleIsHarmless) {
    ManualClock clock;
    Reactor reactor(clock.source());
    const auto first = reactor.after(ms(1), [] {});
    clock.advance(ms(1));
    reactor.runOnce(0);

    const auto second = reactor.after(ms(50), [] {}); // May reuse the slot.

    EXPECT_TRUE(!reactor.cancelTimer(first));
    EXPECT_EQ(reactor.timerCount(), 1);
    EXPECT_TRUE(reactor.cancelTimer(second));
}

// Verifies a zero delay runs on the next iteration.
TEST(ReactorTimersTest, ZeroDelayRunsNext) {
    ManualClock clock;
    Reactor reactor(clock.source());
    int fired = 0;
    reactor.after(ms(0), [&] { ++fired; });
    reactor.after(ms(-5), [&] { ++fired; });

    EXPECT_EQ(reactor.runOnce(0), 2);
    EXPECT_EQ(fired, 2);
}

// Verifies a timer armed by a timer waits for the next iteration.
TEST(ReactorTimersTest, TimerArmingTimerWaits) {
    ManualClock clock;
    Reactor reactor(clock.source());
    int first = 0;
    int second = 0;
    reactor.after(ms(0), [&] {
        ++first;
        reactor.after(ms(0), [&] { ++second; });
    });

    EXPECT_EQ(reactor.runOnce(0), 1);
    EXPECT_TRUE(first == 1 && second == 0);

    EXPECT_EQ(reactor.runOnce(0), 1);
    EXPECT_EQ(second, 1);
}

// Verifies a timer can cancel another that is due in the same iteration.
TEST(ReactorTimersTest, TimerCancelsDueTimer) {
    ManualClock clock;
    Reactor reactor(clock.source());
    int fired = 0;
    Reactor::TimerId victim;
    reactor.after(ms(1), [&] {
        ++fired;
        reactor.cancelTimer(victim);
    });
    victim = reactor.after(ms(2), [&] { fired += 100; });

    clock.advance(ms(10));
    reactor.runOnce(0);

    EXPECT_EQ(fired, 1);
}

// Verifies a throwing timer leaves the remaining due timers queued.
TEST(ReactorTimersTest, ThrowingTimerKeepsRest) {
    ManualClock clock;
    Reactor reactor(clock.source());
    int ran = 0;
    reactor.after(ms(1), [] { throw std::runtime_error("boom"); });
    reactor.after(ms(2), [&] { ++ran; });
    clock.advance(ms(10));

    EXPECT_THROW((void)(reactor.runOnce(0)), std::runtime_error);
    EXPECT_EQ(ran, 0);

    EXPECT_EQ(reactor.runOnce(0), 1);
    EXPECT_EQ(ran, 1);
}

// Verifies an empty callback is rejected.
TEST(ReactorTimersTest, EmptyTimerIsRejected) {
    Reactor reactor;
    EXPECT_THROW((void)(reactor.after(ms(1), MoveOnlyFunction<void()>{})), std::invalid_argument);
}

// Verifies calling runOnce from inside a callback is refused, and harmless.
TEST(ReactorTimersTest, ReentrantRunIsRefused) {
    ManualClock clock;
    Reactor reactor(clock.source());
    bool refused = false;
    reactor.after(ms(0), [&] {
        try {
            reactor.runOnce(0);
        } catch (const std::logic_error&) {
            refused = true;
        }
    });

    reactor.runOnce(0);

    EXPECT_TRUE(refused);
    EXPECT_EQ(reactor.runOnce(0), 0); // The reactor is still usable.
}

// Verifies an unbounded wait ends when the next timer is due.
TEST(ReactorTimersTest, WaitIsCappedByTimer) {
    Reactor reactor;
    int fired = 0;
    const auto start = std::chrono::steady_clock::now();
    reactor.after(ms(30), [&] { ++fired; });

    reactor.runOnce(-1); // Would block forever without the timer.

    const auto elapsed = std::chrono::steady_clock::now() - start;
    EXPECT_EQ(fired, 1);
    EXPECT_TRUE(elapsed >= ms(30));
    EXPECT_TRUE(elapsed < ms(2000));
}

// Verifies a real-clock timer never fires before its deadline.
TEST(ReactorTimersTest, RealTimerNeverEarly) {
    Reactor reactor;
    const auto deadline = reactor.now() + ms(15);
    Reactor::Clock::time_point firedAt{};
    reactor.at(deadline, [&] { firedAt = Reactor::Clock::now(); });

    while (reactor.timerCount() > 0) {
        reactor.runOnce(1000);
    }

    EXPECT_TRUE(firedAt >= deadline);
}

// Verifies run() ends when a timer calls stop().
TEST(ReactorTimersTest, TimerStopsRunLoop) {
    Reactor reactor;
    int ticks = 0;
    reactor.after(ms(10), [&] {
        ++ticks;
        reactor.stop();
    });

    reactor.run();

    EXPECT_EQ(ticks, 1);
}
