function n=numel(obj, varargin)
% Octave calls numel with index arguments to determine nargout for subsref
if nargin > 1
    n = 1;
    return;
end

n=RobotRaconteurOct('MemoryOp',obj.rrobjecttype,obj.rrstubid,obj.rrmembername,'numel');
