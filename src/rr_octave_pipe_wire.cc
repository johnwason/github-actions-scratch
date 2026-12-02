// Robot Raconteur native GNU Octave binding - pipes and wires
//
// Ported from the Robot Raconteur MATLAB MEX binding, Copyright 2011-2020 Wason Technology, LLC,
// Apache License 2.0.

#include "rr_octave.h"

#include <boost/bind/bind.hpp>
#include <boost/bind/protect.hpp>

boost::recursive_mutex pipeendpoints_lock;
int32_t pipeendpoints_count = 0;
std::map<int32_t, boost::shared_ptr<OctPipeEndpoint> > pipeendpoints;

boost::recursive_mutex wireconnections_lock;
int32_t wireconnections_count = 0;
std::map<int32_t, boost::shared_ptr<OctWireConnection> > wireconnections;

octave_value CreatePipeEndpointOv(int32_t id)
{
    octave_value_list a;
    a(0) = CreateInt32Scalar(RR_OCT_PIPE_ENDPOINT);
    a(1) = CreateInt32Scalar(id);
    return OvCallConstructor("RobotRaconteurPipeEndpoint", a);
}

octave_value CreateWireConnectionOv(int32_t id)
{
    octave_value_list a;
    a(0) = CreateInt32Scalar(RR_OCT_WIRE_CONNECTION);
    a(1) = CreateInt32Scalar(id);
    return OvCallConstructor("RobotRaconteurWireConnection", a);
}

static octave_value EmptyDoubleRow() { return octave_value(Matrix(1, 0)); }

static Cell GetCellArgs(const octave_value& S)
{
    octave_value c = OvGetField(S, 1, "subs");
    if (!c.is_defined())
        return Cell();
    if (!c.iscell())
        throw InvalidArgumentException("RobotRaconteur object expects function arguments in a cell");
    return c.cell_value();
}

// OctPipeEndpoint

static void send_handler(
    uint32_t packetnumber, const RR_SHARED_PTR<RobotRaconteurException>& err,
    boost::function<void(const RR_SHARED_PTR<uint32_t>&, const RR_SHARED_PTR<RobotRaconteurException>&)> handler)
{
    handler(RR_MAKE_SHARED<uint32_t>(packetnumber), err);
}

uint32_t OctPipeEndpoint::SendPacket(const RR_INTRUSIVE_PTR<MessageElement>& packet)
{
    RR_SHARED_PTR<RobotRaconteur::detail::sync_async_handler<uint32_t> > t =
        RR_MAKE_SHARED<RobotRaconteur::detail::sync_async_handler<uint32_t> >();
    AsyncSendPacketBase(
        packet,
        boost::bind(&send_handler, RR_BOOST_PLACEHOLDERS(_1), RR_BOOST_PLACEHOLDERS(_2),
                    boost::protect(boost::bind(&RobotRaconteur::detail::sync_async_handler<uint32_t>::operator(), t,
                                               RR_BOOST_PLACEHOLDERS(_1), RR_BOOST_PLACEHOLDERS(_2)))));

    return (*t->end());
}

RR_INTRUSIVE_PTR<MessageElement> OctPipeEndpoint::ReceivePacket()
{
    return rr_cast<MessageElement>(ReceivePacketBase());
}

RR_INTRUSIVE_PTR<MessageElement> OctPipeEndpoint::PeekNextPacket() { return rr_cast<MessageElement>(PeekPacketBase()); }

RR_INTRUSIVE_PTR<MessageElement> OctPipeEndpoint::ReceivePacketWait(int32_t timeout)
{
    return rr_cast<MessageElement>(ReceivePacketBaseWait(timeout));
}

RR_INTRUSIVE_PTR<MessageElement> OctPipeEndpoint::PeekNextPacketWait(int32_t timeout)
{
    return rr_cast<MessageElement>(PeekPacketBaseWait(timeout));
}

bool OctPipeEndpoint::TryReceivePacketWait(RR_INTRUSIVE_PTR<MessageElement>& packet, int32_t timeout, bool peek)
{
    RR_INTRUSIVE_PTR<RRValue> o;
    if (!TryReceivePacketBaseWait(o, timeout, peek))
        return false;

    packet = rr_cast<MessageElement>(o);
    return true;
}

OctPipeEndpoint::OctPipeEndpoint(const RR_SHARED_PTR<PipeBase>& parent, int32_t index, uint32_t endpoint,
                                 const RR_SHARED_PTR<TypeDefinition>& Type, bool unreliable,
                                 MemberDefinition_Direction direction)
    : PipeEndpointBase(parent, index, endpoint, unreliable, direction)
{
    this->Type = Type;
    this->pipeendpointid = 0;
}

void OctPipeEndpoint::fire_PipeEndpointClosedCallback()
{
    // Runs on RR thread: only manipulates the id map
    if (pipeendpointid != 0)
    {
        boost::recursive_mutex::scoped_lock lock(pipeendpoints_lock);
        try
        {
            pipeendpoints.erase(pipeendpointid);
        }
        catch (...)
        {}
    }
}

void OctPipeEndpoint::Close()
{
    PipeEndpointBase::Close();

    if (pipeendpointid != 0)
    {
        boost::recursive_mutex::scoped_lock lock(pipeendpoints_lock);
        try
        {
            pipeendpoints.erase(pipeendpointid);
        }
        catch (...)
        {}
    }
}

RR_SHARED_PTR<ServiceStub> OctPipeEndpoint::GetStub()
{
    RR_SHARED_PTR<PipeBase> p1 = GetParent();
    RR_SHARED_PTR<PipeClientBase> p2 = RR_DYNAMIC_POINTER_CAST<PipeClientBase>(p1);
    if (!p2)
        return RR_SHARED_PTR<ServiceStub>();
    return p2->GetStub();
}

void OctPipeEndpoint::fire_PacketReceivedEvent() {}

void OctPipeEndpoint::fire_PacketAckReceivedEvent(uint32_t packetnum) { RR_UNUSED(packetnum); }

octave_value OctPipeEndpoint::subsref(const octave_value& S)
{
    if (!S.is_defined() || !S.isstruct())
        throw InvalidArgumentException("RobotRaconteurOct error");

    octave_idx_type c1 = OvNumel(S);

    if (c1 == 0)
        throw InvalidArgumentException("RobotRaconteur object expects 'dot' notation");

    std::string type = ovToString(OvGetField(S, 0, "type"));
    if (type != ".")
        throw InvalidArgumentException("RobotRaconteur object expects 'dot' notation");

    octave_value subs0 = OvGetField(S, 0, "subs");
    if (!ovIsString(subs0))
        throw InvalidArgumentException("RobotRaconteur object expects 'dot' notation");
    std::string membername = ovToString(subs0);

    if (c1 == 1)
    {
        if (membername == "Available")
        {
            int32_t av = (int)Available();
            return CreateInt32Scalar(av);
        }
        else if (membername == "IsUnreliable")
        {
            return CreateLogicalScalar(IsUnreliable());
        }
        else if (membername == "Direction")
        {
            return CreateInt32Scalar((int32_t)this->Direction());
        }
        else
        {
            throw InvalidArgumentException("Unknown property for PipeEndpoint");
        }
    }

    if (c1 != 2)
        throw InvalidArgumentException("PipeEndpoint expects a function request");

    std::string type2 = ovToString(OvGetField(S, 1, "type"));
    if (type2 != "()")
        throw InvalidArgumentException("PipeEndpoint expects a function request");

    Cell cell_args = GetCellArgs(S);

    if (membername == "ReceivePacket")
    {
        if (cell_args.numel() != 0)
            throw InvalidArgumentException("ReceivePacket expects zero arguments");
        return UnpackMessageElementToOv(ReceivePacket(), Type, rr_cast<PipeClientBase>(GetParent())->GetStub());
    }

    if (membername == "PeekNextPacket")
    {
        if (cell_args.numel() != 0)
            throw InvalidArgumentException("PeekNextPacket expects zero arguments");
        return UnpackMessageElementToOv(PeekNextPacket(), Type, rr_cast<PipeClientBase>(GetParent())->GetStub());
    }

    if (membername == "ReceivePacketWait")
    {
        int32_t timeout = 0;
        if (cell_args.numel() == 0)
        {
            timeout = RR_TIMEOUT_INFINITE;
        }
        else if (cell_args.numel() == 1)
        {
            timeout = ovToTimeoutAdjusted(cell_args(0));
        }
        else
        {
            throw InvalidArgumentException("ReceivePacketWait expects zero or one arguments");
        }

        return UnpackMessageElementToOv(ReceivePacketWait(timeout), Type,
                                        rr_cast<PipeClientBase>(GetParent())->GetStub());
    }

    if (membername == "PeekNextPacketWait")
    {
        int32_t timeout = 0;
        if (cell_args.numel() == 0)
        {
            timeout = RR_TIMEOUT_INFINITE;
        }
        else if (cell_args.numel() == 1)
        {
            timeout = ovToTimeoutAdjusted(cell_args(0));
        }
        else
        {
            throw InvalidArgumentException("PeekNextPacketWait expects zero or one arguments");
        }

        return UnpackMessageElementToOv(PeekNextPacketWait(timeout), Type,
                                        rr_cast<PipeClientBase>(GetParent())->GetStub());
    }

    if (membername == "TryReceivePacketWait")
    {
        int32_t timeout = RR_TIMEOUT_INFINITE;
        bool peek = false;

        if (cell_args.numel() == 0)
        {}
        else if (cell_args.numel() == 1)
        {
            timeout = ovToTimeoutAdjusted(cell_args(0));
        }
        else if (cell_args.numel() == 2)
        {
            timeout = ovToTimeoutAdjusted(cell_args(0));
            peek = GetLogicalScalar(cell_args(1));
        }
        else
        {
            throw InvalidArgumentException("TryReceivePacketWait expects zero, one, or two arguments");
        }

        RR_INTRUSIVE_PTR<MessageElement> o;
        bool r = TryReceivePacketWait(o, timeout, peek);
        Cell r2(dim_vector(2, 1));
        if (!r)
        {
            r2(0) = CreateLogicalScalar(false);
            r2(1) = EmptyDoubleRow();
        }
        else
        {
            octave_value ov_o = UnpackMessageElementToOv(o, Type, rr_cast<PipeClientBase>(GetParent())->GetStub());
            r2(0) = CreateLogicalScalar(true);
            r2(1) = ov_o;
        }
        return octave_value(r2);
    }

    if (membername == "SendPacket")
    {
        if (cell_args.numel() != 1)
            throw InvalidArgumentException("SendPacket expects one argument");
        octave_value packet = cell_args(0);
        SendPacket(PackOvToMessageElement(packet, Type, rr_cast<PipeClientBase>(GetParent())->GetStub()));
        return EmptyDoubleRow();
    }

    if (membername == "Close")
    {
        if (cell_args.numel() != 0)
            throw InvalidArgumentException("Close expects zero arguments");
        Close();
        return EmptyDoubleRow();
    }

    throw InvalidArgumentException("Unknown function");
}

void OctPipeEndpoint::subsasgn(const octave_value& S, const octave_value& value)
{
    RR_UNUSED(S);
    RR_UNUSED(value);
    throw InvalidArgumentException("Invalid for pipe endpoint");
}

// OctPipeClient

RR_SHARED_PTR<OctPipeEndpoint> OctPipeClient::Connect(int32_t index)
{
    RR_SHARED_PTR<RobotRaconteur::detail::sync_async_handler<PipeEndpointBase> > t =
        RR_MAKE_SHARED<RobotRaconteur::detail::sync_async_handler<RobotRaconteur::PipeEndpointBase> >();
    AsyncConnect_internal(index,
                          boost::bind(&RobotRaconteur::detail::sync_async_handler<PipeEndpointBase>::operator(), t,
                                      RR_BOOST_PLACEHOLDERS(_1), RR_BOOST_PLACEHOLDERS(_2)),
                          boost::numeric_cast<int32_t>(GetNode()->GetRequestTimeout()));
    boost::shared_ptr<OctPipeEndpoint> o = boost::dynamic_pointer_cast<OctPipeEndpoint>(t->end());
    if (!o)
        throw InternalErrorException("Internal error, invalid pipe endpoint type");
    o->Type = Type;

    return o;
}

OctPipeClient::OctPipeClient(const std::string& name, const RR_SHARED_PTR<ServiceStub>& stub,
                             const RR_SHARED_PTR<TypeDefinition>& Type, bool unreliable,
                             MemberDefinition_Direction direction)
    : PipeClientBase(name, stub, unreliable, direction)
{
    this->Type = Type;
    this->rawelements = true;
}

RR_SHARED_PTR<PipeEndpointBase> OctPipeClient::CreateNewPipeEndpoint(int32_t index, bool unreliable,
                                                                     MemberDefinition_Direction direction)
{
    return RR_MAKE_SHARED<OctPipeEndpoint>(rr_cast<OctPipeClient>(shared_from_this()), index, 0, Type, unreliable,
                                           direction);
}

// OctWireConnection

RR_INTRUSIVE_PTR<MessageElement> OctWireConnection::GetInValue()
{
    return RRPrimUtil<RR_INTRUSIVE_PTR<MessageElement> >::PreUnpack(GetInValueBase());
}

RR_INTRUSIVE_PTR<MessageElement> OctWireConnection::GetOutValue()
{
    return RRPrimUtil<RR_INTRUSIVE_PTR<MessageElement> >::PreUnpack(GetOutValueBase());
}

void OctWireConnection::SetOutValue(const RR_INTRUSIVE_PTR<MessageElement>& value)
{
    SetOutValueBase(RRPrimUtil<RR_INTRUSIVE_PTR<MessageElement> >::PrePack(value));
}

OctWireConnection::OctWireConnection(const RR_SHARED_PTR<WireBase>& parent, uint32_t endpoint,
                                     const RR_SHARED_PTR<TypeDefinition>& Type, MemberDefinition_Direction direction)
    : WireConnectionBase(parent, endpoint, direction)
{
    this->Type = Type;
    this->wireconnectionid = 0;
}

void OctWireConnection::fire_WireValueChanged(const RR_INTRUSIVE_PTR<RRValue>& value, TimeSpec time)
{
    RR_UNUSED(value);
    RR_UNUSED(time);
}

void OctWireConnection::fire_WireClosedCallback()
{
    // Runs on RR thread: only manipulates the id map
    if (wireconnectionid != 0)
    {
        boost::recursive_mutex::scoped_lock lock(wireconnections_lock);
        try
        {
            wireconnections.erase(wireconnectionid);
        }
        catch (...)
        {}
    }
}

void OctWireConnection::Close()
{
    WireConnectionBase::Close();

    if (wireconnectionid != 0)
    {
        boost::recursive_mutex::scoped_lock lock(wireconnections_lock);
        try
        {
            wireconnections.erase(wireconnectionid);
        }
        catch (...)
        {}
    }
}

RR_SHARED_PTR<ServiceStub> OctWireConnection::GetStub()
{
    RR_SHARED_PTR<WireBase> p1 = GetParent();
    RR_SHARED_PTR<WireClientBase> p2 = RR_DYNAMIC_POINTER_CAST<WireClientBase>(p1);
    if (!p2)
        return RR_SHARED_PTR<ServiceStub>();
    return p2->GetStub();
}

octave_value TimeSpecToOv(const TimeSpec& t)
{
    octave_scalar_map m;
    m.assign("seconds", octave_value(octave_int64(t.seconds)));
    m.assign("nanoseconds", octave_value(octave_int32(t.nanoseconds)));
    return octave_value(m);
}

octave_value OctWireConnection::subsref(const octave_value& S)
{
    if (!S.is_defined() || !S.isstruct())
        throw InvalidArgumentException("RobotRaconteurOct error");

    octave_idx_type c1 = OvNumel(S);

    if (c1 == 0)
        throw InvalidArgumentException("RobotRaconteur object expects 'dot' notation");

    std::string type = ovToString(OvGetField(S, 0, "type"));
    if (type != ".")
        throw InvalidArgumentException("RobotRaconteur object expects 'dot' notation");

    octave_value subs0 = OvGetField(S, 0, "subs");
    if (!ovIsString(subs0))
        throw InvalidArgumentException("RobotRaconteur object expects 'dot' notation");
    std::string membername = ovToString(subs0);

    if (c1 == 1)
    {
        if (membername == "InValue")
        {
            return UnpackMessageElementToOv(GetInValue(), Type, rr_cast<WireClientBase>(GetParent())->GetStub());
        }

        if (membername == "OutValue")
        {
            return UnpackMessageElementToOv(GetOutValue(), Type, rr_cast<WireClientBase>(GetParent())->GetStub());
        }

        if (membername == "LastValueReceivedTime")
        {
            TimeSpec t = GetLastValueReceivedTime();
            return TimeSpecToOv(t);
        }

        if (membername == "LastValueSentTime")
        {
            TimeSpec t = GetLastValueSentTime();
            return TimeSpecToOv(t);
        }

        if (membername == "InValueValid")
        {
            return CreateLogicalScalar(GetInValueValid());
        }

        if (membername == "OutValueValid")
        {
            return CreateLogicalScalar(GetOutValueValid());
        }

        if (membername == "Direction")
        {
            return CreateInt32Scalar((int32_t)this->Direction());
        }

        if (membername == "InValueLifespan")
        {
            double d = GetInValueLifespan();
            if (d < 0.0)
            {
                return CreateDoubleScalar(d);
            }
            else
            {
                return CreateDoubleScalar(d / 1000.0);
            }
        }

        if (membername == "OutValueLifespan")
        {
            double d = GetOutValueLifespan();
            if (d < 0.0)
            {
                return CreateDoubleScalar(d);
            }
            else
            {
                return CreateDoubleScalar(d / 1000.0);
            }
        }

        throw InvalidArgumentException("Unknown property for WireConnection");
    }

    if (c1 != 2)
        throw InvalidArgumentException("WireConnection expects a function request");

    std::string type2 = ovToString(OvGetField(S, 1, "type"));
    if (type2 != "()")
        throw InvalidArgumentException("WireConnection expects a function request");

    Cell cell_args = GetCellArgs(S);

    if (membername == "Close")
    {
        if (cell_args.numel() != 0)
            throw InvalidArgumentException("Close expects zero arguments");
        Close();
        return EmptyDoubleRow();
    }

    if (membername == "WaitInValueValid")
    {
        int32_t timeout = 0;
        if (cell_args.numel() == 0)
        {
            timeout = RR_TIMEOUT_INFINITE;
        }
        else if (cell_args.numel() == 1)
        {
            timeout = ovToTimeoutAdjusted(cell_args(0));
        }
        else
        {
            throw InvalidArgumentException("WaitInValueValid expects zero or one arguments");
        }

        bool r = WaitInValueValid(timeout);
        return CreateLogicalScalar(r);
    }

    if (membername == "WaitOutValueValid")
    {
        int32_t timeout = 0;
        if (cell_args.numel() == 0)
        {
            timeout = RR_TIMEOUT_INFINITE;
        }
        else if (cell_args.numel() == 1)
        {
            timeout = ovToTimeoutAdjusted(cell_args(0));
        }
        else
        {
            throw InvalidArgumentException("WaitOutValueValid expects zero or one arguments");
        }

        bool r = WaitOutValueValid(timeout);
        return CreateLogicalScalar(r);
    }

    throw InvalidArgumentException("Unknown function");
}

void OctWireConnection::subsasgn(const octave_value& S, const octave_value& value)
{
    if (!S.is_defined() || !S.isstruct())
        throw InvalidArgumentException("RobotRaconteurOct error");

    octave_idx_type c1 = OvNumel(S);

    if (c1 == 0)
        throw InvalidArgumentException("RobotRaconteur object expects 'dot' notation");

    std::string type = ovToString(OvGetField(S, 0, "type"));
    if (type != ".")
        throw InvalidArgumentException("RobotRaconteur object expects 'dot' notation");

    std::string membername = ovToString(OvGetField(S, 0, "subs"));

    if (c1 == 1)
    {
        if (membername == "OutValue")
        {
            SetOutValue(PackOvToMessageElement(value, Type, rr_cast<WireClientBase>(GetParent())->GetStub()));
            return;
        }

        if (membername == "InValueLifespan")
        {
            double d = GetDoubleScalar(value);
            if (d < 0.0)
            {
                SetInValueLifespan(-1);
            }
            else
            {
                SetInValueLifespan(boost::numeric_cast<int32_t>(d * 1000.0));
            }
            return;
        }

        if (membername == "OutValueLifespan")
        {
            double d = GetDoubleScalar(value);
            if (d < 0.0)
            {
                SetOutValueLifespan(-1);
            }
            else
            {
                SetOutValueLifespan(boost::numeric_cast<int32_t>(d * 1000.0));
            }
            return;
        }
    }
    throw InvalidArgumentException("Unknown function");
}

// OctWireClient

RR_SHARED_PTR<OctWireConnection> OctWireClient::Connect()
{
    RR_SHARED_PTR<RobotRaconteur::detail::sync_async_handler<WireConnectionBase> > t =
        RR_MAKE_SHARED<RobotRaconteur::detail::sync_async_handler<WireConnectionBase> >();
    AsyncConnect_internal(boost::bind(&RobotRaconteur::detail::sync_async_handler<WireConnectionBase>::operator(), t,
                                      RR_BOOST_PLACEHOLDERS(_1), RR_BOOST_PLACEHOLDERS(_2)),
                          boost::numeric_cast<int32_t>(GetNode()->GetRequestTimeout()));

    boost::shared_ptr<OctWireConnection> o = boost::dynamic_pointer_cast<OctWireConnection>(t->end());
    if (!o)
        throw InternalErrorException("Internal error, invalid wire connection type");
    o->Type = Type;
    return o;
}

OctWireClient::OctWireClient(const std::string& name, const RR_SHARED_PTR<ServiceStub>& stub,
                             const RR_SHARED_PTR<TypeDefinition>& Type, MemberDefinition_Direction direction)
    : WireClientBase(name, stub, direction)
{
    this->Type = Type;
    this->rawelements = true;
}

RR_SHARED_PTR<WireConnectionBase> OctWireClient::CreateNewWireConnection(MemberDefinition_Direction direction)
{
    return RR_MAKE_SHARED<OctWireConnection>(rr_cast<OctWireClient>(shared_from_this()), 0, Type, direction);
}

octave_value OctWireClient::PeekInValue()
{
    TimeSpec ts;
    RR_INTRUSIVE_PTR<MessageElement> m = RR_DYNAMIC_POINTER_CAST<MessageElement>(PeekInValueBase(ts));
    return UnpackMessageElementToOv(m, Type, GetStub());
}

octave_value OctWireClient::PeekOutValue()
{
    TimeSpec ts;
    RR_INTRUSIVE_PTR<MessageElement> m = RR_DYNAMIC_POINTER_CAST<MessageElement>(PeekOutValueBase(ts));
    return UnpackMessageElementToOv(m, Type, GetStub());
}

void OctWireClient::PokeOutValue(const octave_value& value)
{
    RR_INTRUSIVE_PTR<MessageElement> m = PackOvToMessageElement(value, Type, GetStub());
    PokeOutValueBase(m);
}
