classdef RobotRaconteurVarValue < handle
   properties
      data
      datatype
   end

   methods
      function this = RobotRaconteurVarValue(data, datatype)
         this.data = data;
         this.datatype = datatype;
      end
      % MATLAB allows transposing scalar objects; Octave classdef needs explicit methods
      function o = transpose(this)
         o = this;
      end
      function o = ctranspose(this)
         o = this;
      end
   end
end
