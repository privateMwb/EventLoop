// ============================================================
// fuzz/fuzz_endpoint.cpp
//
// Adversarial-input fuzzer for Endpoint, the one place EventLoop parses
// text and raw socket addresses it did not produce itself.
//
// The fuzzer's bytes pick one of three entry points and supply its input:
//
//   - Endpoint::ipv4(text, port)
//   - Endpoint::ipv6(text, port)
//   - Endpoint::fromSockaddr(bytes, length), with a buffer of arbitrary
//     contents and an arbitrary (possibly too short or too long) length
//
// Each call must either throw std::invalid_argument -- the documented
// rejection -- or return an Endpoint. Any other exception, a crash, or a
// sanitizer report is a bug. For every Endpoint that is returned the
// harness also checks that it survives a round trip:
//
//   - family() is AF_INET or AF_INET6 and matches the entry point used
//   - address() and port() re-parse (through ipv4()/ipv6()) into an
//     Endpoint with the same address(), port() and toString()
//   - toString() is non-empty
//
// Plus everything the sanitizers catch: out-of-bounds reads on a short
// sockaddr, over-long copies, and so on.
//
// Deliberately NOT covered here: socket behaviour (see the tests/ suites)
// and name resolution, which Endpoint does not do.
// ============================================================

#include <EventLoop/Endpoint.h> // Endpoint — the type under test

// clang-format off
#include <cstddef>      // std::size_t — input sizes
#include <cstdint>      // std::uint8_t, std::uint16_t — fuzzer input and ports
#include <cstdlib>      // std::abort — reporting a broken invariant
#include <cstring>      // std::memcpy — filling the sockaddr buffer
#include <stdexcept>    // std::invalid_argument — the documented rejection
#include <string>       // std::string — address text
#include <sys/socket.h> // sockaddr, sockaddr_storage, AF_INET, AF_INET6
// clang-format on

namespace {

using EventLoop::Endpoint;

// Reports a violated invariant. abort() makes the fuzzer save the input.
void require(bool condition) {
    if (!condition) {
        std::abort();
    }
}

// Checks the invariants every successfully built Endpoint must satisfy.
void checkRoundTrip(const Endpoint& endpoint) {
    require(endpoint.family() == AF_INET || endpoint.family() == AF_INET6);
    require(!endpoint.toString().empty());

    const Endpoint again = endpoint.family() == AF_INET
                               ? Endpoint::ipv4(endpoint.address(), endpoint.port())
                               : Endpoint::ipv6(endpoint.address(), endpoint.port());
    require(again.family() == endpoint.family());
    require(again.port() == endpoint.port());
    require(again.address() == endpoint.address());
    require(again.toString() == endpoint.toString());
}

} // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    if (size < 3) {
        return 0;
    }
    const std::uint8_t mode = data[0] % 3;
    const std::uint16_t port = static_cast<std::uint16_t>(data[1] | (data[2] << 8));
    const std::uint8_t* body = data + 3;
    const std::size_t bodySize = size - 3;

    try {
        if (mode == 0) {
            const Endpoint endpoint =
                Endpoint::ipv4(std::string(reinterpret_cast<const char*>(body), bodySize), port);
            require(endpoint.family() == AF_INET);
            require(endpoint.port() == port);
            checkRoundTrip(endpoint);
        } else if (mode == 1) {
            const Endpoint endpoint =
                Endpoint::ipv6(std::string(reinterpret_cast<const char*>(body), bodySize), port);
            require(endpoint.family() == AF_INET6);
            require(endpoint.port() == port);
            checkRoundTrip(endpoint);
        } else {
            // The first body byte chooses the claimed length; the rest fills
            // the buffer. The length may exceed what was filled, or the buffer.
            alignas(sockaddr_storage) unsigned char storage[sizeof(sockaddr_storage)] = {};
            if (bodySize == 0) {
                return 0;
            }
            const std::size_t copy =
                bodySize - 1 < sizeof(storage) ? bodySize - 1 : sizeof(storage);
            std::memcpy(storage, body + 1, copy);
            const auto claimed = static_cast<socklen_t>(body[0] % (sizeof(storage) + 1));

            const Endpoint endpoint =
                Endpoint::fromSockaddr(reinterpret_cast<const sockaddr*>(storage), claimed);
            checkRoundTrip(endpoint);
        }
    } catch (const std::invalid_argument&) {
        // The documented rejection of malformed input.
    }
    return 0;
}
