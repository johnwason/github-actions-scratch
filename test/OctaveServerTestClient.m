function OctaveServerTestClient()
% Client for OctaveServerTestServer, exercising properties, functions,
% structures, errors, events and authentication against an Octave service.
url = 'rr+tcp://localhost:4343?service=MatlabTestService';
c = [];
for k = 1:50
  try
    c = RobotRaconteur.ConnectService(url);
    break;
  catch
    pause(0.2);
  end
end
assert(~isempty(c), 'Could not connect to Octave test server');

global ev1_count ev2_last
ev1_count = 0;
ev2_last = [];
RobotRaconteur.EnableEvents(c);
l1 = addlistener(c, 'testevent1', @on_ev1);
l2 = addlistener(c, 'testevent2', @on_ev2);

c.testfunc1(int32(10), 20);
assert(c.testprop1 == 10);
c.testprop1 = int32(30);
assert(c.testprop1 == 30);
assert(c.testfunc2(int32(20)) == 50);

s = RobotRaconteur.CreateStructure(c, 'example.MatlabTestService.MatlabTestStruct');
s.val1 = int32(38274);
s.val2 = [1.234; 3.14];
c.testprop2 = s;
s2 = c.testprop2;
assert(s2.val1 == 38274);
assert(all(s2.val2 == [1.234; 3.14]));

% Errors thrown by the Octave service are returned to the client
err = '';
try
  c.testerror();
catch e
  err = e.message;
end
assert(~isempty(strfind(err, 'Test error from service')), ['Unexpected error: ' err]);

% Events
t0 = tic;
while (ev1_count < 5 || isempty(ev2_last)) && toc(t0) < 10
  RobotRaconteur.ProcessRequests();
  pause(0.05);
end
assert(ev1_count >= 5, 'testevent1 not received');
assert(ev2_last(1) == 10);
RobotRaconteur.DisconnectService(c);

% Authentication
cred = containers.Map({'password'}, {RobotRaconteurVarValue('testpass1', 'string')});
c2 = RobotRaconteur.ConnectService('rr+tcp://localhost:4343?service=MatlabTestServiceAuth', 'testuser1', cred);
assert(c2.testprop1 == 10);
RobotRaconteur.DisconnectService(c2);
bad = false;
try
  cred2 = containers.Map({'password'}, {RobotRaconteurVarValue('wrong', 'string')});
  c3 = RobotRaconteur.ConnectService('rr+tcp://localhost:4343?service=MatlabTestServiceAuth', 'testuser1', cred2);
  RobotRaconteur.DisconnectService(c3);
catch
  bad = true;
end
assert(bad, 'Authentication with a wrong password succeeded');
disp('CLIENT DONE');
end

function on_ev1()
global ev1_count
ev1_count = ev1_count + 1;
end

function on_ev2(a, b)
global ev2_last
ev2_last = [double(a), double(b)];
end
