// Robot Raconteur native GNU Octave binding - service subscriptions
//
// Ported from the Robot Raconteur MATLAB MEX binding, Copyright 2011-2020 Wason Technology, LLC,
// Apache License 2.0.

#include "rr_octave.h"

#include <boost/algorithm/string.hpp>
#include <boost/foreach.hpp>
#include <boost/bind/bind.hpp>

// ---------------------------------------------------------------------------------------------
// Globals
// ---------------------------------------------------------------------------------------------

boost::recursive_mutex servicesubscriptions_lock;
int32_t serviceinfo2subscriptions_count = 0;
std::map<int32_t, boost::shared_ptr<OctServiceInfo2Subscription> > serviceinfo2subscriptions;
int32_t servicesubscriptions_count = 0;
std::map<int32_t, boost::shared_ptr<OctServiceSubscription> > servicesubscriptions;
int32_t wiresubscriptions_count = 0;
std::map<int32_t, boost::shared_ptr<OctWireSubscription> > wiresubscriptions;
int32_t pipesubscriptions_count = 0;
std::map<int32_t, boost::shared_ptr<OctPipeSubscription> > pipesubscriptions;
int32_t subobjectsubscriptions_count = 0;
std::map<int32_t, boost::shared_ptr<OctSubObjectSubscription> > subobjectsubscriptions;

// ---------------------------------------------------------------------------------------------
// Local helpers
// ---------------------------------------------------------------------------------------------

namespace
{

void check_S(const octave_value& S)
{
    if (!S.is_defined() || !S.isstruct())
        throw InvalidArgumentException("RobotRaconteurOct error");
}

std::string S_type(const octave_value& S, octave_idx_type i) { return ovToString(OvGetField(S, i, "type")); }

std::string S_subs_string(const octave_value& S, octave_idx_type i)
{
    return ovToString(OvGetField(S, i, "subs"));
}

bool S_subs_is_char(const octave_value& S, octave_idx_type i) { return ovIsString(OvGetField(S, i, "subs")); }

Cell S_args(const octave_value& S, octave_idx_type i)
{
    octave_value a = OvGetField(S, i, "subs");
    if (!a.is_defined() || !a.iscell())
        throw InvalidArgumentException("RobotRaconteur object expects cell arguments");
    return a.cell_value();
}

octave_value empty_1x0() { return octave_value(Matrix(1, 0)); }

bool is_logical_scalar_true(const octave_value& v)
{
    return v.is_defined() && v.islogical() && v.numel() == 1 && v.bool_array_value()(0);
}

// Read a field of a struct or an old-style class object (e.g. RobotRaconteurObject)
octave_value struct_or_object_field(const octave_value& v, const std::string& name)
{
    if (!v.is_defined())
        return octave_value();
    if (v.isstruct())
        return OvGetField(v, 0, name);
    if (v.isobject())
    {
        octave_map m = v.map_value();
        if (!m.isfield(name) || m.numel() < 1)
            return octave_value();
        return m.contents(name)(0);
    }
    return octave_value();
}

octave_value make_handle_object(const std::string& classname, int32_t type, int32_t id)
{
    octave_value_list a;
    a(0) = CreateInt32Scalar(type);
    a(1) = CreateInt32Scalar(id);
    return OvCallConstructor(classname, a);
}

// Return the Octave object for a stub, registering the stub if it has not been registered yet
octave_value stub_to_ov(const boost::shared_ptr<OctServiceStub>& stub)
{
    if (stub->stubptr)
    {
        return *stub->stubptr;
    }
    boost::recursive_mutex::scoped_lock lock(stubs_lock);
    stubcount++;
    int stubid = stubcount;
    stub->stubid = stubid;
    octave_value o = OctaveObjectFromOctStub(stub);
    stubs.insert(std::make_pair(stubid, stub));
    return o;
}

boost::shared_ptr<OctServiceStub> stub_from_ov(const octave_value& v)
{
    octave_value rrstubid_ov = struct_or_object_field(v, "rrstubid");
    int32_t rrstubid = ::GetInt32Scalar(rrstubid_ov);

    boost::recursive_mutex::scoped_lock lock(stubs_lock);
    std::map<int32_t, boost::shared_ptr<OctServiceStub> >::iterator e = stubs.find(rrstubid);
    if (e == stubs.end())
        throw InvalidArgumentException("Invalid client connection");
    return e->second;
}

int32_t args_timeout(const Cell& cell_args, const std::string& errmsg)
{
    if (cell_args.numel() == 0)
    {
        return RR_TIMEOUT_INFINITE;
    }
    else if (cell_args.numel() == 1)
    {
        return ovToTimeoutAdjusted(cell_args(0));
    }
    throw InvalidArgumentException(errmsg);
}

} // namespace

// ---------------------------------------------------------------------------------------------
// OctServiceInfo2Subscription
// ---------------------------------------------------------------------------------------------

OctServiceInfo2Subscription::OctServiceInfo2Subscription(
    const boost::shared_ptr<ServiceInfo2Subscription>& subscription)
{
    this->subscription = subscription;
    servicesubscriptionid = 0;
}

octave_value OctServiceInfo2Subscription::subsref(const octave_value& S)
{
    check_S(S);

    int c1 = (int)OvNumel(S);

    if (c1 == 0)
        throw InvalidArgumentException("RobotRaconteur object expects 'dot' notation");

    std::string type = S_type(S, 0);
    if (type != ".")
        throw InvalidArgumentException("RobotRaconteur object expects 'dot' notation");

    if (!S_subs_is_char(S, 0))
        throw InvalidArgumentException("RobotRaconteur object expects 'dot' notation");

    std::string membername = S_subs_string(S, 0);

    if (c1 != 2)
        throw InvalidArgumentException("ServiceSubscription expects a function request");

    std::string type2 = S_type(S, 1);
    if (type2 != "()")
        throw InvalidArgumentException("ServiceSubscription expects a function request");

    Cell cell_args = S_args(S, 1);

    if (membername == "GetDetectedServiceInfo2")
    {
        return GetDetectedServiceInfo2();
    }

    if (membername == "Close")
    {
        if (cell_args.numel() != 0)
            throw InvalidArgumentException("Close expects zero arguments");
        Close();
        return empty_1x0();
    }

    throw InvalidArgumentException("Unknown function for ServiceSubscription");
}

void OctServiceInfo2Subscription::subsasgn(const octave_value& S, const octave_value& value)
{
    RR_UNUSED(S);
    RR_UNUSED(value);
    throw InvalidArgumentException("Unknown function");
}

octave_value OctServiceInfo2Subscription::GetDetectedServiceInfo2()
{
    std::map<ServiceSubscriptionClientID, ServiceInfo2> infos = subscription->GetDetectedServiceInfo2();

    octave_value o = OvCreateMap("char");

    typedef std::map<ServiceSubscriptionClientID, ServiceInfo2>::value_type e_type;

    BOOST_FOREACH (e_type e, infos)
    {
        std::string k = e.first.NodeID.ToString("D") + "," + e.first.ServiceName;
        OvMapSet(o, octave_value(k), ServiceInfo2ToOv(e.second));
    }

    return o;
}

void OctServiceInfo2Subscription::Close()
{
    {
        boost::recursive_mutex::scoped_lock lock(servicesubscriptions_lock);
        if (servicesubscriptionid != 0)
        {
            serviceinfo2subscriptions.erase(servicesubscriptionid);
        }
    }

    subscription->Close();
}

// ---------------------------------------------------------------------------------------------
// OctServiceSubscription
// ---------------------------------------------------------------------------------------------

OctServiceSubscription::OctServiceSubscription() { servicesubscriptionid = 0; }

void OctServiceSubscription::Init(const boost::shared_ptr<ServiceSubscription>& subscription)
{
    RR_WEAK_PTR<OctServiceSubscription> weak_this = shared_from_this();
    this->subscription = subscription;
    // Called on RR worker threads; only stores strings, never touches the interpreter
    subscription->AddClientConnectFailedListener(boost::bind(&OctServiceSubscription::ClientConnectFailed, weak_this,
                                                             RR_BOOST_PLACEHOLDERS(_1), RR_BOOST_PLACEHOLDERS(_2),
                                                             RR_BOOST_PLACEHOLDERS(_3), RR_BOOST_PLACEHOLDERS(_4)));
}

void OctServiceSubscription::ClientConnectFailed(RR_WEAK_PTR<OctServiceSubscription> this_,
                                                 const boost::shared_ptr<ServiceSubscription>& subscription,
                                                 const ServiceSubscriptionClientID& id,
                                                 const std::vector<std::string>& url,
                                                 const RR_SHARED_PTR<RobotRaconteurException>& err)
{
    RR_SHARED_PTR<OctServiceSubscription> this1 = this_.lock();
    if (!this1)
        return;
    this1->ClientConnectFailed1(subscription, id, url, err);
}

void OctServiceSubscription::ClientConnectFailed1(const boost::shared_ptr<ServiceSubscription>& subscription,
                                                  const ServiceSubscriptionClientID& id,
                                                  const std::vector<std::string>& url,
                                                  const RR_SHARED_PTR<RobotRaconteurException>& err)
{
    RR_UNUSED(subscription);

    boost::mutex::scoped_lock lock(this_lock);
    std::string msg = "Client connect failed: " + id.NodeID.ToString() + " url: " + boost::join(url, ",") +
                      " error: " + (err ? err->ToString() : std::string("unknown"));
    connect_failures.push_back(msg);
    while (connect_failures.size() > 50)
    {
        connect_failures.pop_back();
    }
}

octave_value OctServiceSubscription::subsref(const octave_value& S)
{
    check_S(S);

    int c1 = (int)OvNumel(S);

    if (c1 == 0)
        throw InvalidArgumentException("RobotRaconteur object expects 'dot' notation");

    std::string type = S_type(S, 0);
    if (type != ".")
        throw InvalidArgumentException("RobotRaconteur object expects 'dot' notation");

    if (!S_subs_is_char(S, 0))
        throw InvalidArgumentException("RobotRaconteur object expects 'dot' notation");

    std::string membername = S_subs_string(S, 0);

    if (c1 != 2)
        throw InvalidArgumentException("ServiceSubscription expects a function request");

    std::string type2 = S_type(S, 1);
    if (type2 != "()")
        throw InvalidArgumentException("ServiceSubscription expects a function request");

    Cell cell_args = S_args(S, 1);

    if (membername == "GetConnectedClients")
    {
        return GetConnectedClients();
    }

    if (membername == "Close")
    {
        if (cell_args.numel() != 0)
            throw InvalidArgumentException("Close expects zero arguments");
        Close();
        return empty_1x0();
    }

    if (membername == "SubscribeWire")
    {
        octave_idx_type n_args = cell_args.numel();
        if (n_args != 1 && n_args != 2)
            throw InvalidArgumentException("SubscribeWire expects one argument");

        std::string wire_name = ovToString(cell_args(0));
        std::string service_path;
        if (n_args == 2)
        {
            service_path = ovToString(cell_args(1));
        }

        boost::shared_ptr<WireSubscription<RR_INTRUSIVE_PTR<MessageElement> > > sub1 =
            subscription->SubscribeWire<RR_INTRUSIVE_PTR<MessageElement> >(wire_name, service_path);
        boost::shared_ptr<OctWireSubscription> sub2 = boost::make_shared<OctWireSubscription>(shared_from_this(), sub1);

        boost::recursive_mutex::scoped_lock lock(servicesubscriptions_lock);
        wiresubscriptions_count++;
        sub2->wiresubscriptionid = wiresubscriptions_count;
        wiresubscriptions.insert(std::make_pair(sub2->wiresubscriptionid, sub2));

        return make_handle_object("RobotRaconteurWireSubscription", RR_OCT_WIRE_SUBSCRIPTION,
                                  sub2->wiresubscriptionid);
    }

    if (membername == "SubscribePipe")
    {
        octave_idx_type n_args = cell_args.numel();
        if (n_args != 1 && n_args != 2)
            throw InvalidArgumentException("SubscribePipe expects one argument");

        std::string pipe_name = ovToString(cell_args(0));
        std::string service_path;
        if (n_args == 2)
        {
            service_path = ovToString(cell_args(1));
        }

        boost::shared_ptr<PipeSubscription<RR_INTRUSIVE_PTR<MessageElement> > > sub1 =
            subscription->SubscribePipe<RR_INTRUSIVE_PTR<MessageElement> >(pipe_name, service_path);
        boost::shared_ptr<OctPipeSubscription> sub2 = boost::make_shared<OctPipeSubscription>(shared_from_this(), sub1);

        boost::recursive_mutex::scoped_lock lock(servicesubscriptions_lock);
        pipesubscriptions_count++;
        sub2->pipesubscriptionid = pipesubscriptions_count;
        pipesubscriptions.insert(std::make_pair(sub2->pipesubscriptionid, sub2));

        return make_handle_object("RobotRaconteurPipeSubscription", RR_OCT_PIPE_SUBSCRIPTION,
                                  sub2->pipesubscriptionid);
    }

    if (membername == "SubscribeSubObject")
    {
        if (cell_args.numel() != 1)
            throw InvalidArgumentException("SubscribeSubObject expects one argument");

        std::string service_path = ovToString(cell_args(0));

        boost::shared_ptr<SubObjectSubscription> sub1 = subscription->SubscribeSubObject(service_path);
        boost::shared_ptr<OctSubObjectSubscription> sub2 = boost::make_shared<OctSubObjectSubscription>();
        sub2->Init(sub1);

        boost::recursive_mutex::scoped_lock lock(servicesubscriptions_lock);
        subobjectsubscriptions_count++;
        sub2->subobjectsubscriptionid = subobjectsubscriptions_count;
        subobjectsubscriptions.insert(std::make_pair(sub2->subobjectsubscriptionid, sub2));

        return make_handle_object("RobotRaconteurSubObjectSubscription", RR_OCT_SUBOBJECT_SUBSCRIPTION,
                                  sub2->subobjectsubscriptionid);
    }

    if (membername == "ClaimClient")
    {
        if (cell_args.numel() != 1)
            throw InvalidArgumentException("ClaimClient expects one argument");

        boost::shared_ptr<OctServiceStub> stub = stub_from_ov(cell_args(0));
        subscription->ClaimClient(stub);
        return empty_1x0();
    }

    if (membername == "ReleaseClient")
    {
        if (cell_args.numel() != 1)
            throw InvalidArgumentException("ClaimClient expects one argument");

        boost::shared_ptr<OctServiceStub> stub = stub_from_ov(cell_args(0));
        subscription->ReleaseClient(stub);
        return empty_1x0();
    }

    if (membername == "GetDefaultClient")
    {
        if (cell_args.numel() != 0)
            throw InvalidArgumentException("GetDefaultClient expects zero arguments");

        RR_SHARED_PTR<OctServiceStub> stub = subscription->GetDefaultClient<OctServiceStub>();
        return stub_to_ov(stub);
    }

    if (membername == "GetDefaultClientWait")
    {
        int32_t timeout = args_timeout(cell_args, "GetDefaultClientWait expects zero or one arguments");
        RR_SHARED_PTR<OctServiceStub> stub = subscription->GetDefaultClientWait<OctServiceStub>(timeout);
        return stub_to_ov(stub);
    }

    if (membername == "GetClientConnectFailures")
    {
        if (cell_args.numel() != 0)
            throw InvalidArgumentException("GetConnectFailures expects zero arguments");

        std::vector<std::string> failures;
        {
            boost::mutex::scoped_lock lock(this_lock);
            failures = connect_failures;
        }
        return ovCellColumnOfStrings(failures);
    }

    throw InvalidArgumentException("Unknown function for ServiceSubscription");
}

void OctServiceSubscription::subsasgn(const octave_value& S, const octave_value& value)
{
    RR_UNUSED(S);
    RR_UNUSED(value);
    throw InvalidArgumentException("Unknown function");
}

octave_value OctServiceSubscription::GetConnectedClients()
{
    std::map<ServiceSubscriptionClientID, RR_SHARED_PTR<RRObject> > clients = subscription->GetConnectedClients();

    octave_value o = OvCreateMap("char");

    typedef std::map<ServiceSubscriptionClientID, RR_SHARED_PTR<RRObject> >::value_type e_type;

    BOOST_FOREACH (e_type e, clients)
    {
        RR_SHARED_PTR<OctServiceStub> stub = RR_DYNAMIC_POINTER_CAST<OctServiceStub>(e.second);
        if (!stub)
            continue;

        std::string k = e.first.NodeID.ToString("D") + "," + e.first.ServiceName;
        OvMapSet(o, octave_value(k), stub_to_ov(stub));
    }

    return o;
}

template <typename T>
static void OctServiceSubscription_Close_Clean(std::map<int32_t, boost::shared_ptr<T> >& s,
                                               const boost::shared_ptr<OctServiceSubscription>& service_subscription)
{
    for (typename std::map<int32_t, boost::shared_ptr<T> >::iterator e = s.begin(); e != s.end();)
    {
        boost::shared_ptr<OctServiceSubscription> e1 = e->second->service_subscription.lock();
        if (!e1)
        {
            s.erase(e++);
            continue;
        }

        if (e1 == service_subscription)
        {
            s.erase(e++);
            continue;
        }
        e++;
    }
}

void OctServiceSubscription::Close()
{
    {
        boost::shared_ptr<OctServiceSubscription> this_ = shared_from_this();
        boost::recursive_mutex::scoped_lock lock(servicesubscriptions_lock);
        if (servicesubscriptionid != 0)
        {
            servicesubscriptions.erase(servicesubscriptionid);
        }

        OctServiceSubscription_Close_Clean(wiresubscriptions, this_);
        OctServiceSubscription_Close_Clean(pipesubscriptions, this_);
    }

    subscription->Close();
}

// ---------------------------------------------------------------------------------------------
// OctWireSubscription
// ---------------------------------------------------------------------------------------------

OctWireSubscription::OctWireSubscription(
    const boost::shared_ptr<OctServiceSubscription>& service_subscription,
    const boost::shared_ptr<WireSubscription<RR_INTRUSIVE_PTR<MessageElement> > >& subscription)
{
    this->subscription = subscription;
    this->service_subscription = service_subscription;
    wiresubscriptionid = 0;
}

octave_value OctWireSubscription::subsref(const octave_value& S)
{
    check_S(S);

    int c1 = (int)OvNumel(S);

    if (c1 == 0)
        throw InvalidArgumentException("RobotRaconteur object expects 'dot' notation");

    std::string type = S_type(S, 0);
    if (type != ".")
        throw InvalidArgumentException("RobotRaconteur object expects 'dot' notation");

    if (!S_subs_is_char(S, 0))
        throw InvalidArgumentException("RobotRaconteur object expects 'dot' notation");

    std::string membername = S_subs_string(S, 0);

    if (c1 == 1)
    {
        if (membername == "InValue")
        {
            RR_INTRUSIVE_PTR<RRValue> m1;
            TimeSpec time;
            RR_SHARED_PTR<WireConnectionBase> c;
            if (!subscription->TryGetInValueBase(m1, &time, &c))
            {
                throw ValueNotSetException("InValue not valid");
            }
            if (!c)
                throw InvalidOperationException("Could not unpack wire value");
            RR_SHARED_PTR<OctWireConnection> c2 = rr_cast<OctWireConnection>(c);
            return UnpackMessageElementToOv(rr_cast<MessageElement>(m1), c2->Type,
                                            RR_SHARED_PTR<ServiceStub>(c2->GetStub()));
        }
        if (membername == "InValueValid")
        {
            RR_INTRUSIVE_PTR<MessageElement> m;
            TimeSpec time;
            if (!subscription->TryGetInValue(m, &time))
            {
                return CreateLogicalScalar(false);
            }

            return CreateLogicalScalar(true);
        }

        if (membername == "IgnoreInValue")
        {
            return CreateLogicalScalar(subscription->GetIgnoreInValue());
        }

        if (membername == "InValueLifespan")
        {
            double d = subscription->GetInValueLifespan();
            if (d < 0.0)
            {
                return CreateDoubleScalar(d);
            }
            else
            {
                return CreateDoubleScalar(d / 1000.0);
            }
        }

        throw InvalidArgumentException("Unknown property for ServiceSubscription");
    }

    if (c1 != 2)
        throw InvalidArgumentException("WireSubscription expects a function request");

    std::string type2 = S_type(S, 1);
    if (type2 != "()")
        throw InvalidArgumentException("WireSubscription expects a function request");

    Cell cell_args = S_args(S, 1);

    if (membername == "Close")
    {
        if (cell_args.numel() != 0)
            throw InvalidArgumentException("Close expects zero arguments");
        {
            boost::recursive_mutex::scoped_lock lock(servicesubscriptions_lock);
            wiresubscriptions.erase(wiresubscriptionid);
        }
        subscription->Close();
        return empty_1x0();
    }

    if (membername == "WaitInValueValid")
    {
        int32_t timeout = args_timeout(cell_args, "WaitInValueValid expects zero or one arguments");
        bool r = subscription->WaitInValueValid(timeout);
        return CreateLogicalScalar(r);
    }

    if (membername == "SetOutValueAll")
    {
        if (cell_args.numel() != 1)
            throw InvalidArgumentException("SendPacket expects one argument");
        octave_value packet = cell_args(0);

        RobotRaconteur::detail::WireSubscription_send_iterator iter(subscription);
        while (RR_SHARED_PTR<WireConnectionBase> p1 = iter.Next())
        {
            RR_SHARED_PTR<OctWireConnection> p2 = RR_DYNAMIC_POINTER_CAST<OctWireConnection>(p1);
            if (!p2)
                continue;

            iter.SetOutValue(PackOvToMessageElement(packet, p2->Type, p2->GetStub()));
        }
        return empty_1x0();
    }

    throw InvalidArgumentException("Unknown function for WireSubscription");
}

void OctWireSubscription::subsasgn(const octave_value& S, const octave_value& value)
{
    check_S(S);

    int c1 = (int)OvNumel(S);

    if (c1 == 0)
        throw InvalidArgumentException("RobotRaconteur object expects 'dot' notation");

    std::string type = S_type(S, 0);
    if (type != ".")
        throw InvalidArgumentException("RobotRaconteur object expects 'dot' notation");

    std::string membername = S_subs_string(S, 0);

    if (c1 == 1)
    {
        if (membername == "IgnoreInValue")
        {
            subscription->SetIgnoreInValue(is_logical_scalar_true(value));
            return;
        }

        if (membername == "InValueLifespan")
        {
            double d = GetDoubleScalar(value);
            if (d < 0.0)
            {
                subscription->SetInValueLifespan(-1);
            }
            else
            {
                subscription->SetInValueLifespan(boost::numeric_cast<int32_t>(d * 1000.0));
            }
            return;
        }
    }

    throw InvalidArgumentException("Unknown function for WireSubscription");
}

// ---------------------------------------------------------------------------------------------
// OctPipeSubscription
// ---------------------------------------------------------------------------------------------

OctPipeSubscription::OctPipeSubscription(
    const boost::shared_ptr<OctServiceSubscription>& service_subscription,
    const boost::shared_ptr<PipeSubscription<RR_INTRUSIVE_PTR<MessageElement> > >& subscription)
{
    this->subscription = subscription;
    this->service_subscription = service_subscription;
    pipesubscriptionid = 0;
}

octave_value OctPipeSubscription::subsref(const octave_value& S)
{
    check_S(S);

    int c1 = (int)OvNumel(S);

    if (c1 == 0)
        throw InvalidArgumentException("RobotRaconteur object expects 'dot' notation");

    std::string type = S_type(S, 0);
    if (type != ".")
        throw InvalidArgumentException("RobotRaconteur object expects 'dot' notation");

    if (!S_subs_is_char(S, 0))
        throw InvalidArgumentException("RobotRaconteur object expects 'dot' notation");

    std::string membername = S_subs_string(S, 0);

    if (c1 == 1)
    {
        if (membername == "Available")
        {
            int32_t av = (int)subscription->Available();
            return CreateInt32Scalar(av);
        }
        if (membername == "IgnoreInValue")
        {
            return CreateLogicalScalar(subscription->GetIgnoreReceived());
        }

        throw InvalidArgumentException("Unknown property for ServiceSubscription");
    }

    if (c1 != 2)
        throw InvalidArgumentException("PipeSubscription expects a function request");

    std::string type2 = S_type(S, 1);
    if (type2 != "()")
        throw InvalidArgumentException("PipeSubscription expects a function request");

    Cell cell_args = S_args(S, 1);

    if (membername == "Close")
    {
        if (cell_args.numel() != 0)
            throw InvalidArgumentException("Close expects zero arguments");
        {
            boost::recursive_mutex::scoped_lock lock(servicesubscriptions_lock);
            pipesubscriptions.erase(pipesubscriptionid);
        }
        subscription->Close();
        return empty_1x0();
    }

    if (membername == "ReceivePacket")
    {
        if (cell_args.numel() != 0)
            throw InvalidArgumentException("ReceivePacket expects zero arguments");
        RR_SHARED_PTR<PipeEndpointBase> ep;
        RR_INTRUSIVE_PTR<RRValue> p;
        if (!subscription->TryReceivePacketBaseWait(p, 0, false, &ep))
        {
            throw InvalidOperationException("PipeSubscription receive queue empty");
        }
        if (!ep)
            throw InvalidOperationException("Could not unpack wire value");
        RR_SHARED_PTR<OctPipeEndpoint> ep2 = rr_cast<OctPipeEndpoint>(ep);
        return UnpackMessageElementToOv(rr_cast<MessageElement>(p), ep2->Type, RR_SHARED_PTR<ServiceStub>());
    }

    if (membername == "ReceivePacketWait")
    {
        int32_t timeout = args_timeout(cell_args, "ReceivePacketWait expects zero or one arguments");

        RR_INTRUSIVE_PTR<MessageElement> m;
        RR_SHARED_PTR<PipeEndpoint<RR_INTRUSIVE_PTR<MessageElement> > > ep;
        if (!subscription->TryReceivePacketWait(m, timeout, false, &ep))
        {
            throw InvalidArgumentException("PipeSubscription receive timeout");
        }
        if (!ep)
            throw InvalidOperationException("Could not unpack wire value");
        RR_SHARED_PTR<OctPipeEndpoint> ep2 = rr_cast<OctPipeEndpoint>(ep);
        return UnpackMessageElementToOv(m, ep2->Type, RR_SHARED_PTR<ServiceStub>());
    }

    if (membername == "SendPacketAll")
    {
        if (cell_args.numel() != 1)
            throw InvalidArgumentException("SendPacket expects one argument");
        octave_value packet = cell_args(0);

        RobotRaconteur::detail::PipeSubscription_send_iterator iter(subscription);
        while (RR_SHARED_PTR<PipeEndpointBase> p1 = iter.Next())
        {
            RR_SHARED_PTR<OctPipeEndpoint> p2 = RR_DYNAMIC_POINTER_CAST<OctPipeEndpoint>(p1);
            if (!p2)
                continue;

            iter.AsyncSendPacket(PackOvToMessageElement(packet, p2->Type, p2->GetStub()));
        }
        return empty_1x0();
    }

    throw InvalidArgumentException("Unknown function for WireSubscription");
}

void OctPipeSubscription::subsasgn(const octave_value& S, const octave_value& value)
{
    check_S(S);

    int c1 = (int)OvNumel(S);

    if (c1 == 0)
        throw InvalidArgumentException("RobotRaconteur object expects 'dot' notation");

    std::string type = S_type(S, 0);
    if (type != ".")
        throw InvalidArgumentException("RobotRaconteur object expects 'dot' notation");

    std::string membername = S_subs_string(S, 0);

    if (c1 == 1)
    {
        if (membername == "IgnoreInValue")
        {
            subscription->SetIgnoreReceived(is_logical_scalar_true(value));
            // The MATLAB binding fell through to the error below after setting; return instead
            return;
        }
    }

    throw InvalidArgumentException("Unknown function for PipeSubscription");
}

// ---------------------------------------------------------------------------------------------
// OctSubObjectSubscription
// ---------------------------------------------------------------------------------------------

OctSubObjectSubscription::OctSubObjectSubscription() { subobjectsubscriptionid = 0; }

void OctSubObjectSubscription::Init(const boost::shared_ptr<SubObjectSubscription>& subscription)
{
    this->subscription = subscription;
}

octave_value OctSubObjectSubscription::subsref(const octave_value& S)
{
    check_S(S);

    int c1 = (int)OvNumel(S);

    if (c1 == 0)
        throw InvalidArgumentException("RobotRaconteur object expects 'dot' notation");

    std::string type = S_type(S, 0);
    if (type != ".")
        throw InvalidArgumentException("RobotRaconteur object expects 'dot' notation");

    if (!S_subs_is_char(S, 0))
        throw InvalidArgumentException("RobotRaconteur object expects 'dot' notation");

    std::string membername = S_subs_string(S, 0);

    if (c1 != 2)
        throw InvalidArgumentException("ServiceSubscription expects a function request");

    std::string type2 = S_type(S, 1);
    if (type2 != "()")
        throw InvalidArgumentException("ServiceSubscription expects a function request");

    Cell cell_args = S_args(S, 1);

    if (membername == "Close")
    {
        if (cell_args.numel() != 0)
            throw InvalidArgumentException("Close expects zero arguments");
        Close();
        return empty_1x0();
    }

    if (membername == "GetDefaultClient")
    {
        if (cell_args.numel() != 0)
            throw InvalidArgumentException("GetDefaultClient expects zero arguments");

        RR_SHARED_PTR<OctServiceStub> stub = subscription->GetDefaultClient<OctServiceStub>();
        return stub_to_ov(stub);
    }

    if (membername == "GetDefaultClientWait")
    {
        int32_t timeout = args_timeout(cell_args, "GetDefaultClientWait expects zero or one arguments");
        RR_SHARED_PTR<OctServiceStub> stub = subscription->GetDefaultClientWait<OctServiceStub>(timeout);
        return stub_to_ov(stub);
    }

    throw InvalidArgumentException("Unknown function for SubObjectSubscription");
}

void OctSubObjectSubscription::subsasgn(const octave_value& S, const octave_value& value)
{
    RR_UNUSED(S);
    RR_UNUSED(value);
    throw InvalidArgumentException("Unknown function");
}

void OctSubObjectSubscription::Close()
{
    {
        boost::recursive_mutex::scoped_lock lock(servicesubscriptions_lock);
        if (subobjectsubscriptionid != 0)
        {
            subobjectsubscriptions.erase(subobjectsubscriptionid);
        }
    }

    subscription->Close();
}

// ---------------------------------------------------------------------------------------------
// Filters and subscribe functions
// ---------------------------------------------------------------------------------------------

static void LoadAttributeValues(const octave_value& v, ServiceSubscriptionFilterAttributeGroup& attribute_group)
{
    if (ovIsString(v))
    {
        attribute_group.Attributes.push_back(ServiceSubscriptionFilterAttribute(ovToString(v)));
    }
    else if (v.iscell())
    {
        std::vector<std::string> attrib_values;
        ovToVectorString(v, attrib_values, "Invalid filter.Attributes specified for SubscribeServiceByType");
        BOOST_FOREACH (std::string& s, attrib_values)
        {
            attribute_group.Attributes.push_back(ServiceSubscriptionFilterAttribute(s));
        }
    }
    else
    {
        throw DataTypeException("Invalid filter.Attributes specified for SubscribeServiceByType");
    }
}

static ServiceSubscriptionFilterAttributeGroupOperation ParseGroupOperation(const octave_value& v,
                                                                            bool invalid_arg_exception)
{
    std::string op = ovToString(v);
    boost::to_lower(op);
    if (op == "and")
        return ServiceSubscriptionFilterAttributeGroupOperation_AND;
    if (op == "or")
        return ServiceSubscriptionFilterAttributeGroupOperation_OR;
    if (op == "nand")
        return ServiceSubscriptionFilterAttributeGroupOperation_NAND;
    if (op == "nor")
        return ServiceSubscriptionFilterAttributeGroupOperation_NOR;
    if (invalid_arg_exception)
        throw InvalidArgumentException("Invalid filter.AttributesOperator specified for SubscribeServiceByType");
    throw DataTypeException("Invalid filter.Attributes specified for SubscribeServiceByType");
}

static boost::shared_ptr<ServiceSubscriptionFilter> SubscribeService_LoadFilter(const octave_value& filter)
{
    boost::shared_ptr<ServiceSubscriptionFilter> filter2;
    if (!filter.is_defined())
        return filter2;

    if (!filter.isstruct())
        throw InvalidArgumentException("Invalid filter specified for SubscribeServiceByType");

    filter2 = boost::make_shared<ServiceSubscriptionFilter>();

    octave_value filter_servicenames1 = OvGetField(filter, 0, "ServiceNames");
    if (filter_servicenames1.is_defined())
    {
        ovToVectorString(filter_servicenames1, filter2->ServiceNames,
                         "Invalid filter.ServiceNames specified for SubscribeServiceByType");
    }

    octave_value filter_schemes1 = OvGetField(filter, 0, "TransportSchemes");
    if (filter_schemes1.is_defined())
    {
        ovToVectorString(filter_schemes1, filter2->TransportSchemes,
                         "Invalid filter.TransportSchemes specified for SubscribeServiceByType");
    }

    octave_value attributes1 = OvGetField(filter, 0, "Attributes");
    if (attributes1.is_defined())
    {
        if (attributes1.class_name() != "containers.Map")
            throw DataTypeException("Expected filter attributes to be containers.Map");

        Cell keys;
        Cell values;
        OvMapKeysValues(attributes1, keys, values);

        for (octave_idx_type i = 0; i < keys.numel(); i++)
        {
            ServiceSubscriptionFilterAttributeGroup attribute_group;

            octave_value key = keys(i);
            octave_value data = values(i);

            std::string attribute_name = ovToString(key);
            if (ovIsString(data) || data.iscell())
            {
                LoadAttributeValues(data, attribute_group);
            }
            else if (data.isstruct())
            {
                if (data.numel() != 1)
                    throw DataTypeException("Invalid filter.Attributes specified for SubscribeServiceByType");
                octave_value group_attr = OvGetField(data, 0, "Attributes");
                if (!group_attr.is_defined())
                    throw DataTypeException("Invalid filter.Attributes specified for SubscribeServiceByType");
                LoadAttributeValues(group_attr, attribute_group);
                octave_value group_op1 = OvGetField(data, 0, "Operation");
                if (group_op1.is_defined())
                {
                    attribute_group.Operation = ParseGroupOperation(group_op1, false);
                }
            }
            else
            {
                throw DataTypeException("Invalid filter.Attributes specified for SubscribeServiceByType");
            }

            filter2->Attributes.insert(std::make_pair(attribute_name, attribute_group));
        }
    }

    octave_value attributes_op1 = OvGetField(filter, 0, "AttributesMatchOperator");
    if (attributes_op1.is_defined())
    {
        filter2->AttributesMatchOperation = ParseGroupOperation(attributes_op1, true);
    }

    octave_value filter_maxconnections1 = OvGetField(filter, 0, "MaxConnections");
    if (filter_maxconnections1.is_defined())
    {
        filter2->MaxConnections = boost::numeric_cast<uint32_t>(GetDoubleScalar(filter_maxconnections1));
    }

    octave_value filter_predicate1 = OvGetField(filter, 0, "Predicate");
    if (filter_predicate1.is_defined())
    {
        // The predicate is invoked on Robot Raconteur worker threads, which must never call into the
        // interpreter. Same restriction as the MATLAB binding.
        throw InvalidArgumentException("ServiceSubscriptionFilter.Predicate not supported in Octave");
    }

    octave_value filter_nodes1 = OvGetField(filter, 0, "Nodes");
    if (filter_nodes1.is_defined())
    {
        if (!filter_nodes1.iscell())
        {
            throw InvalidArgumentException("Invalid filter.Nodes specified for SubscribeServiceByType");
        }

        Cell nodes = filter_nodes1.cell_value();

        for (octave_idx_type i = 0; i < nodes.numel(); i++)
        {
            boost::shared_ptr<ServiceSubscriptionFilterNode> filter_node2 =
                boost::make_shared<ServiceSubscriptionFilterNode>();

            octave_value filter_nodes1_1 = nodes(i);
            if (!filter_nodes1_1.isstruct())
                throw InvalidArgumentException("Invalid filter.Nodes specified for SubscribeServiceByType");

            octave_value filter_nodes1_nodeid = OvGetField(filter_nodes1_1, 0, "NodeID");
            if (filter_nodes1_nodeid.is_defined())
            {
                try
                {
                    filter_node2->NodeID = NodeID(ovToString(filter_nodes1_nodeid));
                }
                catch (std::exception&)
                {
                    throw InvalidArgumentException("Invalid filter.Nodes specified for SubscribeServiceByType");
                }
            }

            octave_value filter_nodes1_nodename = OvGetField(filter_nodes1_1, 0, "NodeName");
            if (filter_nodes1_nodename.is_defined())
            {
                filter_node2->NodeName = ovToString(filter_nodes1_nodename);
            }

            octave_value filter_nodes1_username = OvGetField(filter_nodes1_1, 0, "Username");
            if (filter_nodes1_username.is_defined())
            {
                filter_node2->Username = ovToString(filter_nodes1_username);
            }

            octave_value filter_nodes1_credentials = OvGetField(filter_nodes1_1, 0, "Credentials");
            if (filter_nodes1_credentials.is_defined())
            {
                try
                {
                    filter_node2->Credentials = ovToRRMap(filter_nodes1_credentials);
                }
                catch (std::exception& exp)
                {
                    throw InvalidArgumentException("Invalid credentials specified for SubscribeServiceByType.Nodes : " +
                                                   std::string(exp.what()));
                }
            }

            filter2->Nodes.push_back(filter_node2);
        }
    }

    return filter2;
}

octave_value SubscribeServiceInfo2(const octave_value& service_types, const octave_value& filter)
{
    std::vector<std::string> service_types2;

    ovToVectorString(service_types, service_types2, "Invalid service_types specified for SubscribeServiceInfo2");

    boost::shared_ptr<ServiceSubscriptionFilter> filter2 = SubscribeService_LoadFilter(filter);

    boost::shared_ptr<ServiceInfo2Subscription> sub =
        RobotRaconteurNode::s()->SubscribeServiceInfo2(service_types2, filter2);

    boost::shared_ptr<OctServiceInfo2Subscription> sub2 = boost::make_shared<OctServiceInfo2Subscription>(sub);

    boost::recursive_mutex::scoped_lock lock(servicesubscriptions_lock);
    serviceinfo2subscriptions_count++;
    sub2->servicesubscriptionid = serviceinfo2subscriptions_count;
    serviceinfo2subscriptions.insert(std::make_pair(sub2->servicesubscriptionid, sub2));

    return make_handle_object("RobotRaconteurServiceInfo2Subscription", RR_OCT_SERVICEINFO2_SUBSCRIPTION,
                              sub2->servicesubscriptionid);
}

octave_value SubscribeServiceByType(const octave_value& service_types, const octave_value& filter)
{
    std::vector<std::string> service_types2;

    ovToVectorString(service_types, service_types2, "Invalid service_types specified for SubscribeServiceByType");

    boost::shared_ptr<ServiceSubscriptionFilter> filter2 = SubscribeService_LoadFilter(filter);

    boost::shared_ptr<ServiceSubscription> sub =
        RobotRaconteurNode::s()->SubscribeServiceByType(service_types2, filter2);

    boost::shared_ptr<OctServiceSubscription> sub2 = boost::make_shared<OctServiceSubscription>();
    sub2->Init(sub);

    boost::recursive_mutex::scoped_lock lock(servicesubscriptions_lock);
    servicesubscriptions_count++;
    sub2->servicesubscriptionid = servicesubscriptions_count;
    servicesubscriptions.insert(std::make_pair(sub2->servicesubscriptionid, sub2));

    return make_handle_object("RobotRaconteurServiceSubscription", RR_OCT_SERVICE_SUBSCRIPTION,
                              sub2->servicesubscriptionid);
}

octave_value SubscribeService(const octave_value& url, const octave_value& username, const octave_value& credentials)
{
    std::string susername;
    RR_INTRUSIVE_PTR<RRMap<std::string, RRValue> > mcredentials;

    if (username.is_defined() && credentials.is_defined())
    {
        susername = ovToString(username);

        mcredentials = ovToRRMap(credentials);
    }

    std::vector<std::string> urls;

    if (url.is_defined() && url.iscell())
    {
        Cell c = url.cell_value();
        for (octave_idx_type i = 0; i < c.numel(); i++)
        {
            urls.push_back(ovToString(c(i)));
        }
    }
    else
    {
        std::string surl1 = ovToString(url);

        boost::split(urls, surl1, boost::is_from_range(',', ','));
    }

    boost::shared_ptr<ServiceSubscription> sub = RobotRaconteurNode::s()->SubscribeService(urls, susername, mcredentials);

    boost::shared_ptr<OctServiceSubscription> sub2 = boost::make_shared<OctServiceSubscription>();
    sub2->Init(sub);

    boost::recursive_mutex::scoped_lock lock(servicesubscriptions_lock);
    servicesubscriptions_count++;
    sub2->servicesubscriptionid = servicesubscriptions_count;
    servicesubscriptions.insert(std::make_pair(sub2->servicesubscriptionid, sub2));

    return make_handle_object("RobotRaconteurServiceSubscription", RR_OCT_SERVICE_SUBSCRIPTION,
                              sub2->servicesubscriptionid);
}
