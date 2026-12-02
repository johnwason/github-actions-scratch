function OctaveLifecycleTest(mode)
% Run in a separate Octave process. Exercises shutdown paths that could crash:
% "clear all" / "clear functions" with live connections, and exiting with live
% connections, listeners, callbacks and async operations in flight.
url = 'rr+tcp://localhost:22222?service=RobotRaconteurTestService';
c = RobotRaconteur.ConnectService(url);
c.cb1 = @() disp('cb1');
RobotRaconteur.EnableEvents(c);
l = addlistener(c, 'ev1', @() disp('ev1'));
c.func1();
pause(0.3);
switch mode
  case 'clear'
    clear all
    clear functions
    RobotRaconteur.ProcessRequests();
    c = RobotRaconteur.ConnectService('rr+tcp://localhost:22222?service=RobotRaconteurTestService');
    assert(c.d1 == 12.345);
    disp('LIFECYCLE OK');
  case 'exit'
    for i = 1:20
      c.async_get_d1(@(p, v, e) disp(p), i, 10);
    end
    c.func1();
    disp('LIFECYCLE OK');
    exit(0);
  case 'shutdown'
    RobotRaconteur.Shutdown();
    disp('LIFECYCLE OK');
end
end
