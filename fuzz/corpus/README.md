# Fuzzing seed corpus

Each folder here is named after a harness (`fuzz/<harness>.cpp`) and holds
inputs for it. `.clusterfuzzlite/build.sh` zips a folder into
`<harness>_seed_corpus.zip`, so every fuzzing run (pull request, batch, or
local) starts from these files, and they replay as regression tests.

Keep an input here when it is a former failure, or reaches something the
fuzzer is slow to find. Do not keep bulk corpora: the fuzzer rebuilds those.

| Harness | Input | Why it is kept |
|---|---|---|
| `fuzz_socket_ops` | `multichunk-write-limit.bin` | The first real CI failure of this harness. A multi-chunk write's later chunks have their own time limits, and the harness once measured them from the task's start. The library was correct; the harness was fixed. |

To replay an input locally: `./fuzz_socket_ops fuzz/corpus/fuzz_socket_ops/<file>`
(see `FUZZING.md` for how to build the harness).
To turn a failure from a CI log into a file: `echo '<hex>' | xxd -r -p > crash.bin`.
