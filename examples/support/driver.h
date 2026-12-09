#pragma once

// clang-format off
#include <EventLoop/EventLoop.h>  // EventLoop::Reactor — the loop being driven
// clang-format on

// Runs `reactor` one short step at a time until `done()` returns true.
// Examples start their coroutines with spawn() and then call this to
// let them make progress -- the loop returns as soon as the work is done
// instead of running forever.
template <typename Done> inline void pumpUntil(EventLoop::Reactor& reactor, Done done) {
    while (!done())
        reactor.runOnce(10);
}
