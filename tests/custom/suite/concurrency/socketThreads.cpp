// EventLoop::Socket cross-thread behaviour.
//
// Coverage:
// - Closing or destroying a Socket from a thread that does not own its loop
//   is handed to the loop and wakes pending operations there
// - Awaiting a socket operation from the wrong thread is refused

#include <support/framework.h>

// clang-format off
#include <array>        // std::array — read buffer
#include <atomic>       // std::atomic — outcome recorded by the loop thread
#include <cstddef>      // std::byte — buffer element
#include <span>         // std::span — buffer view
#include <stdexcept>    // std::logic_error — expected refusal
#include <sys/socket.h> // socketpair — connected local pair
#include <system_error> // std::errc, std::system_error — classifying how the read ended
// clang-format on

using namespace EventLoop;
using ms = std::chrono::milliseconds;

struct SocketPair {
    Socket a;
    Socket b;
};

static SocketPair makePair(Reactor& reactor) {
    int fds[2];
    CHK(::socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, fds) == 0);
    return SocketPair{Socket::adopt(reactor, UniqueFd(fds[0])),
                      Socket::adopt(reactor, UniqueFd(fds[1]))};
}

/// Records how a read ended into an atomic, because the loop thread resumes it.
/// 0 = pending, 1 = data, 2 = EOF, 3 = ECANCELED, 4 = other failure.
static Task<void> readAndRecord(Socket& socket, std::span<std::byte> buffer,
                                std::atomic<int>& outcome) {
    try {
        const std::size_t count = co_await socket.read(buffer);
        outcome = count == 0 ? 2 : 1;
    } catch (const std::system_error& error) {
        outcome = error.code() == std::errc::operation_canceled ? 3 : 4;
    }
}

static Task<std::size_t> readOnce(Socket& socket, std::span<std::byte> buffer) {
    co_return co_await socket.read(buffer);
}

// Verifies closing a socket from a non-loop thread is handed to the loop.
static void close_from_other_thread() {
    Reactor reactor;
    SocketPair pair = makePair(reactor);
    std::array<std::byte, 16> buffer;
    std::atomic<int> outcome{0};
    Task<void> reader = readAndRecord(pair.b, buffer, outcome);
    reader.start(); // Suspended on b, before the loop runs.

    {
        LoopThread loop(reactor);
        pair.b.close(); // This thread does not own the loop: the teardown is posted to it.
        CHK(waitFor([&] { return outcome.load() != 0; }));
    }

    CHK(outcome.load() == 3); // Woken with ECANCELED, on the loop thread.
}

// Verifies destroying a socket from a non-loop thread is also handed over.
static void destroy_from_other_thread() {
    Reactor reactor;
    std::array<std::byte, 16> buffer;
    std::atomic<int> outcome{0};
    SocketPair pair = makePair(reactor);
    Task<void> reader = readAndRecord(pair.b, buffer, outcome);
    reader.start();

    {
        LoopThread loop(reactor);
        Socket doomed = std::move(pair.b);
        doomed = Socket{}; // Destroys the old socket here, off the loop thread.
        CHK(waitFor([&] { return outcome.load() != 0; }));
    }

    CHK(outcome.load() == 3);
}

// Verifies a suspension from a thread that does not own the loop is refused.
static void wrong_thread_await_is_refused() {
    Reactor reactor;
    SocketPair pair = makePair(reactor);
    std::array<std::byte, 16> buffer;
    LoopThread loop(reactor);

    // No data is waiting, so the read has to suspend, and suspending
    // registers it with a loop this thread does not own.
    CHK_THROWS(syncWait(readOnce(pair.b, buffer)), std::logic_error);
}

static void run_tests() {
    RUN(close_from_other_thread);
    RUN(destroy_from_other_thread);
    RUN(wrong_thread_await_is_refused);
}

REGISTER_TEST_SUITE();
