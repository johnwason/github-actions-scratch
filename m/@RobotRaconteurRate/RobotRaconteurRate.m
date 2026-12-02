classdef RobotRaconteurRate < handle
	% RobotRaconteurRate Rate to stabilize a loop
    %    Rate is used to stabilize the period of a loop. Use
	%    RobotRaconteur.CreateRate() to create rates.
	%
	%    See also RobotRaconteur.CreateRate
	properties (Access = private)
		id
	end

	methods
		function obj=RobotRaconteurRate(frequency)
			obj.id=RobotRaconteurOct('CreateRate',frequency);
		end

		function Sleep(obj)
			% Sleep the calling thread until the current loop period expires
			RobotRaconteurOct('SleepRate',obj.id);
		end

		function delete(obj)
			RobotRaconteurOct('DeleteRate',obj.id);
		end

	end


end
