// ============================================================
// fuzz/fuzz_socket_ops.cpp
//
// Operation-sequence fuzzer for the socket layer under the Reactor.
//
// The fuzzer's bytes become a stream of operations on two connected
// sockets (a socketpair) that share one Reactor running on a fake
// clock. Operations start reads, partial writes and writeAll calls
// (some with a time limit, `.within()`), destroy a task while it is
// suspended, close either socket, shut a direction down, move a socket
// (with operations pending on it), advance the clock, and run the loop.
// A second waiter in one direction is started on purpose: the library
// must reject it with std::logic_error, never corrupt anything.
//
// What is checked, after every operation so a failure localizes to the
// call that broke it:
//
//   - nothing crashes and no sanitizer fires (the point of running this
//     under ASan/UBSan: every destroy-mid-suspend and close-while-pending
//     path is exercised)
//   - stream integrity: every byte a reader receives equals the byte the
//     pattern puts at that absolute position in the stream, so data is
//     never lost, duplicated, reordered or corrupted (checked until a
//     writer is cancelled mid-write, after which the stream's offset is
//     no longer known and that direction is only checked for "no more
//     bytes than were ever offered")
//   - a time limit never fires early: an operation that failed with
//     ETIMEDOUT had been suspended for at least its limit on the fake
//     clock
//   - a time limit is never missed: after a loop pass, no still-pending
//     operation is past its limit
//   - no other unexpected failure: errors are only ETIMEDOUT, ECANCELED,
//     EPIPE/ECONNRESET (peer gone), EBADF (the socket was already
//     closed), or std::logic_error (rejected misuse)
//   - at the end, once every task is destroyed and both sockets are
//     closed, the Reactor holds no registrations and no timers: every
//     awaitable deregistered itself
//
// Deliberately NOT covered here: real time (the clock is only what the
// harness says it is), connect()/accept()/listening sockets, multiple
// threads, and TCP (a socketpair has no network). Those are covered by
// tests/ and the other harnesses.
// ============================================================

#include <EventLoop/Fd.h>      // UniqueFd — owning descriptor handed to Socket::adopt
#include <EventLoop/Reactor.h> // Reactor — the loop under test
#include <EventLoop/Socket.h>  // Socket — the layer under test
#include <EventLoop/Task.h>    // Task — operations run as tasks that can be destroyed mid-suspend

// clang-format off
#include <array>        // std::array — the pair of sockets
#include <cerrno>       // ECANCELED, ETIMEDOUT, EPIPE, ECONNRESET, EBADF — expected failures
#include <chrono>       // std::chrono — the fake clock
#include <cstddef>      // std::size_t, std::byte — sizes and buffers
#include <cstdint>      // std::uint8_t — fuzzer input
#include <cstdio>       // std::fprintf — reporting a broken invariant
#include <cstdlib>      // std::abort — reporting a broken invariant
#include <memory>       // std::unique_ptr — stable slots for operation results
#include <span>         // std::span — buffers handed to the awaitables
#include <stdexcept>    // std::logic_error — rejected misuse
#include <system_error> // std::system_error — failures thrown at co_await
#include <utility>      // std::move, std::swap — socket moves
#include <vector>       // std::vector — tasks and slots

#include <sys/socket.h> // socketpair
#include <unistd.h>     // close
// clang-format on

namespace {

using namespace EventLoop;
using ms = std::chrono::milliseconds;
using Clock = std::chrono::steady_clock;

// The input being run, kept so a failure can print it: CI logs do not keep the crash file.
const std::uint8_t* gInput = nullptr;
std::size_t gInputSize = 0;

// Reports a violated invariant and aborts, so the fuzzer saves the input. The input is also
// printed as hex, because a CI log may be the only place it survives: turn it back into a file
// with `xxd -r -p`, then run the fuzzer binary on that file.
[[noreturn]] void fail(const char* expression, int line) {
    std::fprintf(stderr, "fuzz_socket_ops: invariant violated at line %d: %s\n", line, expression);
    std::fprintf(stderr, "fuzz_socket_ops: input (%zu bytes, hex): ", gInputSize);
    for (std::size_t i = 0; i < gInputSize; ++i) {
        std::fprintf(stderr, "%02x", gInput[i]);
    }
    std::fprintf(stderr, "\n");
    std::abort();
}

#define REQUIRE(condition)                                                                         \
    do {                                                                                           \
        if (!(condition)) {                                                                        \
            fail(#condition, __LINE__);                                                            \
        }                                                                                          \
    } while (false)

// The byte the stream carries at absolute position @p offset.
constexpr std::byte pattern(std::size_t offset) {
    return static_cast<std::byte>((offset * 7 + 3) & 0xff);
}

// How an operation ended.
enum class Outcome : std::uint8_t { Pending, Finished, TimedOut, Cancelled, PeerGone, Misuse };

// One operation's shared result, owned by the harness so it outlives the task.
struct Slot {
    Outcome outcome = Outcome::Pending;
    Clock::time_point startedAt{};
    ms limit{0}; // 0 means no time limit
    bool isWrite = false;
    int direction = 0; // index of the socket the operation ran on
    int stream = 0;    // index of the stream it touches: the writing socket's index
};

// Per-direction stream bookkeeping. Direction d is "socket d writes, socket 1-d reads".
struct Stream {
    std::size_t written = 0;  // bytes the writer side has had accepted for sure
    std::size_t offered = 0;  // upper bound on bytes ever put on the stream
    std::size_t received = 0; // bytes the reader side has taken off it
    bool exact = true;        // false once the write offset is no longer known
};

struct World {
    Clock::time_point now{Clock::time_point{} + std::chrono::hours(1)};
    Reactor reactor{[this] { return now; }};
    std::array<Socket, 2> sockets;
    std::array<Stream, 2> streams;
    std::vector<std::unique_ptr<Slot>> slots;
    std::vector<Task<void>> tasks;
    std::vector<Slot*> taskSlot; // parallel to tasks

    World() {
        int fds[2];
        REQUIRE(::socketpair(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0, fds) == 0);
        sockets[0] = Socket::adopt(reactor, UniqueFd(fds[0]));
        sockets[1] = Socket::adopt(reactor, UniqueFd(fds[1]));
    }
};

// Records how an exception ended an operation; aborts on anything unexpected.
Outcome classify(Slot& slot, std::exception_ptr failure, World& world) {
    try {
        std::rethrow_exception(std::move(failure));
    } catch (const std::system_error& error) {
        const int code = error.code().value();
        if (code == ETIMEDOUT) {
            // Never early: it must have been suspended for the whole limit.
            REQUIRE(slot.limit.count() > 0);
            REQUIRE(world.now - slot.startedAt >= slot.limit);
            return Outcome::TimedOut;
        }
        if (code == ECANCELED) {
            return Outcome::Cancelled;
        }
        // EBADF: the operation was started on a socket that is already closed.
        REQUIRE(code == EPIPE || code == ECONNRESET || code == EBADF);
        return Outcome::PeerGone;
    } catch (const std::logic_error&) {
        return Outcome::Misuse;
    }
    // Anything else is a bug in the library: it escapes as abort via std::terminate.
}

// A task that reads once into a buffer of @p size bytes.
Task<void> readOnce(World& world, Slot& slot, std::size_t size) {
    std::array<std::byte, 64> buffer{};
    const std::span<std::byte> view(buffer.data(), size);
    const int reader = slot.direction;
    const int stream = slot.stream;
    std::exception_ptr failure;
    std::size_t got = 0;
    try {
        if (slot.limit.count() > 0) {
            got = co_await world.sockets[reader].read(view).within(slot.limit);
        } else {
            got = co_await world.sockets[reader].read(view);
        }
    } catch (...) {
        failure = std::current_exception();
    }

    if (failure) {
        slot.outcome = classify(slot, failure, world);
        co_return;
    }

    Stream& s = world.streams[stream];
    REQUIRE(got <= size);
    if (s.exact) {
        // Integrity: these bytes sit at positions [received, received + got).
        for (std::size_t i = 0; i < got; ++i) {
            REQUIRE(buffer[i] == pattern(s.received + i));
        }
    }
    s.received += got;
    REQUIRE(s.received <= s.offered);
    slot.outcome = Outcome::Finished;
}

// A task that writes @p chunks chunks of @p size bytes with write(), counting what was accepted.
// Every chunk is a separate write() with its own time limit (the task as a whole has none).
Task<void> writeChunks(World& world, Slot& slot, std::size_t size, int chunks) {
    const int writer = slot.direction;
    Stream& s = world.streams[writer];
    std::exception_ptr failure;
    try {
        for (int c = 0; c < chunks; ++c) {
            std::array<std::byte, 256> data{};
            const std::size_t length = size < data.size() ? size : data.size();
            for (std::size_t i = 0; i < length; ++i) {
                data[i] = pattern(s.written + i);
            }
            s.offered += length;
            // Each chunk is its own operation with its own time limit, counted from when that
            // chunk starts waiting, not from when the task started.
            slot.startedAt = world.now;
            std::size_t accepted = 0;
            if (slot.limit.count() > 0) {
                accepted = co_await world.sockets[writer]
                               .write(std::span<const std::byte>(data.data(), length))
                               .within(slot.limit);
            } else {
                accepted = co_await world.sockets[writer].write(
                    std::span<const std::byte>(data.data(), length));
            }
            REQUIRE(accepted <= length);
            // write() may be partial: only the accepted prefix is on the stream.
            s.offered = s.offered - length + accepted;
            s.written += accepted;
            if (accepted < length) {
                break;
            }
        }
    } catch (...) {
        failure = std::current_exception();
    }
    if (failure) {
        slot.outcome = classify(slot, failure, world);
        co_return;
    }
    slot.outcome = Outcome::Finished;
}

// A task that writes @p size bytes with writeAll(). A cancelled writeAll may have put an unknown
// prefix on the stream, so the stream stops being checked for exact content afterwards.
Task<void> writeEverything(World& world, Slot& slot, std::size_t size) {
    const int writer = slot.direction;
    Stream& s = world.streams[writer];
    // Held in the frame: the awaitable only borrows it.
    std::vector<std::byte> data(size);
    for (std::size_t i = 0; i < size; ++i) {
        data[i] = pattern(s.written + i);
    }
    const std::size_t base = s.written;
    s.offered += size;
    std::exception_ptr failure;
    try {
        if (slot.limit.count() > 0) {
            co_await world.sockets[writer].writeAll(data).within(slot.limit);
        } else {
            co_await world.sockets[writer].writeAll(data);
        }
    } catch (...) {
        failure = std::current_exception();
    }
    if (failure) {
        s.exact = false; // an unknown prefix may have been written
        slot.outcome = classify(slot, failure, world);
        co_return;
    }
    if (s.exact) {
        REQUIRE(s.written == base); // nothing else advanced the offset while this ran
    }
    s.written += size;
    slot.outcome = Outcome::Finished;
}

// A pending operation whose limit has already passed on the fake clock was missed.
void checkNoMissedLimit(const World& world) {
    for (const Slot* slot : world.taskSlot) {
        if (slot->outcome == Outcome::Pending && slot->limit.count() > 0) {
            const auto age = world.now - slot->startedAt;
            if (!(age < slot->limit + ms(1))) {
                std::fprintf(stderr,
                             "fuzz_socket_ops: operation still pending past its limit: %s on "
                             "socket %d, limit %lld ms, pending for %lld ms\n",
                             slot->isWrite ? "write" : "read", slot->direction,
                             static_cast<long long>(slot->limit.count()),
                             static_cast<long long>(std::chrono::duration_cast<ms>(age).count()));
            }
            REQUIRE(age < slot->limit + ms(1));
        }
    }
}

void runLoop(World& world, int passes) {
    for (int i = 0; i < passes; ++i) {
        (void)world.reactor.runOnce(0);
    }
    checkNoMissedLimit(world);
}

Slot& newSlot(World& world, int direction, ms limit, bool isWrite) {
    world.slots.push_back(std::make_unique<Slot>());
    Slot& slot = *world.slots.back();
    slot.startedAt = world.now;
    slot.limit = limit;
    slot.direction = direction;
    slot.isWrite = isWrite;
    slot.stream = isWrite ? direction : 1 - direction;

    // Two unfinished operations of one kind on one stream may legitimately interleave (the library
    // only rejects a second *waiter*), so byte positions are no longer predictable there.
    for (const Slot* other : world.taskSlot) {
        if (other->outcome == Outcome::Pending && other->isWrite == isWrite &&
            other->stream == slot.stream) {
            world.streams[static_cast<std::size_t>(slot.stream)].exact = false;
        }
    }
    return slot;
}

void startTask(World& world, Slot& slot, Task<void> task) {
    world.tasks.push_back(std::move(task));
    world.taskSlot.push_back(&slot);
    world.tasks.back().start(); // runs to the first suspension
}

} // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    gInput = data;
    gInputSize = size;
    World world;

    constexpr std::size_t MaxOperations = 200;
    std::size_t pos = 0;
    auto next = [&]() -> std::uint8_t { return pos < size ? data[pos++] : 0; };

    for (std::size_t n = 0; n < MaxOperations && pos < size; ++n) {
        const std::uint8_t opcode = next() % 10;
        const std::uint8_t arg = next();
        const int which = arg & 1;
        const ms limit = (arg & 2) ? ms(1 + (arg >> 2) % 40) : ms(0);

        switch (opcode) {
        case 0: // read
        case 9: {
            // 9 starts another reader on purpose, often a second waiter in the same direction.
            Slot& slot = newSlot(world, which, limit, false);
            startTask(world, slot, readOnce(world, slot, 1 + (arg >> 1) % 64));
            break;
        }
        case 1: { // a few partial writes
            Slot& slot = newSlot(world, which, limit, true);
            startTask(world, slot, writeChunks(world, slot, 1 + (arg >> 2) * 4, 1 + arg % 4));
            break;
        }
        case 2: { // a large writeAll, big enough to fill the socket buffer and suspend
            Slot& slot = newSlot(world, which, limit, true);
            startTask(world, slot, writeEverything(world, slot, (1 + arg) * 1024));
            break;
        }
        case 3: // destroy a task, wherever it is suspended
            if (!world.tasks.empty()) {
                const std::size_t index = arg % world.tasks.size();
                Slot* slot = world.taskSlot[index];
                if (!world.tasks[index].done()) {
                    if (slot->isWrite) {
                        world.streams[slot->direction].exact = false;
                    }
                    world.tasks[index].cancel();
                    slot->outcome = Outcome::Cancelled;
                }
            }
            break;
        case 4: // close a socket (wakes pending operations with ECANCELED)
            world.sockets[which].close();
            break;
        case 5: // half-close
            if (world.sockets[which].valid()) {
                world.sockets[which].shutdownWrite();
            }
            break;
        case 6: // time passes
            world.now += ms(1 + arg % 60);
            break;
        case 7: // loop passes
            runLoop(world, 1 + arg % 4);
            continue;
        case 8: { // move a socket away and back, with operations possibly pending on it
            Socket moved = std::move(world.sockets[which]);
            world.sockets[which] = std::move(moved);
            break;
        }
        }
        runLoop(world, 1);
    }

    // Tear everything down: no operation may outlive its task, and nothing may stay registered.
    for (Task<void>& task : world.tasks) {
        if (!task.done()) {
            task.cancel();
        }
    }
    world.sockets[0].close();
    world.sockets[1].close();
    for (int i = 0; i < 8; ++i) {
        (void)world.reactor.runOnce(0);
    }
    REQUIRE(world.reactor.size() == 0);
    REQUIRE(world.reactor.timerCount() == 0);
    return 0;
}
