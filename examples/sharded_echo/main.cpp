/**
 * @file main.cpp
 * @brief Coroutine echo server on several loops, one port, SO_REUSEPORT.
 *
 * Usage: echo_sharded [port] [loops]   (loops 0 = one per hardware thread)
 *
 * Each loop runs on its own thread, owns its own listener and connections,
 * and reports any callback that blocks it for 50 ms or more.
 */

// clang-format off
#include <coroutine_echo/EchoServer.h> // EchoServer — one per loop

#include <chrono>                      // std::chrono::milliseconds — shutdown polling and the stall threshold
#include <csignal>                     // std::signal, std::sig_atomic_t, SIGINT, SIGTERM — clean shutdown
#include <cstdint>                     // std::uint16_t — port argument
#include <cstdio>                      // std::fprintf — stall reports
#include <exception>                   // std::exception — reporting loop failures
#include <iostream>                    // std::cout — startup message
#include <memory>                      // std::unique_ptr, std::make_unique — per-loop servers
#include <string>                      // std::stoi — argument parsing
#include <thread>                      // std::this_thread::sleep_for — waiting for a signal
#include <vector>                      // std::vector — the servers
// clang-format on

namespace {

volatile std::sig_atomic_t gStop = 0; ///< Set by the signal handler, polled by main.

void onSignal(int) {
    gStop = 1;
}

} // namespace

int main(int argc, char* argv[]) {
    using namespace EventLoop;
    const auto port = static_cast<std::uint16_t>(argc > 1 ? std::stoi(argv[1]) : 7000);
    const auto loops = static_cast<std::size_t>(argc > 2 ? std::stoi(argv[2]) : 0);

    std::signal(SIGINT, onSignal);
    std::signal(SIGTERM, onSignal);

    try {
        LoopGroup group(loops);
        std::vector<std::unique_ptr<CoroEchoExample::EchoServer>> servers(group.size());

        group.start(
            [&](Reactor& reactor, std::size_t index) {
                reactor.setStallHandler(
                    std::chrono::milliseconds(50), [index](const Reactor::StallInfo& stall) {
                        std::fprintf(stderr, "loop %zu: a callback blocked it for %lld ms\n", index,
                                     static_cast<long long>(
                                         std::chrono::duration_cast<std::chrono::milliseconds>(
                                             stall.duration)
                                             .count()));
                    });
                servers[index] = std::make_unique<CoroEchoExample::EchoServer>(reactor, port, true);
            },
            [&](Reactor&, std::size_t index) { servers[index].reset(); });

        std::cout << "sharded echo server on 127.0.0.1:" << port << " with " << group.size()
                  << " loops" << std::endl;
        while (gStop == 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
        group.stop();
        group.join();
    } catch (const std::exception& error) {
        std::cerr << "error: " << error.what() << std::endl;
        return 1;
    }
    return 0;
}
