// Sharded echo server.
//
// Demonstrates:
// - LoopGroup: N loops, each on its own thread
// - one server per loop on a single port, via SO_REUSEPORT
// - per-thread setup and teardown hooks that build and destroy each server
// - plain blocking clients on the main thread being served by the loops

#include <support/framework.h>

#include <support/coroutine_echo_server.h>

// clang-format off
#include <arpa/inet.h>   // htonl, htons, ntohs — loopback address and port conversion
#include <memory>        // std::unique_ptr, std::make_unique — one server per loop
#include <netinet/in.h>  // sockaddr_in, INADDR_LOOPBACK — IPv4 socket address
#include <string>        // std::string — messages
#include <sys/socket.h>  // socket, bind, connect, send, recv — blocking client calls
#include <unistd.h>      // close — releasing client descriptors
#include <vector>        // std::vector — the servers
// clang-format on

using namespace EventLoop;

namespace {

// Asks the OS for a free port by binding to 0, then releases it. The loops
// bind it again below, all at once, with SO_REUSEPORT.
std::uint16_t pickFreePort() {
    const int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    address.sin_port = 0;
    ::bind(fd, reinterpret_cast<sockaddr*>(&address), sizeof(address));
    socklen_t length = sizeof(address);
    ::getsockname(fd, reinterpret_cast<sockaddr*>(&address), &length);
    const std::uint16_t port = ntohs(address.sin_port);
    ::close(fd);
    return port;
}

// A blocking client: connect, send `message`, read it back, close.
std::string roundTrip(std::uint16_t port, const std::string& message) {
    const int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    timeval timeout{2, 0};
    ::setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));

    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    address.sin_port = htons(port);

    std::string reply;
    if (::connect(fd, reinterpret_cast<sockaddr*>(&address), sizeof(address)) == 0) {
        ::send(fd, message.data(), message.size(), 0);
        char buffer[128];
        while (reply.size() < message.size()) {
            const ssize_t n = ::recv(fd, buffer, sizeof(buffer), 0);
            if (n <= 0)
                break;
            reply.append(buffer, static_cast<std::size_t>(n));
        }
    }
    ::close(fd);
    return reply;
}

} // namespace

static void run_examples() {
    setTitle("Start Two Loops");

    const std::uint16_t port = pickFreePort();
    LoopGroup group(2);
    std::vector<std::unique_ptr<CoroEchoExample::EchoServer>> servers(group.size());

    // The setup hook runs on each loop's own thread, so each server is created
    // (and later destroyed) on the loop that owns it.
    group.start(
        [&](Reactor& reactor, std::size_t index) {
            servers[index] = std::make_unique<CoroEchoExample::EchoServer>(reactor, port, true);
        },
        [&](Reactor&, std::size_t index) { servers[index].reset(); });

    std::cout << "loops : " << group.size() << ", one listener each, one shared port\n\n";

    // The kernel spreads connections across the listeners; each connection
    // stays on the loop that accepted it. Which loop gets which is not
    // deterministic, so only the echoed text is shown.
    setTitle("Echo Six Connections");

    for (int i = 1; i <= 6; ++i) {
        const std::string message = "message " + std::to_string(i);
        std::cout << "sent '" << message << "' -> got '" << roundTrip(port, message) << "'\n";
    }

    group.stop();
    group.join();
}

REGISTER_EXAMPLE_SUITE();
