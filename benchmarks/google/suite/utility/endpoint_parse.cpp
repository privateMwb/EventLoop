// Endpoint Benchmark Suite
// Measures Endpoint, the IPv4/IPv6 address type: parsing numeric
// addresses and formatting them back. Runs once per connection on the
// client side and once per log line that names a peer.
//
// Covers:
// - ipv4() and ipv6() parsing
// - loopback() construction
// - toString() formatting

#include <benchmark/benchmark.h>

#include <support/framework.h>

using namespace EventLoop;
using namespace EventLoopBench;

// Measures Endpoint::ipv4() on a dotted-quad address.
static void endpoint_parse_parse_ipv4(benchmark::State& state) {
    for (auto _ : state) {
        benchmark::DoNotOptimize(Endpoint::ipv4("192.168.10.20", 8080));
    }
}
BENCHMARK(endpoint_parse_parse_ipv4);

// Measures Endpoint::ipv6() on a full IPv6 address.
static void endpoint_parse_parse_ipv6(benchmark::State& state) {
    for (auto _ : state) {
        benchmark::DoNotOptimize(Endpoint::ipv6("2001:db8::8a2e:370:7334", 8080));
    }
}
BENCHMARK(endpoint_parse_parse_ipv6);

// Measures Endpoint::loopback(), which skips parsing.
static void endpoint_parse_loopback(benchmark::State& state) {
    for (auto _ : state) {
        benchmark::DoNotOptimize(Endpoint::loopback(8080));
    }
}
BENCHMARK(endpoint_parse_loopback);

// Measures Endpoint::toString() on an IPv4 endpoint.
static void endpoint_parse_to_string(benchmark::State& state) {
    const Endpoint endpoint = Endpoint::ipv4("192.168.10.20", 8080);

    for (auto _ : state) {
        benchmark::DoNotOptimize(endpoint.toString());
    }
}
BENCHMARK(endpoint_parse_to_string);
