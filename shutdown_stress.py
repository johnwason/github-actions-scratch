# Stress one node's Shutdown() racing another node's Python callbacks in the same process.
#
# Both known crashes had this shape: the session test server (test/python ServiceTest.py testroot_impl, whose two
# 25 ms timers call PipeBroadcaster.AsyncSendPacket and WireBroadcaster.OutValue 100 times each from the thread
# pool) was running Python callbacks while the main thread shut down a different node:
#   - macOS arm64, Python 3.14: SIGSEGV in SwigDirector_AsyncVoidNoErrReturnDirector::handler during
#     test_subscription_director_release (client_node.Shutdown())
#   - Ubuntu noble, Python 3.12 (ROS jazzy prerelease): SIGABRT in SetOutValue during test_subscription_subobject
#     (Shutdown() of a client node and an in-process server node)
#
# This keeps one test server running and has several threads repeatedly create, use and shut down client nodes,
# and in-process server nodes that run the same busy timers, so node shutdowns overlap busy callbacks constantly.
#
# Usage: python3 shutdown_stress.py <seconds> [workers]
# Needs PYTHONPATH with the RobotRaconteur module and robotraconteur/test/python, and ROBOTRACONTEUR_ROBDEF_PATH set
# to robotraconteur/test/robdef.

import gc
import random
import sys
import threading
import time
import traceback

import RobotRaconteur as RR
from RobotRaconteurTest.service_test_util import TestServerNodeConfig
from RobotRaconteurTest.ServiceTest import testroot_impl

_TYPE = "com.robotraconteur.testing.TestService1.testroot"
_SERVICE_TYPES = ["com.robotraconteur.testing.TestService2", "com.robotraconteur.testing.TestService1",
                  "com.robotraconteur.testing.TestService3", "com.robotraconteur.testing.TestService4",
                  "com.robotraconteur.testing.TestService5"]

_CLIENT_FLAGS = RR.RobotRaconteurNodeSetupFlags_ENABLE_INTRA_TRANSPORT \
    | RR.RobotRaconteurNodeSetupFlags_DISABLE_STRINGTABLE
_SERVER_FLAGS = RR.RobotRaconteurNodeSetupFlags_ENABLE_INTRA_TRANSPORT \
    | RR.RobotRaconteurNodeSetupFlags_INTRA_TRANSPORT_START_SERVER \
    | RR.RobotRaconteurNodeSetupFlags_DISABLE_STRINGTABLE

_lock = threading.Lock()
_counts = {}
_errors_printed = [0]


def _count(name):
    with _lock:
        _counts[name] = _counts.get(name, 0) + 1


def _error(scenario):
    _count("error_" + scenario)
    with _lock:
        if _errors_printed[0] < 20:
            _errors_printed[0] += 1
            sys.stderr.write("exception in %s:\n%s\n" % (scenario, traceback.format_exc()))


def _receive_some(pipe_sub):
    # The broadcasters send ~4000 packets/s to each subscriber, faster than Python can unpack them, so never
    # drain the queue to empty
    got = False
    for _ in range(50):
        if not pipe_sub.TryReceivePacket()[0]:
            break
        got = True
    return got


def _drain(rng, wire_sub, pipe_sub, seconds):
    # Wait until both members deliver data, so the node is connected and being sent to, then keep receiving for a
    # random time before the caller shuts the node down
    got_wire = False
    got_pipe = False
    connect_deadline = time.time() + 3
    while not (got_wire and got_pipe) and time.time() < connect_deadline:
        got_wire = wire_sub.TryGetInValue()[0] or got_wire
        got_pipe = _receive_some(pipe_sub) or got_pipe
        time.sleep(0.005)
    _count("connected" if got_wire and got_pipe else "not_connected")
    end = time.time() + seconds
    while time.time() < end:
        wire_sub.TryGetInValue()
        _receive_some(pipe_sub)
        time.sleep(rng.uniform(0, 0.01))


def _client_subscribe(rng):
    # Client node subscribed to the session server's broadcast pipe and wire, shut down while they are sending
    node = RR.RobotRaconteurNode()
    node.Init()
    with RR.RobotRaconteurNodeSetup("", 0, flags=_CLIENT_FLAGS, node=node):
        sub = node.SubscribeServiceByType(_TYPE)
        wire_sub = sub.SubscribeWire("broadcastwire")
        pipe_sub = sub.SubscribePipe("broadcastpipe")
        _drain(rng, wire_sub, pipe_sub, rng.uniform(0, 0.3))
        if rng.random() < 0.5:
            sub.Close()


def _client_unserved(rng):
    # test_subscription_director_release: subscribe to a type nobody serves, close, shut down, collect
    node = RR.RobotRaconteurNode()
    node.Init()
    with RR.RobotRaconteurNodeSetup("", 0, flags=_CLIENT_FLAGS, node=node):
        sub = node.SubscribeServiceByType("experimental.subscription_director_release.testobj")
        wire_sub = sub.SubscribeWire("testwire")
        pipe_sub = sub.SubscribePipe("testpipe")
        gc.collect()
        wire_sub.Close()
        time.sleep(rng.uniform(0, 0.05))
        sub.Close()
        gc.get_objects()
        del wire_sub
        del pipe_sub


def _server_and_client(rng):
    # test_subscription_subobject: an in-process server node with the busy timers, and a client of it, shut down
    # together while both nodes' timers and the session server's timers run
    server = RR.RobotRaconteurNode()
    server.Init()
    client = RR.RobotRaconteurNode()
    client.Init()
    server_setup = RR.RobotRaconteurNodeSetup("", 0, flags=_SERVER_FLAGS, node=server)
    client_setup = RR.RobotRaconteurNodeSetup("", 0, flags=_CLIENT_FLAGS, node=client)
    with client_setup, server_setup:
        server.RegisterServiceTypesFromFiles(_SERVICE_TYPES)
        server.RegisterService("StressService", _TYPE, testroot_impl(None))
        sub = client.SubscribeServiceByType(_TYPE)
        wire_sub = sub.SubscribeWire("broadcastwire")
        pipe_sub = sub.SubscribePipe("broadcastpipe")
        _drain(rng, wire_sub, pipe_sub, rng.uniform(0, 0.3))


_SCENARIOS = [_client_subscribe, _client_unserved, _server_and_client]


def _worker(seed, deadline):
    rng = random.Random(seed)
    while time.time() < deadline:
        scenario = rng.choice(_SCENARIOS)
        try:
            scenario(rng)
            _count(scenario.__name__)
        except Exception:
            _error(scenario.__name__)


def main():
    seconds = float(sys.argv[1])
    workers = int(sys.argv[2]) if len(sys.argv) > 2 else 3
    seed = random.randrange(1 << 30)
    print("seed %d workers %d seconds %g" % (seed, workers, seconds), flush=True)

    server = TestServerNodeConfig("shutdown_stress_service")
    try:
        deadline = time.time() + seconds
        threads = [threading.Thread(target=_worker, args=(seed + i, deadline)) for i in range(workers)]
        for t in threads:
            t.start()
        for t in threads:
            t.join()
    finally:
        server.shutdown()
    print("cycles %s" % sorted(_counts.items()), flush=True)


if __name__ == "__main__":
    main()
