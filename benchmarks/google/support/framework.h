#pragma once

// Single include that pulls in the entire benchmark framework — suite
// files include only this to get the library under test and the
// shared benchmark fixtures.

// clang-format off
#include <EventLoop/EventLoop.h>        // the library under the benchmarks.
#include <EventLoop/detail/TimerHeap.h> // TimerHeap — heap-backed timer queue
#include <candidates/TimerWheel.h>      // TimerWheel — the benchmarked-but-not-adopted candidate

#include "reference.h"                  // FakeClock, Pipe, SocketPair — shared fixtures
// clang-format on
