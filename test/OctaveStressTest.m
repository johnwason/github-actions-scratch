function OctaveStressTest(url)
% Stress and robustness tests for the native Octave binding
global ev_count cb_calls async_done async_err

%% Callbacks served while an async call is in flight
c = RobotRaconteur.ConnectService(url);
cb_calls = 0;
c.cb1 = @() cb_inc();
c.cb2 = @(d1, d2) cb_inc();
c.cb3 = @(d1, d2) d1 + d2 + 3.14;
c.cb_meaning_of_life = @() int32(42);
c.cb_errtest = @() error('cbtest:err', 'error thrown in callback');
async_done = false; async_err = 'unset';
c.async_test_callbacks(@async_handler, 1, 30);
wait_for('async_done', true, 30);
assert(isempty(async_err), ['test_callbacks failed: ' async_err]);
assert(cb_calls >= 2);

%% Remote errors propagate as Octave errors
try
  c.func_errtest();
  error('expected error');
catch e
  assert(~isempty(strfind(e.message, 'This is a test')), e.message);
end
try
  c.func_errtest2();
  error('expected error');
catch e
  assert(~isempty(strfind(e.message, 'testexception1')), e.message);
end

%% Event flood, with an event handler that errors every other call
ev_count = 0;
RobotRaconteur.EnableEvents(c);
l = addlistener(c, 'ev1', @() ev_handler());
for i = 1:50
  c.func1();
end
wait_for('ev_count', 50, 20);
assert(ev_count >= 50, sprintf('only %d events', ev_count));
delete(l);
RobotRaconteur.DisableEvents(c);

%% Many async operations in flight
global async_count_n
async_count_n = 0;
for i = 1:200
  c.async_get_d1(@(p, v, err) async_count(err), i, 10);
end
wait_for('async_count_n', 200, 30);
assert(async_count_n == 200, sprintf('only %d async results', async_count_n));

%% Callback cleared (set to []) while connected
c.cb1 = [];
RobotRaconteur.DisconnectService(c);

%% Rapid connect / disconnect, dropping objects without disconnect
for i = 1:20
  c2 = RobotRaconteur.ConnectService(url);
  assert(c2.d1 == 12.345);
  if mod(i, 2) == 0
    RobotRaconteur.DisconnectService(c2);
  end
end
clear c2
RobotRaconteur.ProcessRequests();

%% Large array round trip
c3 = RobotRaconteur.ConnectService(url);
c3.d2 = test_vectors_get('ts1.d2.to_service', 'double')';
RobotRaconteur.DisconnectService(c3);
end

function cb_inc()
global cb_calls
cb_calls = cb_calls + 1;
end

function async_handler(p, err)
global async_done async_err
async_err = err;
async_done = true;
end

function async_count(err)
global async_count_n
assert(isempty(err));
async_count_n = async_count_n + 1;
end

function ev_handler()
global ev_count
ev_count = ev_count + 1;
if mod(ev_count, 2) == 0
  error('evtest:err', 'error thrown in event handler %d', ev_count);
end
end

function wait_for(global_name, target, timeout)
% Anonymous functions capture values, so read the global by name each time
eval(['global ' global_name]);
t0 = tic;
while ~(eval(global_name) >= target) && toc(t0) < timeout
  RobotRaconteur.ProcessRequests();
  pause(0.01);
end
end
