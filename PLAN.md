# Plan: Native GNU Octave binding for Robot Raconteur

## Context
Robot Raconteur has a MATLAB binding (`robotraconteur/RobotRaconteurMex`: a ~10.5k-line MEX C++ file plus ~60 `.m` files) but no Octave binding. The user decided **not** to reuse the MEX layer: Octave's MEX emulation copies data on every call and is a likely source of crashes. Instead we write a **native Octave `.oct` binding** (`DEFUN_DLD`, `octave_value`, `octave::feval`). Keeping shared code with MATLAB is explicitly not a goal; the MATLAB binding is used only as a reference for behavior and the user-facing API.

Work goes into a new git repo, `/home/wasonj/scratch/rr_octave/robotraconteur_octave/`. The upstream `robotraconteur/` checkout is used read-only, to build RobotRaconteurCore and the C++ `test_server`.

**Constraints:**
- Write only in `/home/wasonj/scratch/rr_octave`, `/tmp` and the scratchpad.
- No LAN access. Internet is used only for image and apt pulls; test containers run with `--network=none`.
- All builds and tests run in podman.
- Builds are limited to `-j2` (`cmake --build . -j2`, `CMAKE_BUILD_PARALLEL_LEVEL=2`).

## Target
Octave 8.4 from Ubuntu 24.04 apt, with `liboctave-dev`, Boost and OpenSSL. Use only the public `liboctinterp` API (`octave_value`, `Array<T>`, `octave_map`, `Cell`, `octave::feval`, `octave::interpreter`) to limit breakage across versions.

## Design rules (crash avoidance)
1. **Only the interpreter thread touches the interpreter.** RR callbacks from ASIO threads (events, callbacks, async handlers, server requests, subscription events) only push C++ closures onto a thread-safe queue. `RobotRaconteur.ProcessRequests` drains the queue on the interpreter thread, as the MATLAB binding does. Server-side calls block the RR thread until the main thread runs them.
2. **Don't let worker threads destroy `octave_value`s.** Any RR-side object that holds an `octave_value` (function handles, server objects) keeps it in a holder whose destructor hands it to a "deferred release" queue, which is drained on the main thread.
3. **Exception boundaries:**
   - Every DEFUN entry wraps RR C++ exceptions (`RobotRaconteurException`, `std::exception`) and turns them into `error()` with an identifier derived from the RR error name.
   - Every `octave::feval` from queued work is wrapped in `try { … } catch (const octave::execution_exception&)`. The interpreter error state is recovered and the error is returned as an RR exception or a warning, so it never unwinds through RR code.
4. **Lifetime:**
   - Lock the `.oct` against unloading with `interp.mlock()` on first call. `clear all` must not unload code while RR threads are running.
   - Register shutdown with `interp.add_atexit_fcn` (node `Shutdown`, then drain the queues).
5. **No raw pointers into Octave arrays across calls.** Always copy into RR arrays (`AttachRRArrayCopy`), or build `NDArray` and similar directly.

## Repo layout
```
robotraconteur_octave/
  README.md
  CMakeLists.txt          # add_subdirectory(../robotraconteur) with BUILD_GEN, PYTHON, NET and JAVA off.
                          # BUILD_TESTING stays on, but only the test_server target is built.
  cmake/FindOctave.cmake  # mkoctfile -p OCTINCLUDEDIR / OCTLIBDIR / INCFLAGS; MODULE lib, suffix .oct
  src/
    rr_octave.cc            # DEFUN_DLD(RobotRaconteurOct): command-string dispatch
    rr_octave_convert.{h,cc}# octave_value <-> MessageElement/RRValue (numerics, complex, bool, strings, structs,
                            #   namedarrays, pods, multidim, lists/maps via containers.Map, varvalue, null)
    rr_octave_queue.{h,cc}  # main-thread work queue, deferred release, ProcessRequests
    rr_octave_client.{h,cc} # dynamic stub: properties, functions, events, callbacks, objrefs, async ops, locks
    rr_octave_pipe_wire.{h,cc}, rr_octave_memory.{h,cc}, rr_octave_generator.{h,cc}
    rr_octave_server.{h,cc} # RegisterService with an Octave object as the implementation (skel dispatch to main thread)
    rr_octave_subscription.{h,cc}  # discovery, ServiceSubscription, ServiceInfo2Subscription, wire/pipe/subobject subs
    rr_octave_node.{h,cc}   # node setup, transports, TLS, FindService, time, Rate, servicedef registration
  m/                      # copies of the MATLAB .m API (@RobotRaconteur classdef, @RobotRaconteurObject, etc.),
                          #   with RobotRaconteurMex(...) renamed to RobotRaconteurOct(...) and adapted for Octave
                          #   (drop ConstructOnLoad, add a missing.m shim if needed, fix the numel/size overrides
                          #   in MemoryClient, strip MATLAB-only help hyperlinks)
  test/                   # Octave ports of RobotRaconteurMatlabTest, Test2, RateTest, SubscriptionClientTest,
                          #   EmptyArrayTest, MemoryWriteDims, ObjRef, plus a server test.
                          #   Driver: run_tests.m. Harness: run_tests.sh starts the C++ test_server.
  docker/Containerfile    # ubuntu:24.04 + octave, liboctave-dev, cmake, g++, boost, openssl
  scripts/build.sh, scripts/test.sh   # podman wrappers: mount ../robotraconteur read-only, build into
                                      #   robotraconteur_octave/build, -j2
```
The user-facing API keeps the MATLAB binding's names (`RobotRaconteur.ConnectService`, `obj.Prop`, `obj.Func(...)`, `addlistener`, `ProcessRequests`, …). Existing MATLAB examples and docs then mostly apply as-is.

## Phases (each phase ends green in podman before the next starts)
0. **Scaffold.** `git init`, Containerfile, image `rr-octave-dev`, CMake that builds RobotRaconteurCore, `test_server` and a hello-world `.oct`. Probe the Octave 8.4 APIs we rely on (`mlock`, `add_atexit_fcn`, `feval` + `execution_exception` recovery, classdef property access from C++, `containers.Map` construction).
1. **Node and conversion.**
   - Node init (Tcp/Local/Intra transports), `ConnectService`/`DisconnectService`, property get/set, function calls.
   - The full type-conversion module.
   - Tests: the type sections of `RobotRaconteurMatlabTest` against `test_server` over `rr+local` / container loopback.
2. **Async and members.**
   - Main-thread queue, `ProcessRequests`, events (`addlistener`), callbacks, `async_*` ops, objrefs.
   - Pipes, wires, memories, generators; object locks and monitors.
   - Tests: the rest of `Test` and `Test2`, plus EmptyArray, MemoryWriteDims and ObjRef.
3. **Server side.** `RegisterService` with an Octave object; port the `@MatlabTestServiceClass` test, with an Octave client talking to an Octave server in the same process over intra/local.
4. **Discovery and subscriptions.** FindServiceByType, SubscribeServiceByType, SubscribeServiceInfo2, SubscribeService, wire/pipe/subobject subscriptions, `Rate`, time functions, TLS cert loading. Tests: SubscriptionClientTest and RateTest.
5. **Hardening.**
   - Stress tests: rapid connect/disconnect, `clear all` and `exit` with live connections, errors thrown inside callbacks and events, many queued events.
   - Run under `valgrind` or ASan (ASan via a separate build in the container) to catch lifetime bugs.
   - README; commit.

I'll port each MATLAB command branch by reading the matching `mexFunction` section in `robotraconteur/RobotRaconteurMex/RobotRaconteurMex.cpp`, re-implementing it on Octave types, and using the MATLAB tests as the spec. Independent modules (pipes and wires, memories, subscriptions) can be ported in parallel by subagents once phase 1's conversion layer and the queue are in place.

## Verification
- `scripts/build.sh`: a podman build at `-j2` produces `build/out/Octave/RobotRaconteurOct.oct` plus the `.m` tree.
- `scripts/test.sh` (podman, `--network=none`): starts `test_server` and runs `octave-cli --eval run_tests`. Exit code 0 means all ported tests passed.
- Phase 5: stress tests under ASan or valgrind report no errors, and `clear all` and `exit` with active connections do not crash.
