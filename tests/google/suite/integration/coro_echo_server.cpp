// CoroEchoExample::EchoServer (coroutine version) integration suite (GoogleTest).
//
// Coverage: the shared echo scenarios in <support/echo_harness.h>, run against
// the Phase 3 coroutine server. It must pass exactly what the callback server passes.

#include <gtest/gtest.h>
#include <support/framework.h>

// clang-format off
#include <examples/support/coroutine_echo_server.h> // EchoServer — the server under test
#include <support/echo_harness.h>       // echo::* — scenarios shared with the callback server
// clang-format on

using Server = CoroEchoExample::EchoServer;

// Verifies a short message is echoed back unchanged.
TEST(CoroEchoServerTest, CoroEchoRoundTripsMessage) {
    echo::roundTripsMessage<Server>();
}

// Verifies a payload far larger than the socket buffers survives backpressure.
TEST(CoroEchoServerTest, CoroEchoHandlesLargePayload) {
    echo::handlesLargePayload<Server>();
}

// Verifies many clients connect and are each echoed correctly.
TEST(CoroEchoServerTest, CoroEchoServesManyClients) {
    echo::servesManyClients<Server>();
}

// Verifies queued echo data is flushed before a half-closed client is dropped.
TEST(CoroEchoServerTest, CoroEchoFlushesBeforeClose) {
    echo::flushesBeforeClose<Server>();
}

// Verifies a disconnecting client is removed from the server.
TEST(CoroEchoServerTest, CoroEchoDropsClosedClient) {
    echo::dropsClosedClient<Server>();
}

// Verifies destroying the server closes its clients' connections.
TEST(CoroEchoServerTest, CoroEchoClosesClientsOnDestroy) {
    echo::closesClientsOnDestroy<Server>();
}
