// Shared fixtures for the EventLoop benchmark suites: a controllable
// clock, non-blocking pipes and a connected socket pair. No real
// network, no real waiting: every cost measured through these is
// EventLoop's own.
//
// Simplifications (deliberate, for benchmarking only):
// - FakeClock only moves when told to, so timers fire exactly when the
//   benchmark advances it and nothing ever sleeps.
// - Pipes and socket pairs are local descriptors, so a "ready" event
//   costs one syscall, not a network round trip.

#pragma once

// clang-format off
#include <EventLoop/EventLoop.h>  // Reactor, UniqueFd, Socket — the types being fixtured

#include <cerrno>                 // errno — syscall failures
#include <chrono>                 // std::chrono::milliseconds — clock arithmetic
#include <fcntl.h>                // O_NONBLOCK, O_CLOEXEC — pipe flags
#include <sys/socket.h>           // socketpair — a connected local pair
#include <system_error>           // std::system_error — fixture setup failures
#include <unistd.h>               // pipe2, read, write — pipe I/O
// clang-format on

namespace EventLoopBench {

using namespace EventLoop;

// A clock the benchmark moves by hand. Hand its source() to the
// Reactor constructor; time only passes when advance() is called.
class FakeClock {
  public:
    // Current fake time.
    [[nodiscard]] Reactor::Clock::time_point now() const noexcept {
        return now_;
    }

    // Moves fake time forward.
    void advance(std::chrono::milliseconds amount) noexcept {
        now_ += amount;
    }

    // A time source for the Reactor constructor.
    [[nodiscard]] Reactor::ClockSource source() {
        return [this] { return now_; };
    }

  private:
    // Far from the epoch so subtracting never underflows.
    Reactor::Clock::time_point now_{std::chrono::hours(1000)};
};

// Both ends of a non-blocking pipe.
struct Pipe {
    UniqueFd readEnd;
    UniqueFd writeEnd;
};

// Creates a non-blocking pipe.
inline Pipe makePipe() {
    int fds[2];
    if (::pipe2(fds, O_NONBLOCK | O_CLOEXEC) != 0)
        throw std::system_error(errno, std::generic_category(), "pipe2");
    return Pipe{UniqueFd(fds[0]), UniqueFd(fds[1])};
}

// Writes one byte so the read end becomes readable.
inline void writeByte(int fd) {
    const char byte = 'x';
    (void)::write(fd, &byte, 1);
}

// Reads and discards everything currently in the pipe.
inline void drain(int fd) {
    char buffer[64];
    while (::read(fd, buffer, sizeof(buffer)) > 0) {
    }
}

// Two connected sockets registered with the same Reactor.
struct SocketPair {
    Socket a;
    Socket b;
};

// Creates a connected pair and adopts both ends into `reactor`.
inline SocketPair makeSocketPair(Reactor& reactor) {
    int fds[2];
    if (::socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, fds) != 0)
        throw std::system_error(errno, std::generic_category(), "socketpair");
    return SocketPair{Socket::adopt(reactor, UniqueFd(fds[0])),
                      Socket::adopt(reactor, UniqueFd(fds[1]))};
}

} // namespace EventLoopBench
