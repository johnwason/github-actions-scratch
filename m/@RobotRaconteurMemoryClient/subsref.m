function  value = subsref( obj, S )
value=RobotRaconteurOct('MemoryOp',obj.rrobjecttype,obj.rrstubid,obj.rrmembername,'read',S);

end
