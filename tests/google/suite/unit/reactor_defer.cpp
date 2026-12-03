// EventLoop::Reactor::defer test suite (GoogleTest).
//
// Coverage:
// - Deferred callbacks run on the next wait without blocking
// - They run after the events of that wait
// - A callback deferred from a deferred callback waits for the next wait
// - A throwing callback leaves the rest queued

#include <gtest/gtest.h>
#include <support/framework.h>

// clang-format off
#include <stdexcept> // std::invalid_argument, std::runtime_error — expected failures
#include <string>    // std::string — ordering log
// clang-format on

using namespace EventLoop;

// Verifies a deferred callback runs on the next wait, even an unbounded one.
TEST(ReactorDeferTest, DeferredRunsWithoutBlocking) {
    Reactor reactor;
    int calls = 0;
    reactor.defer([&] { ++calls; });

    EXPECT_EQ(reactor.runOnce(-1), 1); // Would block forever if it ignored the queue.
    EXPECT_EQ(calls, 1);
    EXPECT_EQ(reactor.runOnce(0), 0);
}

// Verifies deferred callbacks run after the events of the same wait.
TEST(ReactorDeferTest, DeferredRunsAfterEvents) {
    Reactor reactor;
    Pipe pipe = makePipe();
    std::string order;
    reactor.add(pipe.readEnd.get(), Event::Readable, [&](int fd, Event) {
        order += 'E';
        drain(fd);
    });
    reactor.defer([&] { order += 'D'; });
    writeByte(pipe.writeEnd.get());

    EXPECT_EQ(reactor.runOnce(1000), 2);
    EXPECT_EQ(order, "ED");
}

// Verifies work deferred by a deferred callback waits for the next wait.
TEST(ReactorDeferTest, RedeferredWaitsForNextWait) {
    Reactor reactor;
    int first = 0;
    int second = 0;
    reactor.defer([&] {
        ++first;
        reactor.defer([&] { ++second; });
    });

    EXPECT_EQ(reactor.runOnce(0), 1);
    EXPECT_EQ(first, 1);
    EXPECT_EQ(second, 0);

    EXPECT_EQ(reactor.runOnce(0), 1);
    EXPECT_EQ(second, 1);
}

// Verifies an empty callback is rejected.
TEST(ReactorDeferTest, EmptyDeferredIsRejected) {
    Reactor reactor;
    EXPECT_THROW((void)(reactor.defer(MoveOnlyFunction<void()>{})), std::invalid_argument);
}

// Verifies a throwing deferred callback leaves the remaining ones queued.
TEST(ReactorDeferTest, ThrowingDeferredKeepsRest) {
    Reactor reactor;
    int ran = 0;
    reactor.defer([] { throw std::runtime_error("boom"); });
    reactor.defer([&] { ++ran; });

    EXPECT_THROW((void)(reactor.runOnce(0)), std::runtime_error);
    EXPECT_EQ(ran, 0);

    EXPECT_EQ(reactor.runOnce(0), 1);
    EXPECT_EQ(ran, 1);
}
