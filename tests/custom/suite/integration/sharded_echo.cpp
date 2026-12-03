// Sharded echo server: several loops, one port, SO_REUSEPORT.
//
// Coverage:
// - Every loop listens on the same port and echoes correctly
// - The kernel spreads connections over more than one loop
// - A large payload survives, and shutdown is clean

#include <support/framework.h>

// clang-format off
#include <support/echo_harness.h>        // echo::makePayload — recognisable test payloads
#include <examples/support/coroutine_echo_server.h> // EchoServer — one per loop

#include <arpa/inet.h>                 // inet_pton, htons — client address
#include <atomic>                      // std::atomic — port hand-off between loop threads
#include <memory>                      // std::unique_ptr, std::make_unique — per-loop servers
#include <netinet/in.h>                // sockaddr_in — client address
#include <string>                      // std::string — payloads
#include <sys/socket.h>                // socket, connect, send, recv — client side
#include <thread>                      // std::thread — sender for the large payload
#include <vector>                      // std::vector — clients and counters
// clang-format on

using namespace EventLoop;

namespace {

constexpr std::size_t kLoops = 4;

/// A blocking client with a receive timeout, so a failure cannot hang the test.
UniqueFd blockingClient(std::uint16_t port) {
    UniqueFd client(::socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0));
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    ::inet_pton(AF_INET, "127.0.0.1", &address.sin_addr);
    CHK(::connect(client.get(), reinterpret_cast<sockaddr*>(&address), sizeof(address)) == 0);
    timeval limit{5, 0};
    ::setsockopt(client.get(), SOL_SOCKET, SO_RCVTIMEO, &limit, sizeof(limit));
    return client;
}

std::string receiveExactly(int fd, std::size_t size) {
    std::string received;
    char buffer[16384];
    while (received.size() < size) {
        const ssize_t n = ::recv(fd, buffer, sizeof(buffer), 0);
        if (n <= 0) {
            break;
        }
        received.append(buffer, static_cast<std::size_t>(n));
    }
    return received;
}

/// Runs four echo loops on one port and hands the port and per-loop accept
/// counts to the test.
struct ShardedServer {
    LoopGroup group{kLoops};
    std::vector<std::unique_ptr<CoroEchoExample::EchoServer>> servers =
        std::vector<std::unique_ptr<CoroEchoExample::EchoServer>>(kLoops);
    std::vector<std::size_t> accepted = std::vector<std::size_t>(kLoops, 0);
    std::atomic<std::uint16_t> port{0};

    ShardedServer() {
        group.start(
            [this](Reactor& reactor, std::size_t index) {
                if (index == 0) {
                    // The first loop picks a free port; the others join it.
                    servers[0] = std::make_unique<CoroEchoExample::EchoServer>(reactor, 0, true);
                    port = servers[0]->port();
                    port.notify_all();
                } else {
                    port.wait(0);
                    servers[index] =
                        std::make_unique<CoroEchoExample::EchoServer>(reactor, port.load(), true);
                }
            },
            [this](Reactor&, std::size_t index) {
                accepted[index] = servers[index]->accepted();
                servers[index].reset(); // Destroyed on its own loop thread.
            });
    }

    void finish() {
        group.stop();
        group.join();
    }
};

} // namespace

// Verifies many clients are echoed correctly and spread over several loops.
static void sharded_echo_spreads_load() {
    ShardedServer server;
    constexpr int clients = 64;

    std::vector<UniqueFd> sockets;
    for (int i = 0; i < clients; ++i) {
        sockets.push_back(blockingClient(server.port.load()));
    }
    int correct = 0;
    for (int i = 0; i < clients; ++i) {
        const std::string message = "client-" + std::to_string(i) + "-hello";
        ::send(sockets[static_cast<std::size_t>(i)].get(), message.data(), message.size(),
               MSG_NOSIGNAL);
        if (receiveExactly(sockets[static_cast<std::size_t>(i)].get(), message.size()) == message) {
            ++correct;
        }
    }
    sockets.clear();
    server.finish();

    std::size_t acceptedTotal = 0;
    int loopsUsed = 0;
    for (std::size_t count : server.accepted) {
        acceptedTotal += count;
        loopsUsed += count > 0 ? 1 : 0;
    }
    CHK(correct == clients);
    CHK(acceptedTotal == clients);
    CHK(loopsUsed >= 2); // The kernel spread them (all four, almost surely).
}

// Verifies a large payload through a sharded server comes back intact.
static void sharded_echo_large_payload() {
    ShardedServer server;
    UniqueFd client = blockingClient(server.port.load());
    const std::string payload = echo::makePayload(4 * 1024 * 1024);

    // Send from a second thread: a blocking send of this size would otherwise
    // wait for echo data this thread has not yet started reading.
    std::thread sender([&] {
        std::size_t sent = 0;
        while (sent < payload.size()) {
            const ssize_t n =
                ::send(client.get(), payload.data() + sent, payload.size() - sent, MSG_NOSIGNAL);
            if (n <= 0) {
                break;
            }
            sent += static_cast<std::size_t>(n);
        }
    });
    const std::string received = receiveExactly(client.get(), payload.size());
    sender.join();
    client.reset();
    server.finish();

    CHK(received.size() == payload.size());
    CHK(received == payload);
}

// Verifies the group shuts down cleanly with connections still open.
static void sharded_shutdown_with_clients() {
    ShardedServer server;
    std::vector<UniqueFd> sockets;
    for (int i = 0; i < 8; ++i) {
        sockets.push_back(blockingClient(server.port.load()));
    }
    // A connection still waiting in a listener's backlog is reset when the
    // listener closes, not closed cleanly. Make sure each one was accepted.
    int served = 0;
    for (UniqueFd& socket : sockets) {
        const char byte = 'x';
        ::send(socket.get(), &byte, 1, MSG_NOSIGNAL);
        served += receiveExactly(socket.get(), 1) == "x" ? 1 : 0;
    }
    CHK(served == 8);

    server.finish(); // Stops every loop while the clients are still connected.

    int sawClose = 0;
    for (UniqueFd& socket : sockets) {
        char byte;
        if (::recv(socket.get(), &byte, 1, 0) == 0) {
            ++sawClose;
        }
    }
    CHK(sawClose == 8); // Each connection was closed by its loop's teardown.
}

static void run_tests() {
    RUN(sharded_echo_spreads_load);
    RUN(sharded_echo_large_payload);
    RUN(sharded_shutdown_with_clients);
}

REGISTER_TEST_SUITE();
