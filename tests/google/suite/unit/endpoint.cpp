// EventLoop::Endpoint test suite (GoogleTest).
//
// Coverage:
// - IPv4 and IPv6 parsing, port and text round trips
// - Rejection of malformed addresses
// - Conversion from a kernel-provided sockaddr

#include <gtest/gtest.h>
#include <support/framework.h>

// clang-format off
#include <stdexcept> // std::invalid_argument — expected from bad input
// clang-format on

using namespace EventLoop;

// Verifies an IPv4 endpoint reports its parts and formats as ip:port.
TEST(EndpointTest, Ipv4RoundTripsFields) {
    const Endpoint endpoint = Endpoint::ipv4("192.168.1.20", 8080);

    EXPECT_EQ(endpoint.family(), AF_INET);
    EXPECT_EQ(endpoint.port(), 8080);
    EXPECT_EQ(endpoint.address(), "192.168.1.20");
    EXPECT_EQ(endpoint.toString(), "192.168.1.20:8080");
    EXPECT_EQ(endpoint.size(), sizeof(sockaddr_in));
}

// Verifies an IPv6 endpoint reports its parts and brackets the address.
TEST(EndpointTest, Ipv6RoundTripsFields) {
    const Endpoint endpoint = Endpoint::ipv6("::1", 9000);

    EXPECT_EQ(endpoint.family(), AF_INET6);
    EXPECT_EQ(endpoint.port(), 9000);
    EXPECT_EQ(endpoint.address(), "::1");
    EXPECT_EQ(endpoint.toString(), "[::1]:9000");
}

// Verifies the loopback and any-address shortcuts.
TEST(EndpointTest, ShortcutsBuildExpectedAddresses) {
    EXPECT_EQ(Endpoint::loopback(1).toString(), "127.0.0.1:1");
    EXPECT_EQ(Endpoint::any(2).toString(), "0.0.0.0:2");
}

// Verifies malformed addresses are rejected.
TEST(EndpointTest, BadAddressesAreRejected) {
    EXPECT_THROW((void)(Endpoint::ipv4("not-an-ip", 1)), std::invalid_argument);
    EXPECT_THROW((void)(Endpoint::ipv4("256.0.0.1", 1)), std::invalid_argument);
    EXPECT_THROW((void)(Endpoint::ipv6("127.0.0.1", 1)), std::invalid_argument);
    EXPECT_THROW((void)(Endpoint::ipv6("", 1)), std::invalid_argument);
}

// Verifies an empty endpoint is unspecified.
TEST(EndpointTest, EmptyEndpointIsUnspecified) {
    const Endpoint endpoint;

    EXPECT_EQ(endpoint.family(), AF_UNSPEC);
    EXPECT_EQ(endpoint.port(), 0);
    EXPECT_TRUE(endpoint.address().empty());
}

// Verifies a copied kernel address matches the original.
TEST(EndpointTest, FromSockaddrCopiesAddress) {
    const Endpoint original = Endpoint::ipv4("10.1.2.3", 4242);

    const Endpoint copy = Endpoint::fromSockaddr(original.data(), original.size());

    EXPECT_EQ(copy.toString(), original.toString());
    EXPECT_THROW((void)(Endpoint::fromSockaddr(original.data(), 1)), std::invalid_argument);
}
