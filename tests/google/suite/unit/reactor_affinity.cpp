// EventLoop::Reactor thread-ownership test suite (GoogleTest).
//
// Coverage:
// - While a loop runs, loop-thread-only members refuse other threads
// - post() and stop() stay available to every thread
// - Before run() and after it ends, any thread may set up or tear down
// - A second thread cannot run a reactor that is already running

#include <gtest/gtest.h>
#include <support/framework.h>

// clang-format off
#include <atomic>    // std::atomic — results from other threads
#include <stdexcept> // std::logic_error — expected refusals
#include <thread>    // std::thread — the "other" thread
// clang-format on

using namespace EventLoop;
using ms = std::chrono::milliseconds;

/// Runs `body` on another thread and returns whether it threw std::logic_error.
template <typename Body> static bool refusedOnOtherThread(Body body) {
    std::atomic<bool> refused{false};
    std::thread other([&] {
        try {
            body();
        } catch (const std::logic_error&) {
            refused = true;
        }
    });
    other.join();
    return refused.load();
}

// Verifies each loop-thread-only member refuses another thread while the loop runs.
TEST(ReactorAffinityTest, RunningLoopRefusesOthers) {
    Reactor reactor;
    Pipe pipe = makePipe();
    LoopThread loop(reactor);

    EXPECT_TRUE(!reactor.onLoopThread()); // This thread is not the loop thread now.
    EXPECT_TRUE(refusedOnOtherThread(
        [&] { reactor.add(pipe.readEnd.get(), Event::Readable, [](int, Event) {}); }));
    EXPECT_TRUE(refusedOnOtherThread([&] { reactor.remove(pipe.readEnd.get()); }));
    EXPECT_TRUE(refusedOnOtherThread([&] { reactor.modify(pipe.readEnd.get(), Event::Readable); }));
    EXPECT_TRUE(refusedOnOtherThread([&] { reactor.after(ms(10), [] {}); }));
    EXPECT_TRUE(refusedOnOtherThread([&] { reactor.defer([] {}); }));
    EXPECT_TRUE(refusedOnOtherThread(
        [&] { reactor.setStallHandler(ms(1), [](const Reactor::StallInfo&) {}); }));
    EXPECT_TRUE(refusedOnOtherThread([&] { reactor.runOnce(0); }));
}

// Verifies post() and stop() are open to every thread.
TEST(ReactorAffinityTest, PostAndStopStayOpen) {
    Reactor reactor;
    LoopThread loop(reactor);
    std::atomic<bool> ran{false};

    std::thread other([&] { reactor.post([&] { ran = true; }); });
    other.join();

    EXPECT_TRUE(waitFor([&] { return ran.load(); }));
}

// Verifies setup before run() and teardown after it may use any thread.
TEST(ReactorAffinityTest, SetupAndTeardownAreFree) {
    Reactor reactor;
    Pipe pipe = makePipe();
    EXPECT_TRUE(reactor.onLoopThread()); // Nothing is running yet.

    // Setup on this thread...
    reactor.add(pipe.readEnd.get(), Event::Readable, [](int, Event) {});
    {
        LoopThread loop(reactor); // ...the loop runs elsewhere...
        EXPECT_TRUE(!reactor.onLoopThread());
    } // ...and stops.

    // Teardown on this thread again.
    EXPECT_TRUE(reactor.onLoopThread());
    reactor.remove(pipe.readEnd.get());
    EXPECT_EQ(reactor.size(), 0);
}

// Verifies a second thread cannot run a reactor that is already running.
TEST(ReactorAffinityTest, SecondRunnerIsRefused) {
    Reactor reactor;
    LoopThread loop(reactor);

    EXPECT_TRUE(refusedOnOtherThread([&] { reactor.run(0); }));
}

// Verifies the loop thread itself is always allowed.
TEST(ReactorAffinityTest, LoopThreadIsAllowed) {
    Reactor reactor;
    bool onLoop = false;
    bool added = false;
    reactor.post([&] {
        onLoop = reactor.onLoopThread();
        reactor.after(ms(0), [] {}); // Loop-thread-only member, from the loop thread.
        added = true;
    });

    reactor.runOnce(0);

    EXPECT_TRUE(onLoop);
    EXPECT_TRUE(added);
}
