// Put a deadline on one socket operation.
//
// Demonstrates:
// - .within(): fail a read with ETIMEDOUT if it stays suspended too long
// - catching the failure as std::system_error at the co_await
// - the socket staying usable after a timed-out operation

#include <support/framework.h>

// clang-format off
#include <array>         // std::array — read buffer
#include <span>          // std::span, std::as_bytes — buffer views
#include <string_view>   // std::string_view — the message
#include <sys/socket.h>  // socketpair — a connected local pair
// clang-format on

using namespace EventLoop;
using namespace std::chrono_literals;

static Task<void> demo(Socket& reader, Socket& writer, bool& done) {
    std::array<std::byte, 16> buffer{};

    // Nothing has been written, so this read suspends -- and gives up at 20 ms.
    setTitle("Read With A Deadline");

    bool timedOut = false;
    try {
        (void)co_await reader.read(buffer).within(20ms);
    } catch (const std::system_error& error) {
        timedOut = error.code() == std::errc::timed_out;
    }
    std::cout << "read timed out : " << (timedOut ? "yes" : "no") << "\n\n";

    // A timed-out operation leaves the socket as it was: write, then read again.
    setTitle("Socket Still Works");

    const std::string_view message = "ping";
    co_await writer.writeAll(std::as_bytes(std::span(message)));

    const std::size_t received = co_await reader.read(buffer).within(200ms);
    std::cout << "read " << received << " bytes : "
              << std::string_view(reinterpret_cast<const char*>(buffer.data()), received) << "\n";

    done = true;
}

static void run_examples() {
    Reactor reactor;

    int fds[2];
    if (::socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, fds) != 0) {
        std::cout << "socketpair failed\n";
        return;
    }
    Socket reader = Socket::adopt(reactor, UniqueFd(fds[0]));
    Socket writer = Socket::adopt(reactor, UniqueFd(fds[1]));

    bool done = false;
    spawn(demo(reader, writer, done));
    pumpUntil(reactor, [&] { return done; });
}

REGISTER_EXAMPLE_SUITE();
