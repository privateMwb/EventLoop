# API Documentation

Generated from the Doxygen comments in `include/` via `Doxyfile` in
this folder. Published automatically to GitHub Pages by
`.github/workflows/docs.yml` on every push to `main` that touches
`include/`, `docs/`, or `README.md`.

## Generating locally

```bash
sudo apt install doxygen graphviz   # or your platform's package manager
git clone --depth 1 https://github.com/jothepro/doxygen-awesome-css.git doxygen-awesome-css
doxygen Doxyfile
```

Output lands in `docs/html/index.html` — open it directly in a
browser. `doxygen-awesome-css/` isn't committed to the repo (see
`.gitignore`); both CI and the command above fetch it fresh.

## Design notes

The hand-written notes in this folder describe behaviour the API comments
only hint at:

| Document | Covers |
|---|---|
| [Lifetimes.md](Lifetimes.md) | `Task` ownership and the misuse rules the ASan programs check |
| [Sockets.md](Sockets.md) | Socket semantics: readiness, fairness, closing under a pending operation |
| [Timers.md](Timers.md) | Timers, timeouts, cancellation, and the heap-vs-wheel decision |
| [Threading.md](Threading.md) | The thread model, `post()`, `offload()` and `LoopGroup` |
| [Architecture.md](Architecture.md) | Diagrams: one loop iteration, an awaitable's life, the thread layout |
| [Pitfalls.md](Pitfalls.md) | The mistakes that bite, each with its rule and where it is tested |
| [ROADMAP.md](ROADMAP.md) | The phase plan |
| [FalconHTTPBackendRoadmap.md](FalconHTTPBackendRoadmap.md) | The plan for the FalconHTTP backend built on EventLoop |
