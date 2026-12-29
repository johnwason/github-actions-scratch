package com.robotraconteur.javatest;
import com.robotraconteur.*;
import com.robotraconteur.testing.TestService1.*;
import com.robotraconteur.testing.TestService2.*;

// Repeats the phases of RunFullTest that come after "Got ev2" in one process, without the slow TestProperties.
// CrashLoop SECONDS [phase-timing]
public class CrashLoop
{
    static long t0 = System.nanoTime();
    static String phase = "";
    static java.util.TreeMap<String, long[]> times = new java.util.TreeMap<>();
    static void run(String name, Runnable r)
    {
        phase = name;
        System.out.println(String.format("%.3f %s", (System.nanoTime() - t0) / 1e9, name));
        System.out.flush();
        long s = System.nanoTime();
        r.run();
        long[] v = times.computeIfAbsent(name, k -> new long[2]);
        v[0] += System.nanoTime() - s;
        v[1]++;
    }
    static void events(String url)
    {
        // As TestEvents, but without its lost 5 s waits. Disconnects while the timers' events may still be on their way
        final testroot r = (testroot)RobotRaconteurNode.s().connectService(url);
        final java.util.concurrent.CountDownLatch l = new java.util.concurrent.CountDownLatch(2);
        Action a1 = new Action() { public void action() { l.countDown(); } };
        Action2<Double, teststruct2> a2 = new Action2<Double, teststruct2>() { public void action(Double d, teststruct2 s) { l.countDown(); } };
        r.addev1Listener(a1);
        r.addev2Listener(a2);
        r.func1();
        r.func2(27.3, 98.23);
        try { l.await(5, java.util.concurrent.TimeUnit.SECONDS); } catch (InterruptedException e) {}
        r.removeev1Listener(a1);
        r.removeev2Listener(a2);
        RobotRaconteurNode.s().disconnectService(r);
    }
    public static void main(String[] args) throws Exception
    {
        long seconds = Long.parseLong(args[0]);
        MultiDimArrayTest.testdatapath = "../../out/testdata";
        RobotRaconteurNode.s().setLogLevelFromEnvVariable();
        TcpTransport c = new TcpTransport();
        c.enableNodeDiscoveryListening();
        c.enableNodeAnnounce();
        c.startServer(0);
        RobotRaconteurNode.s().registerServiceType(new com__robotraconteur__testing__TestService1Factory());
        RobotRaconteurNode.s().registerServiceType(new com__robotraconteur__testing__TestService2Factory());
        RobotRaconteurNode.s().registerTransport(c);
        new RobotRaconteurTestServiceSupport().RegisterServices(c);
        final String base = "rr+tcp://localhost:" + c.getListenPort() + "/?service=RobotRaconteurTestService";
        final String auth = base + "_auth";
        int n = 0;
        do
        {
            final ServiceTestClient t = new ServiceTestClient();
            run("connect", () -> t.connectService(base));
            run("TestFunctions", () -> t.TestFunctions());
            run("events", () -> events(base));
            run("TestObjRefs", () -> t.TestObjRefs());
            run("TestPipes", () -> t.TestPipes());
            run("TestCallbacks", () -> t.TestCallbacks());
            run("TestWires", () -> t.TestWires());
            run("TestMemories", () -> t.TestMemories());
            run("disconnect", () -> t.disconnectService());
            run("TestAuthentication", () -> t.TestAuthentication(auth));
            run("TestObjectLock", () -> t.TestObjectLock(auth));
            run("TestMonitorLock", () -> t.TestMonitorLock(base));
            run("TestAsync", () -> { try { t.TestAsync(auth); } catch (Exception e) { throw new RuntimeException(e); } });
            run("TestAuthenticationJava", () -> new ServiceTestClient().TestAuthentication(base + "_auth_java"));
            n++;
        } while ((System.nanoTime() - t0) / 1e9 < seconds);
        run("shutdown", () -> RobotRaconteurNode.s().shutdown());
        for (String k : times.keySet())
            System.out.println(String.format("TIME %-24s %.2f s", k, times.get(k)[0] / 1e9 / times.get(k)[1]));
        System.out.println("ITERATIONS " + n);
    }
}
