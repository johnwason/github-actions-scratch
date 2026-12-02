function RobotRaconteurOct_atexit()
% Internal: shut down the Robot Raconteur node when Octave exits
try
  RobotRaconteurOct('__atexit__');
catch
end
end
