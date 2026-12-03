// EventLoop::Socket lifetime test suite (GoogleTest).
//
// Coverage:
// - Destroying a Task suspended on a socket deregisters its operation
// - A Task that owns its Socket closes it when destroyed mid-read
// - Closing or destroying a Socket wakes pending operations with ECANCELED,
//   from the loop and never inline
// - Moving a Socket does not disturb an operation already waiting on it

#include <gtest/gtest.h>
#include <support/framework.h>

// clang-format off
#include <support/echo_harness.h> // echo::pumpUntil — test driving helper

#include <system_error>         // std::error_code, std::errc — checking how operations ended

#include <array>                // std::array — read buffers
#include <cstddef>              // std::byte — buffer element type
#include <span>                 // std::span — buffer views
#include <stdexcept>            // std::logic_error — release() from the wrong thread
#include <string_view>          // std::string_view — short literals
#include <thread>               // std::thread — the "other" thread
#include <sys/socket.h>         // socketpair — connected local pair
#include <unistd.h>             // ::read — direct peer inspection
// clang-format on

using namespace EventLoop;

struct SocketPair {
    Socket a;
    Socket b;
};

static SocketPair makePair(Reactor& reactor) {
    int fds[2];
    EXPECT_EQ(::socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, fds), 0);
    return SocketPair{Socket::adopt(reactor, UniqueFd(fds[0])),
                      Socket::adopt(reactor, UniqueFd(fds[1]))};
}

/// How a finished Task failed, or an empty code if it succeeded.
template <typename T> static std::error_code failureOf(Task<T>& task) {
    try {
        (void)task.result();
    } catch (const std::system_error& error) {
        return error.code();
    }
    return {};
}

static Task<std::size_t> readInto(Socket& socket, std::span<std::byte> buffer) {
    co_return co_await socket.read(buffer);
}

static Task<void> writeText(Socket& socket, std::string_view text) {
    co_await socket.writeAll(std::as_bytes(std::span(text)));
}

/// Owns its socket by value, as a connection handler would.
static Task<void> readOwned(Socket socket, bool& finished) {
    std::array<std::byte, 16> buffer;
    (void)co_await socket.read(buffer);
    finished = true;
}

// Verifies a destroyed reader leaves the socket usable for the next one.
TEST(SocketLifetimeTest, DestroyedReaderDeregisters) {
    Reactor reactor;
    SocketPair pair = makePair(reactor);
    std::array<std::byte, 16> buffer;
    {
        Task<std::size_t> reader = readInto(pair.b, buffer);
        reader.start();
        EXPECT_TRUE(!reader.done());
    } // Destroyed while suspended on b.

    syncWait(writeText(pair.a, "x"));
    reactor.runOnce(0); // The edge arrives; there is nobody to resume.

    // The slot is free again: a fresh reader gets the byte immediately.
    EXPECT_EQ(syncWait(readInto(pair.b, buffer)), 1);
}

// Verifies destroying a Task that owns its socket closes the connection.
TEST(SocketLifetimeTest, OwningTaskClosesSocket) {
    Reactor reactor;
    SocketPair pair = makePair(reactor);
    bool finished = false;
    {
        Task<void> handler = readOwned(std::move(pair.b), finished);
        handler.start();
        EXPECT_TRUE(!handler.done());
        EXPECT_EQ(reactor.size(), 2);
    } // The frame, its pending read and its Socket are destroyed.

    EXPECT_TRUE(!finished);
    EXPECT_EQ(reactor.size(), 1); // Only a remains registered.
    std::array<std::byte, 4> buffer;
    EXPECT_EQ(syncWait(readInto(pair.a, buffer)), 0); // The peer saw the close.
}

// Verifies closing a socket wakes a pending read with ECANCELED, from the loop.
TEST(SocketLifetimeTest, CloseCancelsPendingRead) {
    Reactor reactor;
    SocketPair pair = makePair(reactor);
    std::array<std::byte, 16> buffer;
    Task<std::size_t> reader = readInto(pair.b, buffer);
    reader.start();

    pair.b.close();
    EXPECT_TRUE(!reader.done()); // Not resumed inline from close().
    EXPECT_EQ(reactor.size(), 1);

    reactor.runOnce(0); // The wake, plus the peer's hang-up event.

    EXPECT_TRUE(reader.done());
    EXPECT_EQ(failureOf(reader), std::errc::operation_canceled);
}

// Verifies a pending read is woken, not leaked, when its Socket is destroyed.
TEST(SocketLifetimeTest, PendingReadWakesOnDestroy) {
    Reactor reactor;
    std::array<std::byte, 16> buffer;
    Task<std::size_t> reader;
    {
        SocketPair pair = makePair(reactor);
        reader = readInto(pair.b, buffer);
        reader.start();
    } // Both sockets destroyed with the read still pending.
    EXPECT_TRUE(!reader.done());
    EXPECT_EQ(reactor.size(), 0);

    reactor.runOnce(0);

    EXPECT_TRUE(reader.done());
    EXPECT_EQ(failureOf(reader), std::errc::operation_canceled);
}

// Verifies destroying the waiting Task before the wake is delivered is safe.
TEST(SocketLifetimeTest, DestroyedWaiterSkipsWake) {
    Reactor reactor;
    SocketPair pair = makePair(reactor);
    std::array<std::byte, 16> buffer;
    {
        Task<std::size_t> reader = readInto(pair.b, buffer);
        reader.start();
        pair.b.close(); // Wake queued, but the Task dies first.
    }

    reactor.runOnce(0); // The queued wake finds nobody waiting.
    EXPECT_EQ(reactor.size(), 1);
}

// Verifies a pending accept is woken when the listener goes away.
TEST(SocketLifetimeTest, PendingAcceptWakesOnDestroy) {
    Reactor reactor;
    Task<Socket> acceptor;
    {
        Socket listener = Socket::listen(reactor, Endpoint::loopback(0));
        acceptor = [](Socket& l) -> Task<Socket> { co_return co_await l.accept(); }(listener);
        acceptor.start();
        EXPECT_TRUE(!acceptor.done());
    }

    reactor.runOnce(0);

    EXPECT_TRUE(acceptor.done());
    EXPECT_EQ(failureOf(acceptor), std::errc::operation_canceled);
    EXPECT_EQ(reactor.size(), 0);
}

// Verifies moving a Socket does not disturb an operation already waiting.
TEST(SocketLifetimeTest, MoveKeepsPendingRead) {
    Reactor reactor;
    SocketPair pair = makePair(reactor);
    std::array<std::byte, 16> buffer;
    Task<std::size_t> reader = readInto(pair.b, buffer);
    reader.start();

    Socket moved = std::move(pair.b); // The reader still waits on the same state.
    syncWait(writeText(pair.a, "ok"));

    EXPECT_TRUE(echo::pumpUntil(reactor, [&] { return reader.done(); }));
    EXPECT_EQ(reader.result(), 2);
    EXPECT_TRUE(moved.valid());
}

// Verifies release() returns a usable, still-open descriptor and empties the socket.
TEST(SocketLifetimeTest, ReleaseReturnsOpenDescriptor) {
    Reactor reactor;
    SocketPair pair = makePair(reactor);

    UniqueFd fd = pair.b.release();

    EXPECT_TRUE(fd.valid());
    EXPECT_TRUE(!pair.b.valid());
    EXPECT_EQ(reactor.size(), 1); // Only a remains registered.

    syncWait(writeText(pair.a, "hi"));
    char buffer[4];
    EXPECT_EQ(::read(fd.get(), buffer, sizeof(buffer)), 2); // The descriptor still works.
}

// Verifies a read pending on a released socket is woken with ECANCELED.
TEST(SocketLifetimeTest, ReleaseCancelsPendingRead) {
    Reactor reactor;
    SocketPair pair = makePair(reactor);
    std::array<std::byte, 16> buffer;
    Task<std::size_t> reader = readInto(pair.b, buffer);
    reader.start();

    UniqueFd fd = pair.b.release();
    EXPECT_TRUE(!reader.done()); // Woken from the loop, not inline.
    reactor.runOnce(0);

    EXPECT_TRUE(reader.done());
    EXPECT_EQ(failureOf(reader), std::errc::operation_canceled);
    EXPECT_TRUE(fd.valid()); // The descriptor was handed over, not closed.
}

// Verifies a released descriptor can be adopted again.
TEST(SocketLifetimeTest, ReleasedDescriptorIsAdoptable) {
    Reactor reactor;
    SocketPair pair = makePair(reactor);
    UniqueFd fd = pair.b.release();

    Socket again = Socket::adopt(reactor, std::move(fd));
    syncWait(writeText(pair.a, "back"));
    std::array<std::byte, 16> buffer;

    EXPECT_EQ(syncWait(readInto(again, buffer)), 4);
}

// Verifies releasing an empty socket is a no-op and another thread is refused.
TEST(SocketLifetimeTest, ReleaseEdgeCases) {
    Reactor reactor;
    Socket empty;
    EXPECT_TRUE(!empty.release().valid());

    SocketPair pair = makePair(reactor);
    LoopThread loop(reactor);
    bool refused = false;
    std::thread other([&] {
        try {
            (void)pair.b.release();
        } catch (const std::logic_error&) {
            refused = true;
        }
    });
    other.join();

    EXPECT_TRUE(refused);
    EXPECT_TRUE(pair.b.valid()); // Nothing was taken.
}
