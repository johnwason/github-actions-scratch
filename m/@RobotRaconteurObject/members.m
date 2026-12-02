function mem=members(obj)
%members Get the object service definition with members as a string
%
%   See also RobotRaconteurObject/servicedef
mem=RobotRaconteurOct('members',obj.rrobjecttype,obj.rrstubid);
