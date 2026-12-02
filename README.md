# Robot Raconteur for GNU Octave

A native GNU Octave binding for [Robot Raconteur](https://github.com/robotraconteur/robotraconteur).
It uses Octave's own C++ API (`DEFMETHOD_DLD`, `octave_value`, `octave::feval`) instead of the
MEX compatibility layer. It provides the same user-facing API as the Robot Raconteur MATLAB
toolbox: `RobotRaconteur.ConnectService`, `obj.Property`, `obj.Function(...)`, `addlistener`,
`RobotRaconteur.ProcessRequests` and so on.

The C++ code is ported from the MATLAB MEX binding (`robotraconteur/RobotRaconteurMex`). It does
not share source with that binding.

## Layout

| Path | Contents |
|---|---|
| `src/` | The `RobotRaconteurOct.oct` module |
| `src/rr_octave.h` | Shared declarations and the threading rules |
| `src/rr_octave.cc` | `RobotRaconteurOct` entry point and command dispatch |
| `src/rr_octave_util.cc` | Interpreter thread tracking, deferred release, error trapping, string and map helpers |
| `src/rr_octave_convert.cc` | Conversion between `octave_value` and Robot Raconteur messages |
| `src/rr_octave_stub.cc` | Client stub: properties, functions, events, callbacks, async ops, objrefs, memories |
| `src/rr_octave_pipe_wire.cc`, `src/rr_octave_memory.cc`, `src/rr_octave_generator.cc` | Pipes, wires, memories and generators |
| `src/rr_octave_server.cc` | Serving an Octave object as a service |
| `src/rr_octave_subscription.cc` | Subscriptions |
| `src/rr_octave_node.cc` | Discovery and constants |
| `m/` | The `.m` API (`@RobotRaconteur`, `@RobotRaconteurObject`, …), adapted for Octave |
| `test/` | Octave ports of the MATLAB tests, plus server, stress and lifecycle tests |
| `docker/Containerfile` | Build and test image: Ubuntu 24.04, Octave 8.4 |
| `scripts/` | podman wrappers for building and testing |

## Building

Everything builds in podman. The upstream `robotraconteur` checkout is expected next to this
repository (`../robotraconteur`) and is mounted read-only.

```sh
podman build -t rr-octave-dev -f docker/Containerfile docker
scripts/build_rr.sh   # RobotRaconteurCore, RobotRaconteurGen, C++ test server
scripts/build.sh      # build/oct-build/out/Octave/RobotRaconteurOct.oct + .m files
```

The containers are capped at 3 GB of memory and run with `--network=none`. Builds use `-j2`. On
hosts with little RAM, rerun a build with `-j1` if the out-of-memory killer stops a compiler.

To use the binding, add the output directory to the Octave path:

```octave
addpath('build/oct-build/out/Octave')
c = RobotRaconteur.ConnectService('rr+tcp://localhost:22222?service=RobotRaconteurTestService');
c.d1
```

### Linux, macOS and Windows without podman

CI (`.github/workflows/ci.yml`) builds and runs the full test suite on all three platforms. The
`.oct` module, Robot Raconteur and Boost must be built with the same compiler and C++ runtime as
Octave. The supported setups are:

| Platform | Octave | Toolchain and dependencies |
|---|---|---|
| Linux (Ubuntu 24.04) | apt `octave`, `octave-dev` (8.4) | GCC; apt Boost, OpenSSL, gtest |
| macOS (arm64) | Homebrew `octave` (11.x) | Apple clang; Homebrew `boost openssl googletest ninja` |
| Windows | MSYS2 UCRT64 `mingw-w64-ucrt-x86_64-octave` (11.x) | MSYS2 UCRT64 GCC, boost, openssl, gtest, cmake, ninja. The official Octave installer is not supported. MSVC cannot be used. |

The same steps work on every platform. On Windows, run them in the MSYS2 UCRT64 shell.

```sh
git clone https://github.com/robotraconteur/robotraconteur
cmake -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_GEN=ON -DBUILD_TESTING=ON \
  -DBUILD_PYTHON3=OFF -DBUILD_NET=OFF -DBUILD_JAVA=OFF -S robotraconteur -B rr-build
cmake --build rr-build -j 2 --target RobotRaconteurCore RobotRaconteurGen robotraconteur_test_server
cmake -G Ninja -DCMAKE_BUILD_TYPE=Release -DRR_SOURCE_DIR=$PWD/robotraconteur \
  -DRR_BUILD_DIR=$PWD/rr-build -S robotraconteur_octave -B oct-build
cmake --build oct-build -j 2
# tests (from robotraconteur_octave/)
RR_SOURCE_DIR=$PWD/../robotraconteur RR_BUILD_DIR=$PWD/../rr-build \
  RR_OCT_OUT=$PWD/../oct-build/out/Octave scripts/run_tests_native.sh
```

On macOS, add `-DOPENSSL_ROOT_DIR=$(brew --prefix openssl)` to both configure commands.
`RobotRaconteurGen` and `robotraconteur_test_server` are only needed for the tests. The
installable package is the `oct-build/out/Octave` directory, which CI uploads as an artifact
for each platform.

## Packages

Each CI run builds an installable package per platform, uploaded as a workflow artifact. The
package is only uploaded if the tests passed. A separate CI job then installs it on a clean runner
that has nothing but Octave, and runs an Octave service/client smoke test (`test/smoke_installed.sh`).

| Platform | Package | Install |
|---|---|---|
| Ubuntu 24.04 (Octave 8.4) | `octave-robotraconteur_<ver>-1_octave8.4_amd64.deb` | `sudo apt install ./octave-robotraconteur_*.deb` |
| macOS arm64 (Homebrew Octave 11) | `robotraconteur-<ver>-octave11.3-macos-arm64.tar.gz` | `pkg install robotraconteur-*.tar.gz` then `pkg load robotraconteur` |
| Windows (MSYS2 UCRT64 Octave 11) | `robotraconteur-<ver>-octave11.3-windows-ucrt64.tar.gz` | `pkg install robotraconteur-*.tar.gz` then `pkg load robotraconteur` |

- **Ubuntu:** the `.deb` uses the system Boost and OpenSSL. apt resolves the dependencies,
  which `dpkg-shlibdeps` computes. The package installs into Octave's site path
  (`/usr/share/octave/site/m/robotraconteur`, with the `.oct` in the API-versioned site oct
  directory), so no `pkg load` is needed.
- **macOS and Windows:** the tarballs need no libraries besides Octave. Boost and OpenSSL are
  linked statically on macOS. Windows uses static Boost and the Schannel TLS backend. CI checks
  the module's linkage on both.
- **Octave version:** a package only works with the Octave major version it was built for, which
  is part of its file name.

The packages are built by `scripts/make_deb.sh` and `scripts/make_pkg.sh`. The package version is
in `VERSION`.

## Testing

```sh
scripts/test.sh                 # whole suite
scripts/test.sh test1 server    # selected tests
```

`scripts/test.sh` runs `scripts/run_tests_native.sh` inside the container. The script starts the upstream C++ `robotraconteur_test_server` and an Octave service
(`test/OctaveServerTestServer.m`) inside the container, then runs `test/run_tests.m`. The suite
contains these tests:

| Test | Covers |
|---|---|
| `test1`, `test2` | The MATLAB client test suites: all data types, pods, named arrays, var values, maps, lists, pipes, wires, memories, generators, objrefs |
| `rate`, `emptyarray`, `memdims`, `objref`, `subscription`, `warnformat`, `timeout` | The smaller MATLAB tests |
| `server` | An Octave client against an Octave service: properties, functions, structs, error propagation, events, password authentication |
| `stress` | Callbacks served while an async call is pending, errors thrown in callbacks and event handlers, event floods, 200 async ops in flight, rapid connect/disconnect |
| `lifecycle` | `clear all` / `clear functions`, `exit` and `RobotRaconteur.Shutdown` with live connections, run in child Octave processes |

To run the suite under AddressSanitizer:

```sh
scripts/podman_run.sh bash -c 'cmake -S . -B build/oct-asan -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo \
    -DRR_OCT_ASAN=ON -DRR_SOURCE_DIR=/work/robotraconteur && cmake --build build/oct-asan -j1'
OCT_OUT=build/oct-asan/out/Octave ASAN=1 scripts/test.sh
```

## Design: avoiding crashes

The Octave interpreter is single-threaded. Robot Raconteur runs its own worker threads, so the
binding follows these rules:

1. **Only the interpreter thread touches the interpreter.** Worker threads only queue events,
   callback requests, async results and service requests. The queues are drained by
   `RobotRaconteur.ProcessRequests` (client side) and `RobotRaconteur.ProcessServerRequests`
   (server side) on the interpreter thread. A worker thread waiting on a callback or service
   request blocks until the interpreter answers it, or until the request times out.
2. **Octave values are never destroyed on worker threads.** Function handles and service objects
   held by Robot Raconteur objects are stored as `OvPtr`. When its last reference is dropped on a
   worker thread (for example when a connection closes), destruction is deferred to the
   interpreter thread.
3. **Octave errors never unwind through Robot Raconteur code.** Every call back into Octave goes
   through `OvTrapFeval`, which catches `octave::execution_exception` and recovers the
   interpreter. Errors in event handlers become warnings; errors in callbacks and service
   functions are returned to the remote caller. Robot Raconteur exceptions reaching the entry
   point become Octave errors with identifiers of the form `RobotRaconteur:<ErrorName>`.
4. **The module is never unloaded while worker threads run.** It is locked with `mlock` on first
   use, and the node is shut down from an Octave `atexit` hook.

## Differences from the MATLAB toolbox

- **Service events:** Octave classdef does not implement `events` / `notify` / `addlistener`.
  Service objects send events with `RobotRaconteur.NotifyEvent(obj, 'eventname', p1, p2, ...)`,
  or with a single `RobotRaconteurEventData({p1; p2})` argument, instead of
  `notify(obj, 'eventname', ...)`.
  Client-side `addlistener(c, 'event', @handler)` works as in MATLAB.
- **Null values:** Octave has no `missing` type, so this package ships a minimal `missing` class.
  Test for null with `isa(x, 'missing')` or `ismissing(x)`.
- **Strings:** Octave char arrays are UTF-8 and are passed through unchanged. MATLAB `string`
  objects do not exist in Octave.
- **Subscription filters:** `Predicate` callbacks are not supported, as in the MATLAB binding.
  They would have to run on worker threads.
- **Complex values:** Octave narrows complex arrays whose imaginary parts are all zero to real
  arrays. Real `double` and `single` values are therefore accepted for complex-typed properties,
  function arguments and fields, and promoted to complex. Memory writes still need complex input,
  so wrap them in `complex(...)`.
- **Transposing var values:** `RobotRaconteurVarValue` defines `transpose` / `ctranspose`, so
  MATLAB code that transposes a scalar var value still works.

## License

Apache License 2.0, the same as Robot Raconteur. The binding is derived from the Robot
Raconteur MATLAB binding, Copyright 2011-2020 Wason Technology, LLC.
