function OctaveServerTestServer(duration)
% Octave Robot Raconteur service used by the server test. Serves
% MatlabTestServiceClass on tcp port 4343 for "duration" seconds, firing
% events on every loop iteration.
if nargin < 1
  duration = 30;
end
RobotRaconteur.StartLocalServer('example.OctaveTestServer');
RobotRaconteur.StartTcpServer(4343);

servicedef1=['service example.MatlabTestService\n\n' ...
    'struct MatlabTestStruct\n' ...
    'field int32 val1\n' ...
    'field double[] val2\n' ...
    'end struct\n\n' ...
    'object MatlabTestObject\n' ...
    'property int32 testprop1\n' ...
    'property MatlabTestStruct testprop2\n' ...
    'function void testfunc1(int32 testval1, double testva2)\n' ...
    'function int32 testfunc2(int32 testval1)\n' ...
    'function void testerror()\n' ...
    'event testevent1()\n' ...
    'event testevent2(int32 testval1, int32 testval2)\n' ...
    'end object\n'];
RobotRaconteur.RegisterServiceType(sprintf(servicedef1));

o = MatlabTestServiceClass();
RobotRaconteur.RegisterService('MatlabTestService','example.MatlabTestService.MatlabTestObject',o);

authdata = sprintf('testuser1 %s objectlock\n', hash('md5', 'testpass1'));
o2 = MatlabTestServiceClass();
RobotRaconteur.RegisterService('MatlabTestServiceAuth','example.MatlabTestService.MatlabTestObject',o2,authdata);

disp('SERVER READY');
fflush(stdout);
t0 = tic;
i = 0;
while toc(t0) < duration
  RobotRaconteur.ProcessServerRequests(0.05);
  RobotRaconteur.NotifyEvent(o, 'testevent1');
  RobotRaconteur.NotifyEvent(o, 'testevent2', RobotRaconteurEventData({int32(10); int32(i)}));
  i = i + 1;
end
RobotRaconteur.CloseService('MatlabTestService');
disp('SERVER DONE');
end
