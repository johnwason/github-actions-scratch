function  obj = subsasgn( obj, S, value )
dummy=RobotRaconteurOct('MemoryOp',obj.rrobjecttype,obj.rrstubid,obj.rrmembername,'write',S,value);

end
