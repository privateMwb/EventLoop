// EchoExample::EchoServer (callback version) integration suite (GoogleTest).
//
// Coverage: the shared echo scenarios in <support/echo_harness.h>, run against
// the Phase 1 callback-only server.

#include <gtest/gtest.h>
#include <support/framework.h>

// clang-format off
#include <examples/support/callback_echo_server.h> // EchoServer — the server under test
#include <support/echo_harness.h>       // echo::* — scenarios shared with the coroutine server
// clang-format on

using Server = EchoExample::EchoServer;

// Verifies a short message is echoed back unchanged.
TEST(EchoServerTest, EchoRoundTripsMessage) {
    echo::roundTripsMessage<Server>();
}

// Verifies a payload far larger than the socket buffers survives backpressure.
TEST(EchoServerTest, EchoHandlesLargePayload) {
    echo::handlesLargePayload<Server>();
}

// Verifies many clients connect and are each echoed correctly.
TEST(EchoServerTest, EchoServesManyClients) {
    echo::servesManyClients<Server>();
}

// Verifies queued echo data is flushed before a half-closed client is dropped.
TEST(EchoServerTest, EchoFlushesBeforeClose) {
    echo::flushesBeforeClose<Server>();
}

// Verifies a disconnecting client is removed from the server.
TEST(EchoServerTest, EchoDropsClosedClient) {
    echo::dropsClosedClient<Server>();
}

// Verifies destroying the server closes its clients' connections.
TEST(EchoServerTest, EchoClosesClientsOnDestroy) {
    echo::closesClientsOnDestroy<Server>();
}
