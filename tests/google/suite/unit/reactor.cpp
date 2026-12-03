// EventLoop::Reactor test suite (GoogleTest).
//
// Coverage:
// - Registration, modification and removal of descriptors
// - Dispatch of readiness events with the reported flags
// - Level- vs edge-triggered delivery
// - Callbacks that mutate the reactor while it dispatches
// - Error handling for invalid registrations
// - stop()/run() control flow

// clang-format off
#include <gtest/gtest.h>
#include <support/framework.h>

#include <system_error> // std::system_error — expected from bad registrations
#include <stdexcept>    // std::invalid_argument — expected from an empty callback
// clang-format on

using namespace EventLoop;

// Verifies a readable descriptor dispatches with the Readable flag.
TEST(ReactorTest, AddDispatchesReadableEvent) {
    Reactor reactor;
    Pipe pipe = makePipe();
    int seenFd = -1;
    Event seen = Event::None;
    reactor.add(pipe.readEnd.get(), Event::Readable, [&](int fd, Event ready) {
        seenFd = fd;
        seen = ready;
    });

    writeByte(pipe.writeEnd.get());

    EXPECT_EQ(reactor.runOnce(1000), 1);
    EXPECT_EQ(seenFd, pipe.readEnd.get());
    EXPECT_TRUE(has(seen, Event::Readable));
}

// Verifies polling an idle reactor dispatches nothing.
TEST(ReactorTest, IdlePollDispatchesNothing) {
    Reactor reactor;
    Pipe pipe = makePipe();
    int calls = 0;
    reactor.add(pipe.readEnd.get(), Event::Readable, [&](int, Event) { ++calls; });

    EXPECT_EQ(reactor.runOnce(0), 0);
    EXPECT_EQ(calls, 0);
}

// Verifies level-triggered delivery repeats while data stays unread.
TEST(ReactorTest, LevelRedeliversUnreadData) {
    Reactor reactor;
    Pipe pipe = makePipe();
    int calls = 0;
    reactor.add(pipe.readEnd.get(), Event::Readable, [&](int, Event) { ++calls; });

    writeByte(pipe.writeEnd.get());

    EXPECT_EQ(reactor.runOnce(1000), 1);
    EXPECT_EQ(reactor.runOnce(0), 1);
    EXPECT_EQ(calls, 2);
}

// Verifies edge-triggered delivery fires once per readiness change.
TEST(ReactorTest, EdgeDeliversOnceOnly) {
    Reactor reactor;
    Pipe pipe = makePipe();
    int calls = 0;
    reactor.add(pipe.readEnd.get(), Event::Readable | Event::Edge, [&](int, Event) { ++calls; });

    writeByte(pipe.writeEnd.get());
    EXPECT_EQ(reactor.runOnce(1000), 1);
    EXPECT_EQ(reactor.runOnce(0), 0); // Unread data does not re-trigger an edge.

    drain(pipe.readEnd.get());
    writeByte(pipe.writeEnd.get());
    EXPECT_EQ(reactor.runOnce(1000), 1); // A fresh arrival is a fresh edge.
    EXPECT_EQ(calls, 2);
}

// Verifies modify() switches the interest of a registered descriptor.
TEST(ReactorTest, ModifyChangesInterestSet) {
    Reactor reactor;
    Pipe pipe = makePipe();
    int calls = 0;
    reactor.add(pipe.writeEnd.get(), Event::Writable, [&](int, Event) { ++calls; });

    EXPECT_EQ(reactor.runOnce(1000), 1); // A fresh pipe is writable.

    reactor.modify(pipe.writeEnd.get(), Event::Readable); // A write end is never readable.
    EXPECT_EQ(reactor.runOnce(0), 0);
    EXPECT_EQ(calls, 1);
}

// Verifies a removed descriptor receives no further events.
TEST(ReactorTest, RemoveStopsEventDelivery) {
    Reactor reactor;
    Pipe pipe = makePipe();
    int calls = 0;
    reactor.add(pipe.readEnd.get(), Event::Readable, [&](int, Event) { ++calls; });
    writeByte(pipe.writeEnd.get());

    reactor.remove(pipe.readEnd.get());

    EXPECT_TRUE(!reactor.contains(pipe.readEnd.get()));
    EXPECT_EQ(reactor.size(), 0);
    EXPECT_EQ(reactor.runOnce(0), 0);
    EXPECT_EQ(calls, 0);
}

// Verifies removing an unknown descriptor is a harmless no-op.
TEST(ReactorTest, RemoveUnknownFdIgnored) {
    Reactor reactor;
    reactor.remove(12345);
    EXPECT_EQ(reactor.size(), 0);
}

// Verifies a descriptor can be removed after it was already closed.
TEST(ReactorTest, RemoveAfterCloseWorks) {
    Reactor reactor;
    Pipe pipe = makePipe();
    const int fd = pipe.readEnd.get();
    reactor.add(fd, Event::Readable, [](int, Event) {});

    pipe.readEnd.reset(); // Closed first; the kernel drops it from epoll.
    reactor.remove(fd);

    EXPECT_TRUE(!reactor.contains(fd));
}

// Verifies invalid registrations are rejected with the right errors.
TEST(ReactorTest, AddRejectsBadInput) {
    Reactor reactor;
    Pipe pipe = makePipe();
    const int fd = pipe.readEnd.get();
    reactor.add(fd, Event::Readable, [](int, Event) {});

    EXPECT_THROW((void)(reactor.add(fd, Event::Readable, [](int, Event) {})), std::system_error);
    EXPECT_THROW((void)(reactor.add(-1, Event::Readable, [](int, Event) {})), std::system_error);
    EXPECT_THROW((void)(reactor.add(pipe.writeEnd.get(), Event::Readable, Reactor::Callback{})),
                 std::invalid_argument);
    EXPECT_THROW((void)(reactor.modify(9999, Event::Readable)), std::system_error);
    EXPECT_EQ(reactor.size(), 1);
}

// Verifies a callback can remove its own registration safely.
TEST(ReactorTest, CallbackRemovesItself) {
    Reactor reactor;
    Pipe pipe = makePipe();
    int calls = 0;
    reactor.add(pipe.readEnd.get(), Event::Readable, [&](int fd, Event) {
        ++calls;
        reactor.remove(fd);
    });
    writeByte(pipe.writeEnd.get());

    EXPECT_EQ(reactor.runOnce(1000), 1);
    EXPECT_TRUE(!reactor.contains(pipe.readEnd.get()));
    EXPECT_EQ(reactor.runOnce(0), 0);
    EXPECT_EQ(calls, 1);
}

// Verifies a callback that removes another fd suppresses its event.
TEST(ReactorTest, CallbackRemovesOtherFd) {
    Reactor reactor;
    Pipe a = makePipe();
    Pipe b = makePipe();
    const int fdA = a.readEnd.get();
    const int fdB = b.readEnd.get();
    int calls = 0;
    // Whichever fires first removes the other, so exactly one call happens
    // regardless of the order the kernel reports the two events in.
    auto handler = [&](int fd, Event) {
        ++calls;
        reactor.remove(fd == fdA ? fdB : fdA);
    };
    reactor.add(fdA, Event::Readable, handler);
    reactor.add(fdB, Event::Readable, handler);
    writeByte(a.writeEnd.get());
    writeByte(b.writeEnd.get());

    EXPECT_EQ(reactor.runOnce(1000), 1);
    EXPECT_EQ(calls, 1);
}

// Verifies a callback can register a new descriptor while dispatching.
TEST(ReactorTest, CallbackAddsNewFd) {
    Reactor reactor;
    Pipe first = makePipe();
    Pipe second = makePipe();
    int secondCalls = 0;
    reactor.add(first.readEnd.get(), Event::Readable, [&](int fd, Event) {
        reactor.remove(fd);
        reactor.add(second.readEnd.get(), Event::Readable, [&](int, Event) { ++secondCalls; });
    });
    writeByte(first.writeEnd.get());
    writeByte(second.writeEnd.get());

    EXPECT_EQ(reactor.runOnce(1000), 1);
    EXPECT_EQ(reactor.runOnce(1000), 1);
    EXPECT_EQ(secondCalls, 1);
}

// Verifies stop() from a callback ends run().
TEST(ReactorTest, StopEndsRunLoop) {
    Reactor reactor;
    Pipe pipe = makePipe();
    int calls = 0;
    reactor.add(pipe.readEnd.get(), Event::Readable, [&](int fd, Event) {
        ++calls;
        drain(fd);
        reactor.stop();
    });
    writeByte(pipe.writeEnd.get());

    reactor.run(1000);

    EXPECT_EQ(calls, 1);
}

// Verifies an exception from a callback leaves the reactor usable.
TEST(ReactorTest, ThrowingCallbackKeepsReactor) {
    Reactor reactor;
    Pipe pipe = makePipe();
    int calls = 0;
    reactor.add(pipe.readEnd.get(), Event::Readable, [&](int fd, Event) {
        ++calls;
        drain(fd);
        if (calls == 1) {
            throw std::runtime_error("boom");
        }
    });

    writeByte(pipe.writeEnd.get());
    EXPECT_THROW((void)(reactor.runOnce(1000)), std::runtime_error);

    writeByte(pipe.writeEnd.get());
    EXPECT_EQ(reactor.runOnce(1000), 1);
    EXPECT_EQ(calls, 2);
}
