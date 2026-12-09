// Endpoint Benchmark Suite
// Measures Endpoint, the IPv4/IPv6 address type: parsing numeric
// addresses and formatting them back. Runs once per connection on the
// client side and once per log line that names a peer.
//
// Covers:
// - ipv4() and ipv6() parsing
// - loopback() construction
// - toString() formatting

#include <support/framework.h>

using namespace EventLoop;
using namespace EventLoopBench;

// Measures Endpoint::ipv4() on a dotted-quad address.
static void bench_parse_ipv4() {
    auto expr = [&] { doNotOptimize(Endpoint::ipv4("192.168.10.20", 8080)); };
    BENCH_SOLO("parse ipv4", expr);
}

// Measures Endpoint::ipv6() on a full IPv6 address.
static void bench_parse_ipv6() {
    auto expr = [&] { doNotOptimize(Endpoint::ipv6("2001:db8::8a2e:370:7334", 8080)); };
    BENCH_SOLO("parse ipv6", expr);
}

// Measures Endpoint::loopback(), which skips parsing.
static void bench_loopback() {
    auto expr = [&] { doNotOptimize(Endpoint::loopback(8080)); };
    BENCH_SOLO("loopback", expr);
}

// Measures Endpoint::toString() on an IPv4 endpoint.
static void bench_to_string() {
    const Endpoint endpoint = Endpoint::ipv4("192.168.10.20", 8080);

    auto expr = [&] { doNotOptimize(endpoint.toString()); };
    BENCH_SOLO("to string", expr);
}

// Executes all endpoint parse benchmark cases.
static void run_benchmarks() {
    bench_parse_ipv4();
    bench_parse_ipv6();
    bench_loopback();
    bench_to_string();
}

REGISTER_BENCH_SUITE();
