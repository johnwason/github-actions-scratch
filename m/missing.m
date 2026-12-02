classdef missing
  % missing  Null value placeholder used by Robot Raconteur for Octave
  %
  %   Octave does not provide the MATLAB "missing" type. Robot Raconteur uses
  %   this class to represent null values (for example, unset varvalue,
  %   structure, list or map fields). Use isa(x, 'missing') to test for null.
  methods
    function disp(obj)
      fprintf('    <missing>\n');
    end
    function tf = ismissing(obj)
      tf = true;
    end
  end
end
