# FalconHTTP: EventLoop backend — roadmap

Written before any integration code, as `docs/ROADMAP.md` requires for Phase 6.
Every statement about FalconHTTP below was checked against its source at
commit `43fc21d`, not remembered.

## Goal

Add a second connection backend to `FalconHTTP::Core::Server`, built on the
EventLoop runtime, selectable at run time, **without removing or changing the
behaviour of the threaded one**. Show with a benchmark what it buys and what
it costs. `Shrtn`, `DnsLint` and `FalconEye` must be able to use it without
editing their source.

Non-goals: keep-alive, HTTP/2, TLS, WebSockets, making SSE handlers async,
changing the default backend, changing any public handler or middleware type.

## What FalconHTTP is today

- **Thread-per-connection through a pool.** `Server::run()` blocks in
  `Listener::accept()` and `detach()`es each accepted `Connection` to a
  `ThreadPoolPro` pool of `threadCount` threads (default 4) whose task queue
  is **unbounded**. Each pooled thread blocks on that connection's reads and
  writes inside `handleConnection()`.
- **No keep-alive.** One request per connection, then close;
  `HttpSerializer` writes `Connection: close`.
- **Framing lives in `handleConnection()`**: read 4 KiB chunks until
  `\r\n\r\n`, answer 431 if the header block exceeds `maxHeaderSize`, scan
  `Content-Length` (400 if malformed, 413 if over `maxBodySize`), read until
  the body is complete, then `HttpParser::parse`, `runChain`,
  `HttpSerializer::serialize`, `sendAll`, close. An empty first read closes
  with no response. Any `std::exception` becomes a 500.
- **Streaming (SSE) routes take over the connection.** `runChain` moves the
  blocking `Connection` into a `Streaming::SseConnection` and runs the
  `StreamHandler` to completion on the pool thread; concurrent streams are
  capped by `maxStreamingConnections` (503 beyond it).
- **No read timeout anywhere.** A client that sends half a request holds a
  pool thread forever.
- **Wiring:** C++23; submodules under `libs/internal/*` are picked up by a
  glob of `include/` and `src/`; no `-Werror`.

How the three downstream apps use it (read from their `main.cpp`):

- All construct `Server(router, threadCount)` or `Server(router, config)`,
  then `use(middleware)`, `start(port)`, `run()`. None use streaming.
- **Their handlers block.** DnsLint's `/api/check` does DNS lookups through a
  shared `QueryEngine` whose comment says it is safe "only because Server is
  thread-per-connection"; Shrtn's handlers write MiniDatabase (fsync).
- Handlers and middleware are already called **concurrently from up to
  `threadCount` pool threads**. That is the contract they were written to.

## Design decisions

**D1. Handlers stay on the pool, by default.** Only I/O moves onto the loops.
The event-loop backend runs `Server`'s request processing through
`offload()` onto the same `ThreadPool` with the same `threadCount`, so the
concurrency profile a handler sees (at most `threadCount` concurrent calls, on
pool threads) is unchanged. Running handlers inline on a loop would be
faster and would also let a blocking handler freeze every connection on that
loop, and would change the concurrency the apps' comments rely on, so it is
opt-in (`ServerConfig::inlineHandlers`), for handlers known to be fast.

**D2. One framing implementation, shared.** The framing logic moves out of
`handleConnection()` into `RequestFramer`, an incremental state machine
(`feed(bytes)` returns need-more, complete, or reject with a status). The
threaded backend is refactored onto it, and the event-loop backend uses it
from a coroutine. Parity is then structural rather than something to keep in
step by hand, and the existing tests for the threaded path become the
regression net for the refactor.

**D3. One processing implementation, shared.** The tail of
`handleConnection()` (parse, `runChain`, serialize, the 500 safety net)
becomes `Server::process()`. Both backends call it.

**D4. Streaming: hand the socket back.** `runChain` asks for the connection
through a non-owning `FunctionRef<Connection()>` instead of holding a
`Connection&`. The threaded backend passes its own; the event-loop backend
passes a function that, when a stream route matches, posts a request to the
owning loop, which deregisters the socket (`EventLoop::Socket::release()`,
new), and returns a blocking `Connection`. The `StreamHandler` then runs on
the pool thread exactly as today and keeps its cap. SSE is **not** made async;
it keeps pinning a pool thread, as the config documentation already says.
The handoff waits on shared state that the connection coroutine cancels if it
is destroyed, so shutdown cannot deadlock a pool thread.

**D5. Selection.** `ServerConfig::backend` is `Auto`, `Threads` or
`EventLoop`. `Auto` reads the environment variable `FALCONHTTP_BACKEND`
(`threads` or `eventloop`) and otherwise means `Threads`. That is how the
three apps inherit it with no source change. A helper parses
`--backend=threads|eventloop` for programs that want the flag. The default
stays `Threads`: nothing changes for anyone who does not opt in.

**D6. Lifecycle contract unchanged.** `start()` returns false on bind
failure; `run()` blocks until `stop()`; no router means `run()` returns at
once. One difference, declared in advance: the event-loop backend serves from
`start()` (its loops are already running), and `run()` only blocks.

**D7. Timeouts: available, off by default.** `ServerConfig::readTimeout`
(milliseconds, 0 = none) bounds each read in the event-loop backend and
answers 408. Off by default so the two backends behave the same unless asked.
The threaded backend has no equivalent, which is stated in the docs, not
hidden.

**D8. Shutdown order.** The loops must outlive any pool task that may still
post to them, and the pool must outlive tasks that read `Server`'s members.
`Server` already declares the pool last, so it is destroyed (joined) first;
the loop group is declared just before it.

**D9. Wiring.** EventLoop drops in as `libs/internal/EventLoop`; the existing
glob compiles its sources. No CMake change is expected, and the plan
verifies that instead of assuming it.

## Behaviour that must be identical (the parity checklist)

Checked by running the same scenarios against both backends:

- 431 for an oversized header block; 400 for a malformed `Content-Length`;
  413 for a declared body over `maxBodySize`; 404 and 405 with their bodies;
  500 when a handler throws (with and without `Recovery`).
- An empty first read closes the connection with no response; a disconnect in
  the middle of the headers or the body closes it quietly.
- One response per connection, `Connection: close`, `TCP_NODELAY` set.
- Middleware order, and the response for a request the middleware answers itself.
- A stream route works, and the 503 at `maxStreamingConnections`.
- A body split across many small writes arrives intact.

## Differences declared up front

1. The event-loop backend starts serving at `start()`.
2. A slow or idle client no longer pins a pool thread (the point of the work).
3. Optional `readTimeout`/408, absent on the threaded backend.
4. Thread count differs: pool threads plus loop threads.
5. Request handling order across connections is not the accept order.

## Work plan

| Step | What | Exit criterion |
|---|---|---|
| A | Baseline: build FalconHTTP unmodified, run its suites | Recorded pass/fail before any change |
| B | `RequestFramer` + `Server::process()`; threaded path refactored onto them | Same suites, same result; new framer unit tests |
| C | `EventLoop::Socket::release()` (this repo) | Tested; sanitizers clean |
| D | The backend: loops, per-connection coroutine, offload, stream handoff | Parity scenarios pass on **both** backends |
| E | Config, env var, flag helper | Selection tests |
| F | Benchmark harness and run | Numbers, methodology and hardware recorded |
| G | `Shrtn`, `DnsLint`, `FalconEye` built **unchanged** against it and smoke-tested on both backends | Evidence per app |
| H | Docs, patch, honest summary | Reviewed against the claims above |

## Benchmark: rule fixed before the first run

Hypotheses, written down so the numbers can contradict them:

- **H1.** With fast handlers and prompt clients, the event-loop backend with
  offloaded handlers is **not faster** than the threaded one: it adds a pool
  hop and a cross-thread post per request. Acceptable if it stays within
  25% of the threaded backend's requests/sec at 100 and 1,000 connections.
- **H2.** With many connections held open by slow clients, the threaded
  backend starves: its small pool is pinned by idle connections, and a prompt
  probe waits behind them. The event-loop backend does not. Judged by the
  probe's p99 latency.
- **H3.** At 10,000 held connections the event-loop backend uses far fewer
  threads and less memory per connection.

Workloads, both at **100, 1,000 and 10,000** concurrent connections:

1. *Prompt:* closed loop, each client connects, sends `GET /ping`, reads the
   response to close, repeats. Reports requests/sec, p50/p99 latency
   (connect start to last byte), errors.
2. *Held:* the connections are opened and held idle for a fixed time before
   sending their request, while a separate prompt probe measures latency
   throughout. Reports the probe's p50/p99, and how many held requests
   completed.

Always recorded: server RSS (peak), thread count (peak), and the machine
(CPU, cores, RAM, kernel, compiler, flags). The threaded backend is run both
at the apps' `threadCount = 4` and with a larger pool, so the comparison is
not against a strawman; thread-per-connection at 10,000 connections would be
10,000 threads, which is not attempted and is said so.

What the benchmark will **not** claim: throughput on real hardware if it runs
on a single shared core (server and load generator compete), or anything the
numbers do not show.
