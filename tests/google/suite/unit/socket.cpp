// EventLoop::Socket test suite (GoogleTest).
//
// Coverage:
// - read/write/writeAll: immediate completion, suspension and resumption
// - EOF, errors, empty sockets and bad arguments
// - One waiter per direction, reader and writer running together
// - accept() and connect()
// - Fairness: a socket cannot monopolise the loop

#include <gtest/gtest.h>
#include <support/framework.h>

// clang-format off
#include <support/echo_harness.h> // echo::pumpUntil, echo::makePayload — test driving helpers

#include <array>                // std::array — read buffers
#include <cstddef>              // std::byte — buffer element type
#include <span>                 // std::span — buffer views
#include <stdexcept>            // std::invalid_argument, std::logic_error — expected failures
#include <string>               // std::string — payloads
#include <string_view>          // std::string_view — short literals
#include <system_error>         // std::system_error — expected failures
#include <sys/socket.h>         // socketpair — connected local pair
#include <unistd.h>             // ::read — draining a peer directly
// clang-format on

using namespace EventLoop;

/// Two connected, registered stream sockets.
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

static Task<std::size_t> readInto(Socket& socket, std::span<std::byte> buffer) {
    co_return co_await socket.read(buffer);
}

static Task<void> writeText(Socket& socket, std::string_view text) {
    co_await socket.writeAll(std::as_bytes(std::span(text)));
}

static Task<std::size_t> writeSome(Socket& socket, std::string_view text) {
    co_return co_await socket.write(std::as_bytes(std::span(text)));
}

static std::string_view asText(std::span<const std::byte> bytes) {
    return {reinterpret_cast<const char*>(bytes.data()), bytes.size()};
}

// Verifies data written earlier is read back without suspending.
TEST(SocketTest, ReadCompletesImmediatelyWithData) {
    Reactor reactor;
    SocketPair pair = makePair(reactor);
    std::array<std::byte, 64> buffer;

    syncWait(writeText(pair.a, "hello"));
    const std::size_t count = syncWait(readInto(pair.b, buffer));

    EXPECT_EQ(count, 5);
    EXPECT_EQ(asText(std::span(buffer).first(count)), "hello");
}

// Verifies a read with no data suspends and is resumed when data arrives.
TEST(SocketTest, ReadSuspendsUntilDataArrives) {
    Reactor reactor;
    SocketPair pair = makePair(reactor);
    std::array<std::byte, 64> buffer;

    Task<std::size_t> reader = readInto(pair.b, buffer);
    reader.start();
    EXPECT_TRUE(!reader.done());

    syncWait(writeText(pair.a, "later"));

    EXPECT_TRUE(echo::pumpUntil(reactor, [&] { return reader.done(); }));
    const std::size_t count = reader.result();
    EXPECT_EQ(asText(std::span(buffer).first(count)), "later");
}

// Verifies a read on a closed peer reports end of stream.
TEST(SocketTest, ReadReturnsZeroAtEof) {
    Reactor reactor;
    SocketPair pair = makePair(reactor);
    std::array<std::byte, 16> buffer;

    pair.a.close();

    EXPECT_EQ(syncWait(readInto(pair.b, buffer)), 0);
}

// Verifies a suspended read is resumed with EOF when the peer closes.
TEST(SocketTest, SuspendedReadSeesEof) {
    Reactor reactor;
    SocketPair pair = makePair(reactor);
    std::array<std::byte, 16> buffer;
    Task<std::size_t> reader = readInto(pair.b, buffer);
    reader.start();
    EXPECT_TRUE(!reader.done());

    pair.a.close();

    EXPECT_TRUE(echo::pumpUntil(reactor, [&] { return reader.done(); }));
    EXPECT_EQ(reader.result(), 0);
}

// Verifies shutdownWrite() delivers EOF while the other direction stays open.
TEST(SocketTest, ShutdownWriteSignalsEof) {
    Reactor reactor;
    SocketPair pair = makePair(reactor);
    std::array<std::byte, 16> buffer;

    pair.a.shutdownWrite();

    EXPECT_EQ(syncWait(readInto(pair.b, buffer)), 0);
    syncWait(writeText(pair.b, "still open")); // b can still send to a.
    EXPECT_EQ(syncWait(readInto(pair.a, buffer)), 10);
}

// Verifies bad arguments and empty sockets fail loudly.
TEST(SocketTest, BadUsesAreReported) {
    Reactor reactor;
    SocketPair pair = makePair(reactor);
    std::array<std::byte, 16> buffer;

    EXPECT_THROW((void)(pair.a.read({})), std::invalid_argument);

    Socket empty;
    EXPECT_TRUE(!empty.valid());
    EXPECT_THROW((void)(syncWait(readInto(empty, buffer))), std::system_error);
    EXPECT_THROW((void)(empty.shutdown(SHUT_WR)), std::system_error);
    EXPECT_THROW((void)(empty.localEndpoint()), std::system_error);
}

// Verifies write() reports how much the socket took.
TEST(SocketTest, WriteReportsBytesTaken) {
    Reactor reactor;
    SocketPair pair = makePair(reactor);

    EXPECT_EQ(syncWait(writeSome(pair.a, "abcdef")), 6);
}

// Verifies a second waiter in the same direction is rejected.
TEST(SocketTest, SecondReaderIsRejected) {
    Reactor reactor;
    SocketPair pair = makePair(reactor);
    std::array<std::byte, 16> first;
    std::array<std::byte, 16> second;
    Task<std::size_t> waiting = readInto(pair.b, first);
    waiting.start();

    EXPECT_THROW((void)(syncWait(readInto(pair.b, second))), std::logic_error);
    EXPECT_TRUE(!waiting.done()); // The first reader is unaffected.
}

// Verifies one coroutine reading and another writing on a socket both proceed.
TEST(SocketTest, ReaderAndWriterCoexist) {
    Reactor reactor;
    SocketPair pair = makePair(reactor);
    std::array<std::byte, 16> buffer;
    Task<std::size_t> reader = readInto(pair.a, buffer); // Waits to read on a.
    reader.start();

    syncWait(writeText(pair.a, "out")); // Writing on a meanwhile is fine.

    EXPECT_TRUE(!reader.done());
    syncWait(writeText(pair.b, "in"));
    EXPECT_TRUE(echo::pumpUntil(reactor, [&] { return reader.done(); }));
    EXPECT_EQ(reader.result(), 2);
}

// Verifies writeAll suspends on a full socket, keeps its progress, and finishes.
TEST(SocketTest, WriteAllSurvivesFullBuffer) {
    Reactor reactor;
    SocketPair pair = makePair(reactor);
    const std::string payload = echo::makePayload(8 * 1024 * 1024);

    Task<void> writer = writeText(pair.a, payload);
    writer.start();
    EXPECT_TRUE(!writer.done()); // Far more than the kernel buffers hold.

    std::string received;
    char chunk[65536];
    for (int i = 0; i < 20000 && !(writer.done() && received.size() == payload.size()); ++i) {
        reactor.runOnce(1);
        for (;;) {
            const ssize_t n = ::read(pair.b.fd(), chunk, sizeof(chunk));
            if (n <= 0) {
                break;
            }
            received.append(chunk, static_cast<std::size_t>(n));
        }
    }

    EXPECT_TRUE(writer.done());
    EXPECT_EQ(received.size(), payload.size());
    EXPECT_EQ(received, payload);
}

static Task<Socket> acceptOne(Socket& listener) {
    co_return co_await listener.accept();
}

// Verifies accept() waits for a connection and returns a usable socket.
TEST(SocketTest, AcceptWaitsForConnection) {
    Reactor reactor;
    Socket listener = Socket::listen(reactor, Endpoint::loopback(0));
    EXPECT_NE(listener.localEndpoint().port(), 0);

    Task<Socket> acceptor = acceptOne(listener);
    acceptor.start();
    EXPECT_TRUE(!acceptor.done());

    UniqueFd client = echo::connectClient(listener.localEndpoint().port());

    EXPECT_TRUE(echo::pumpUntil(reactor, [&] { return acceptor.done(); }));
    Socket accepted = acceptor.result();
    EXPECT_TRUE(accepted.valid());
    EXPECT_EQ(accepted.localEndpoint().family(), AF_INET);
}

// Verifies connect() reaches a listener and both ends can talk.
TEST(SocketTest, ConnectReachesListener) {
    Reactor reactor;
    Socket listener = Socket::listen(reactor, Endpoint::loopback(0));

    Task<Socket> connecting = Socket::connect(reactor, listener.localEndpoint());
    connecting.start();
    Task<Socket> accepting = acceptOne(listener);
    accepting.start();

    EXPECT_TRUE(echo::pumpUntil(reactor, [&] { return connecting.done() && accepting.done(); }));
    Socket client = connecting.result();
    Socket server = accepting.result();

    std::array<std::byte, 16> buffer;
    syncWait(writeText(client, "ping"));
    EXPECT_TRUE(
        echo::pumpUntil(reactor, [&] { return true; })); // No-op: the data is already there.
    EXPECT_EQ(syncWait(readInto(server, buffer)), 4);
}

// Verifies connecting to a closed port fails with a system_error.
TEST(SocketTest, ConnectRefusedIsReported) {
    Reactor reactor;
    Endpoint closedPort;
    {
        Socket listener = Socket::listen(reactor, Endpoint::loopback(0));
        closedPort = listener.localEndpoint();
    } // Closed: nothing listens on this port any more.

    Task<Socket> connecting = Socket::connect(reactor, closedPort);
    connecting.start();

    EXPECT_TRUE(echo::pumpUntil(reactor, [&] { return connecting.done(); }));
    EXPECT_THROW((void)(connecting.result()), std::system_error);
}

static Task<void> readManyTimes(Socket& socket, int count, int& reads) {
    std::array<std::byte, 1> buffer;
    for (int i = 0; i < count; ++i) {
        (void)co_await socket.read(buffer);
        ++reads;
    }
}

// Verifies a socket that is always ready yields to the loop instead of hogging it.
TEST(SocketTest, AlwaysReadySocketYields) {
    Reactor reactor;
    SocketPair hog = makePair(reactor);
    SocketPair other = makePair(reactor);
    syncWait(writeText(hog.a, std::string(2000, 'x'))); // 2000 bytes: always readable.

    std::array<std::byte, 8> buffer;
    Task<std::size_t> bystander = readInto(other.b, buffer);
    bystander.start();                  // Waits for data on a different socket.
    syncWait(writeText(other.a, "hi")); // Its data is now pending in the reactor.

    int reads = 0;
    Task<void> reader = readManyTimes(hog.b, 1000, reads);
    reader.start();

    // The hog gave up the loop after its fair share instead of finishing all 1000.
    EXPECT_TRUE(reads > 0 && reads < 100);
    EXPECT_TRUE(!reader.done());

    reactor.runOnce(0); // One loop turn: the bystander gets served, the hog advances a bit.
    EXPECT_TRUE(bystander.done());
    EXPECT_TRUE(reads < 1000);

    EXPECT_TRUE(echo::pumpUntil(reactor, [&] { return reader.done(); }));
    EXPECT_EQ(reads, 1000);
}
