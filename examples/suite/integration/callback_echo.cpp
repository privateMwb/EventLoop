// Callback echo server.
//
// Demonstrates:
// - the Phase 1 server: Reactor::add() with a readiness callback per socket
// - no coroutines on the server side -- just events and state
// - a coroutine client talking to it over loopback on the same loop
// - echoed bytes arriving unchanged

#include <support/framework.h>

#include <support/callback_echo_server.h>

// clang-format off
#include <array>         // std::array — read buffer
#include <span>          // std::span, std::as_bytes — buffer views
#include <string_view>   // std::string_view — the message
// clang-format on

using namespace EventLoop;
using namespace std::chrono_literals;

// Sends one message and reads the same number of bytes back.
static Task<void> client(Reactor& reactor, std::uint16_t port, bool& done) {
    Socket socket = co_await Socket::connect(reactor, Endpoint::loopback(port));

    const std::string_view message = "hello, callback echo";
    co_await socket.writeAll(std::as_bytes(std::span(message)));

    std::array<std::byte, 64> buffer{};
    std::size_t received = 0;
    while (received < message.size()) {
        const std::size_t n = co_await socket.read(std::span(buffer).subspan(received)).within(1s);
        if (n == 0)
            break; // The server closed early.
        received += n;
    }

    std::cout << "sent     : " << message << "\n";
    std::cout << "received : "
              << std::string_view(reinterpret_cast<const char*>(buffer.data()), received) << "\n";
    done = true;
}

static void run_examples() {
    setTitle("Start The Server");

    Reactor reactor;
    EchoExample::EchoServer server(reactor); // Port 0: the OS picks a free one.

    std::cout << "listening on 127.0.0.1 (port chosen by the OS)\n\n";

    // The client and the server share one thread and one Reactor: the loop
    // alternates between them as each becomes ready.
    setTitle("Echo One Message");

    bool done = false;
    spawn(client(reactor, server.port(), done));
    pumpUntil(reactor, [&] { return done; });
}

REGISTER_EXAMPLE_SUITE();
