function run_tests(tests)
% run_tests  Run the Robot Raconteur Octave test suite.
%   Expects the C++ robotraconteur_test_server to be running on
%   localhost:22222 (see scripts/test.sh). Exits Octave with status 0 on
%   success and 1 on failure when run non-interactively.
if nargin < 1
  tests = {'basic', 'test1', 'test2', 'rate', 'emptyarray', 'memdims', 'objref', 'subscription', 'warnformat', 'timeout', 'server', 'stress', 'lifecycle'};
end
url1 = 'rr+tcp://localhost:22222?service=RobotRaconteurTestService';
url2 = 'rr+tcp://localhost:22222?service=RobotRaconteurTestService2';
failed = {};
for i = 1:numel(tests)
  t = tests{i};
  fprintf('=== %s ===\n', t);
  try
    switch t
      case 'basic'
        types = RobotRaconteur.GetRegisteredServiceTypes();
        assert(iscell(types));
      case 'test1'
        RobotRaconteurMatlabTest(url1);
      case 'test2'
        RobotRaconteurMatlabTest2(url2);
      case 'rate'
        RobotRaconteurMatlabRateTest();
      case 'emptyarray'
        RobotRaconteurMatlabEmptyArrayTest(url1, url2);
      case 'memdims'
        RobotRaconteurMatlabMemoryWriteDimsTest(url2);
      case 'objref'
        RobotRaconteurMatlabObjRefTest(url2);
      case 'subscription'
        RobotRaconteurMatlabSubscriptionClientTest(url2);
      case 'timeout'
        RobotRaconteurMatlabTimeoutTest(url2);
      case 'stress'
        OctaveStressTest(url1);
      case 'lifecycle'
        modes = {'clear', 'exit', 'shutdown'};
        for m = 1:numel(modes)
          oct_out = getenv('RR_OCT_OUT');
          if isempty(oct_out), oct_out = 'build/oct-build/out/Octave'; end
          octave_cli = getenv('OCTAVE_CLI');
          if isempty(octave_cli), octave_cli = 'octave-cli'; end
          cmd = sprintf(['"%s" --no-gui --norc -p "%s" -p test ' ...
                         '--eval "OctaveLifecycleTest(''%s'')" 2>&1'], octave_cli, oct_out, modes{m});
          [st, out] = system(cmd);
          assert(st == 0 && ~isempty(strfind(out, 'LIFECYCLE OK')), ...
                 sprintf('lifecycle %s failed (status %d): %s', modes{m}, st, out));
        end
      case 'server'
        OctaveServerTestClient();
      case 'warnformat'
        RobotRaconteurMatlabWarnFormatTest(url2);
      otherwise
        error('Unknown test %s', t);
    end
    fprintf('--- %s: PASS\n', t);
  catch e
    fprintf('--- %s: FAIL: %s\n', t, e.message);
    for k = 1:numel(e.stack)
      fprintf('      at %s line %d\n', e.stack(k).name, e.stack(k).line);
    end
    failed{end+1} = t; %#ok<AGROW>
  end
end
if isempty(failed)
  fprintf('ALL TESTS PASSED\n');
  status = 0;
else
  fprintf('FAILED: %s\n', strjoin(failed, ', '));
  status = 1;
end
if ~isguirunning()
  exit(status);
end
end
