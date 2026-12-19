Scratch branch: hunt the intermittent Robot Raconteur Python crash where one node's `Shutdown()` races another
node's Python callbacks in the same process.

Known hits, both with the `test/python` session test server's broadcaster timers (`ServiceTest.py`) running on
pool threads while the main thread shut down a different node:

- 2026-12-18, robotraconteur PR 547, macOS arm64, Python 3.14: SIGSEGV in
  `SwigDirector_AsyncVoidNoErrReturnDirector::handler` during `test_subscription_director_release`
- 2026-10-11, master, ROS jazzy prerelease (Ubuntu noble, Python 3.12): SIGABRT in `SetOutValue` during
  `test_subscription_subobject`

`.github/workflows/stress.yml` builds release (`-g`) and ASan variants once, then runs 20 shards for ~5.5 h:
the whole pytest suite in a loop, and `shutdown_stress.py`, which keeps the test server running while worker
threads create, connect and shut down client and server nodes. A clean round dispatches the next one; a crash
stops the cycle and uploads the log, gdb backtraces (release) or the ASan report.
