// Closing a socket under a pending read.
//
// Demonstrates:
// - what you might expect: the read is silently abandoned and hangs forever
// - what EventLoop does: the read is woken with ECANCELED
// - the wake coming from the loop, so closing is safe from anywhere
// - the fix: treat operation_canceled as "the socket was closed"

#include <support/framework.h>

// clang-format off
#include <array>         // std::array — read buffer
#include <string>        // std::string — outcome text
#include <sys/socket.h>  // socketpair — a connected local pair
// clang-format on

using namespace EventLoop;

static Task<void> pendingRead(Socket& socket, std::string& outcome, bool& done) {
    std::array<std::byte, 8> buffer{};
    try {
        (void)co_await socket.read(buffer);
        outcome = "read completed";
    } catch (const std::system_error& error) {
        outcome = error.code() == std::errc::operation_canceled ? "woken with ECANCELED"
                                                                : "failed with another error";
    }
    done = true;
}

static void run_examples() {
    setTitle("Close Under A Pending Read");

    Reactor reactor;

    int fds[2];
    if (::socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, fds) != 0) {
        std::cout << "socketpair failed\n";
        return;
    }
    Socket mine = Socket::adopt(reactor, UniqueFd(fds[0]));
    Socket peer = Socket::adopt(reactor, UniqueFd(fds[1]));

    std::string outcome;
    bool done = false;

    // The peer never writes, so the read suspends.
    spawn(pendingRead(mine, outcome, done));
    std::cout << "read pending : " << (done ? "no" : "yes") << "\n";

    // Closing does not resume the coroutine inline; the loop does it on its
    // next pass.
    mine.close();
    std::cout << "after close(), before the loop runs, done : " << (done ? "yes" : "no") << "\n\n";

    setTitle("Let The Loop Run");

    pumpUntil(reactor, [&] { return done; });
    std::cout << "outcome : " << outcome << "\n";
}

REGISTER_EXAMPLE_SUITE();
