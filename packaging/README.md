# Packaging: Local Verification

Notes for re-verifying the vcpkg port and Conan recipe after changes (a new
release, an edit to `portfile.cmake`, or an edit to
`packaging/recipes/eventloop/all/conanfile.py`). Scoped to what isn't obvious
from the files themselves, not a general build tutorial.

## What's here

| Path | Purpose |
|---|---|
| `recipes/eventloop/all/` | Conan recipe (`conanfile.py`, `conandata.yml`) and its `test_package/` consumer |
| `vcpkg/ports/eventloop/` | vcpkg overlay port (`portfile.cmake`, `vcpkg.json`) |
| `vcpkg-smoke-test/` | A manifest-mode consumer that installs the port and links against it |
| `requirements.in`, `requirements.txt` | Hash-pinned Conan install used by CI |
| `../scripts/update_package_files.py` | Rewrites the version, commit and source hashes in all of the above |

Both packages build the library only (`BUILD_TESTS`, `BUILD_BENCHMARKS`,
`BUILD_REGRESSION` and `BUILD_EXAMPLES` are forced OFF), and both are
**Linux only**: the reactor is `epoll`-based.

## Placeholders until the first tag

Until the first `v*` tag exists, the main `REF` in `portfile.cmake` and the
`commit` in `conandata.yml` are all-zero placeholders, and the `SHA512`
entries are `0`. `.github/workflows/update.yml` runs
`scripts/update_package_files.py` on every tag and opens a PR that pins the
tagged commit, the commit each `libs/internal` submodule points at, and the
real hashes. The `Packaging` workflow can't pass until that has happened.

## Submodules

`libs/internal/` holds three git submodules (ThreadPoolPro, FunctionPro,
PoolAllocator). GitHub's archive tarballs never include submodule content, so:

- the **vcpkg port** fetches each submodule's archive separately and copies it
  into place, which is why it has one `vcpkg_from_github()` block per library;
- the **Conan recipe** does a real `git clone` plus `submodule update`, so it
  gets them from `.gitmodules` with no per-library bookkeeping.

If you add or remove a submodule, update `portfile.cmake` and the `REPOS`
table in `.github/workflows/update.yml` to match.

## Verifying without a registry

A plain `cmake --install` reproduces what `vcpkg_cmake_configure` and
`vcpkg_cmake_install` do under the hood, which is enough to check the install
tree and config files without bootstrapping vcpkg:

```bash
cmake -S . -B build_pkg -DCMAKE_BUILD_TYPE=Release \
  -DBUILD_TESTS=OFF -DBUILD_BENCHMARKS=OFF -DBUILD_REGRESSION=OFF -DBUILD_EXAMPLES=OFF
cmake --build build_pkg
cmake --install build_pkg --prefix "$HOME/staging"
```

Expect `lib/libEventLoop.a`, `include/EventLoop/`, and the submodule headers
(`include/FunctionPro/`, `include/ThreadPoolPro/`, `include/PoolPro/`) next to
them, plus `lib/cmake/EventLoop/EventLoopConfig.cmake`,
`EventLoopConfigVersion.cmake` and `EventLoopTargets.cmake`. The public
headers include the submodules' headers, so a package without them fails to
compile in a consumer.

Then build the smoke test against that prefix:

```bash
cmake -S packaging/vcpkg-smoke-test -B build_smoke \
  -DCMAKE_PREFIX_PATH="$HOME/staging" -DCMAKE_TOOLCHAIN_FILE=
cmake --build build_smoke && ./build_smoke/smoke_test
```

(`vcpkg.json` in that folder is only read when a vcpkg toolchain is in use.)

## Verifying with Conan

```bash
pip install --require-hashes -r packaging/requirements.txt
conan profile detect --force
conan create packaging/recipes/eventloop/all --version 1.0.0 \
  -s compiler.cppstd=23 --build=missing
```

`conan create` builds the package, then builds and runs `test_package/` against
it. `--build=missing` and a real commit in `conandata.yml` are required, since
the recipe clones the repository.

## Termux

Both package managers assume a "normal" Linux environment, and Termux's
Android-flavoured profile detection breaks several defaults. None of this
applies on real CI or a regular Linux machine.

- **vcpkg** can't be bootstrapped (bionic's linker rejects the prebuilt
  binary). Use the `cmake --install` route above.
- **`conan profile detect`** picks `os=Android`, which demands an NDK. Override
  with `-s os=Linux -s:b os=Linux`.
- **`compiler.libcxx`** is detected as `libstdc++11`, but Termux's Clang ships
  `libc++`. Override with `-s compiler.libcxx=libc++ -s:b compiler.libcxx=libc++`.
  Override host and build profiles together, or Conan falls into a partial
  cross-compile and loses basic header paths.
- **A manual `cmake.configure()` without the `BUILD_*` overrides** configures
  the whole top-level project, including the benchmarks, which fetch Google
  Benchmark at configure time. Over a slow connection that looks exactly like a
  hang. Always pass the four `BUILD_*=OFF` options; `conanfile.py` and
  `portfile.cmake` already do.
