function disconnect(obj)
%disconnect Disconnect a client
%
%    See also RobotRaconteur.DisconnectService
RobotRaconteurOct('Disconnect',obj.rrobjecttype,obj.rrstubid);
