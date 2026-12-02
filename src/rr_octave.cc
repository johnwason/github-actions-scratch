// Robot Raconteur native GNU Octave binding - entry point
//
// Ported from the Robot Raconteur MATLAB MEX binding, Copyright 2011-2020 Wason Technology, LLC,
// Apache License 2.0.

#include "rr_octave.h"

#include <boost/algorithm/string.hpp>
#include <boost/foreach.hpp>
#include <boost/range/adaptors.hpp>

static bool isinit = false;

static void rrShutdown()
{
    if (!isinit)
        return;
    {
        boost::recursive_mutex::scoped_lock lock(stubs_lock);
        stubs.clear();
    }
    try
    {
        RobotRaconteurNode::s()->Shutdown();
        RobotRaconteurNode::s()->ReleaseThreadPool();
    }
    catch (std::exception&)
    {}
    catch (...)
    {}
    // Drop subscription/endpoint maps and deferred Octave values after all RR threads are gone
    try
    {
        {
            boost::recursive_mutex::scoped_lock lock(servicesubscriptions_lock);
            serviceinfo2subscriptions.clear();
            servicesubscriptions.clear();
            wiresubscriptions.clear();
            pipesubscriptions.clear();
            subobjectsubscriptions.clear();
        }
        {
            boost::recursive_mutex::scoped_lock lock(pipeendpoints_lock);
            pipeendpoints.clear();
        }
        {
            boost::recursive_mutex::scoped_lock lock(wireconnections_lock);
            wireconnections.clear();
        }
        {
            boost::mutex::scoped_lock lock(generators_lock);
            generators.clear();
        }
        {
            boost::recursive_mutex::scoped_lock lock(rate_lock);
            rates.clear();
        }
    }
    catch (...)
    {}
    OvFreeDeferred();
    isinit = false;
}

static void rrInit(octave::interpreter& interp)
{
    if (isinit)
        return;

    OvSetInterpreter(&interp);

    // The oct file owns RR worker threads; it must never be unloaded while they run
    interp.mlock();
    // RobotRaconteurOct_atexit.m calls RobotRaconteurOct('__atexit__')
    interp.add_atexit_fcn("RobotRaconteurOct_atexit");

    RobotRaconteurNode::s()->SetLogLevelFromEnvVariable();

    RobotRaconteurNode::s()->SetDynamicServiceFactory(boost::make_shared<OctDynamicServiceFactory>());

    boost::shared_ptr<TcpTransport> t = boost::make_shared<TcpTransport>();
    t->EnableNodeDiscoveryListening(IPNodeDiscoveryFlags_NODE_LOCAL | IPNodeDiscoveryFlags_LINK_LOCAL |
                                    IPNodeDiscoveryFlags_SITE_LOCAL);

    RobotRaconteurNode::s()->RegisterTransport(t);

    RR_SHARED_PTR<LocalTransport> t2 = RR_MAKE_SHARED<LocalTransport>();
    RobotRaconteurNode::s()->RegisterTransport(t2);

    RR_SHARED_PTR<HardwareTransport> t4 = RR_MAKE_SHARED<HardwareTransport>();
    RobotRaconteurNode::s()->RegisterTransport(t4);

    tcp_transport = t;
    local_transport = t2;
    usb_transport = t4;

    isinit = true;
}

static void check_args(const octave_value_list& args, int min_n, int max_n, const std::string& command)
{
    int n = args.length();
    if (n < min_n || n > max_n)
    {
        if (min_n == max_n)
        {
            throw InvalidArgumentException("RobotRaconteurOct " + command + " requires " +
                                           boost::lexical_cast<std::string>(min_n) + " input arguments");
        }
        throw InvalidArgumentException("RobotRaconteurOct " + command + " requires " +
                                       boost::lexical_cast<std::string>(min_n) + " to " +
                                       boost::lexical_cast<std::string>(max_n) + " input arguments");
    }
}

static octave_value arg_or_undef(const octave_value_list& args, int i)
{
    if (i < args.length())
        return args(i);
    return octave_value();
}

template <typename T, typename M>
static boost::shared_ptr<T> find_obj(M& lock_, std::map<int32_t, boost::shared_ptr<T> >& m, int32_t id,
                                     const char* err)
{
    typename M::scoped_lock lock(lock_);
    typename std::map<int32_t, boost::shared_ptr<T> >::iterator e1 = m.find(id);
    if (e1 == m.end())
        throw InvalidArgumentException(err);
    return e1->second;
}

static octave_value DoCommand(const std::string& command, const octave_value_list& args)
{
    int nrhs = args.length();

    if (command == "Shutdown")
    {
        RobotRaconteurNode::s()->Shutdown();
        return octave_value();
    }

    if (command == "Connect")
    {
        if (nrhs != 2 && nrhs != 4)
            throw InvalidArgumentException("RobotRaconteurOct Connect requires 2 or 4 input arguments");
        if (nrhs == 2)
            return ConnectClient(args(1), octave_value(), octave_value());
        return ConnectClient(args(1), args(2), args(3));
    }

    if (command == "Disconnect")
    {
        check_args(args, 3, 3, command);
        int32_t stubtype = GetInt32Scalar(args(1));
        int32_t stubid = GetInt32Scalar(args(2));
        if (stubtype != RR_OCT_STUB)
            throw InvalidArgumentException("RobotRaconteur object not a stub");
        RR_SHARED_PTR<OctServiceStub> s = FindStub(stubid);
        RobotRaconteurNode::s()->DisconnectService(s);
        return octave_value();
    }

    if (command == "subsref")
    {
        check_args(args, 4, 4, command);
        int32_t stubtype = GetInt32Scalar(args(1));
        int32_t stubid = GetInt32Scalar(args(2));
        const octave_value& S = args(3);
        switch (stubtype)
        {
        case RR_OCT_STUB:
            return FindStub(stubid)->subsref(S);
        case RR_OCT_PIPE_ENDPOINT:
            return find_obj(pipeendpoints_lock, pipeendpoints, stubid, "Cannot find endpoint")->subsref(S);
        case RR_OCT_WIRE_CONNECTION:
            return find_obj(wireconnections_lock, wireconnections, stubid, "Cannot find wire connection")
                ->subsref(S);
        case RR_OCT_SERVICEINFO2_SUBSCRIPTION:
            return find_obj(servicesubscriptions_lock, serviceinfo2subscriptions, stubid,
                            "Cannot find ServiceInfo2Subscription")
                ->subsref(S);
        case RR_OCT_SERVICE_SUBSCRIPTION:
            return find_obj(servicesubscriptions_lock, servicesubscriptions, stubid, "Cannot find ServiceSubscription")
                ->subsref(S);
        case RR_OCT_WIRE_SUBSCRIPTION:
            return find_obj(servicesubscriptions_lock, wiresubscriptions, stubid, "Cannot find WireSubscription")
                ->subsref(S);
        case RR_OCT_PIPE_SUBSCRIPTION:
            return find_obj(servicesubscriptions_lock, pipesubscriptions, stubid, "Cannot find PipeSubscription")
                ->subsref(S);
        case RR_OCT_SUBOBJECT_SUBSCRIPTION:
            return find_obj(servicesubscriptions_lock, subobjectsubscriptions, stubid,
                            "Cannot find SubObjectSubscription")
                ->subsref(S);
        case RR_OCT_GENERATOR_CLIENT: {
            boost::shared_ptr<OctGeneratorClient> o;
            {
                boost::mutex::scoped_lock lock(generators_lock);
                std::map<int32_t, RR_SHARED_PTR<OctGeneratorClient> >::iterator e1 = generators.find(stubid);
                if (e1 != generators.end())
                    o = e1->second;
            }
            if (!o)
            {
                // Return "false" if TryNext was called
                if (OctGeneratorClient::GetFunctionName(S) == "TryNext")
                {
                    Cell try_next_ret(1, 2);
                    try_next_ret(0) = octave_value(false);
                    try_next_ret(1) = octave_value(0.0);
                    return octave_value(try_next_ret);
                }
                throw InvalidArgumentException("Cannot find generator");
            }
            return o->subsref(S);
        }
        default:
            throw InvalidArgumentException("Unknown RobotRaconteur object type");
        }
    }

    if (command == "subsasgn")
    {
        check_args(args, 5, 5, command);
        int32_t stubtype = GetInt32Scalar(args(1));
        int32_t stubid = GetInt32Scalar(args(2));
        const octave_value& S = args(3);
        const octave_value& v = args(4);
        switch (stubtype)
        {
        case RR_OCT_STUB:
            FindStub(stubid)->subsasgn(S, v);
            break;
        case RR_OCT_PIPE_ENDPOINT:
            find_obj(pipeendpoints_lock, pipeendpoints, stubid, "Cannot find pipe endpoint")->subsasgn(S, v);
            break;
        case RR_OCT_WIRE_CONNECTION:
            find_obj(wireconnections_lock, wireconnections, stubid, "Cannot find wire connection")->subsasgn(S, v);
            break;
        case RR_OCT_SERVICEINFO2_SUBSCRIPTION:
            find_obj(servicesubscriptions_lock, serviceinfo2subscriptions, stubid,
                     "Cannot find ServiceInfo2Subscription")
                ->subsasgn(S, v);
            break;
        case RR_OCT_SERVICE_SUBSCRIPTION:
            find_obj(servicesubscriptions_lock, servicesubscriptions, stubid, "Cannot find ServiceSubscription")
                ->subsasgn(S, v);
            break;
        case RR_OCT_WIRE_SUBSCRIPTION:
            find_obj(servicesubscriptions_lock, wiresubscriptions, stubid, "Cannot find WireSubscription")
                ->subsasgn(S, v);
            break;
        case RR_OCT_PIPE_SUBSCRIPTION:
            find_obj(servicesubscriptions_lock, pipesubscriptions, stubid, "Cannot find PipeSubscription")
                ->subsasgn(S, v);
            break;
        case RR_OCT_SUBOBJECT_SUBSCRIPTION:
            find_obj(servicesubscriptions_lock, subobjectsubscriptions, stubid, "Cannot find SubObjectSubscription")
                ->subsasgn(S, v);
            break;
        case RR_OCT_GENERATOR_CLIENT:
            find_obj(generators_lock, generators, stubid, "Cannot find GeneratorClient")->subsasgn(S, v);
            break;
        default:
            throw InvalidArgumentException("Unknown RobotRaconteur object type");
        }
        return octave_value();
    }

    // Commands that operate on a stub: (command, stubtype, stubid, ...)
    if (command == "addlistener" || command == "deletelistener" || command == "enableevents" ||
        command == "disableevents" || command == "members" || command == "type" || command == "servicedef" ||
        command == "GetPulledServiceTypes" || command == "GetPulledServiceType" || command == "MemoryOp" ||
        command == "LockOp" || command == "constants" || command == "CreateStructure")
    {
        if (nrhs < 3)
            throw InvalidArgumentException("RobotRaconteurOct " + command + " requires a Robot Raconteur object");
        int32_t stubtype = GetInt32Scalar(args(1));
        int32_t stubid = GetInt32Scalar(args(2));
        if (stubtype != RR_OCT_STUB)
            throw InvalidArgumentException("Unknown RobotRaconteur object type");
        boost::shared_ptr<OctServiceStub> o = FindStub(stubid);

        if (command == "addlistener")
        {
            check_args(args, 5, 5, command);
            return o->addlistener(args(3), args(4));
        }
        if (command == "deletelistener")
        {
            check_args(args, 4, 4, command);
            o->deletelistener(args(3));
            return octave_value();
        }
        if (command == "enableevents")
        {
            check_args(args, 3, 3, command);
            o->EnableEvents = true;
            return octave_value();
        }
        if (command == "disableevents")
        {
            check_args(args, 3, 3, command);
            o->EnableEvents = false;
            return octave_value();
        }
        if (command == "members")
        {
            check_args(args, 3, 3, command);
            return octave_value(o->RR_objecttype->ToString() + "\n");
        }
        if (command == "type")
        {
            check_args(args, 3, 3, command);
            return octave_value(o->RR_objecttype->ServiceDefinition_.lock()->Name + "." + o->RR_objecttype->Name);
        }
        if (command == "servicedef")
        {
            check_args(args, 3, 3, command);
            RR_SHARED_PTR<ServiceFactory> factory =
                RobotRaconteurNode::s()->GetPulledServiceType(o, o->RR_objecttype->ServiceDefinition_.lock()->Name);
            return octave_value(factory->DefString());
        }
        if (command == "GetPulledServiceTypes")
        {
            check_args(args, 3, 3, command);
            return ovCellColumnOfStrings(RobotRaconteurNode::s()->GetPulledServiceTypes(o));
        }
        if (command == "GetPulledServiceType")
        {
            check_args(args, 4, 4, command);
            std::string type = ovToString(args(3));
            return octave_value(RobotRaconteurNode::s()->GetPulledServiceType(o, type)->DefString());
        }
        if (command == "MemoryOp")
        {
            check_args(args, 5, 7, command);
            return o->MemoryOp(args(3), args(4), arg_or_undef(args, 5), arg_or_undef(args, 6));
        }
        if (command == "LockOp")
        {
            check_args(args, 4, 4, command);
            o->LockOp(args(3));
            return octave_value();
        }
        if (command == "constants")
        {
            check_args(args, 3, 4, command);
            if (nrhs == 3)
                return ServiceDefinitionConstants(o->RR_objecttype->ServiceDefinition_.lock());
            std::string type_str = ovToString(args(3));
            RR_SHARED_PTR<ServiceDefinition> def = RobotRaconteurNode::s()->GetPulledServiceType(o, type_str)->ServiceDef();
            return ServiceDefinitionConstants(def);
        }
        if (command == "CreateStructure")
        {
            check_args(args, 4, 4, command);
            return CreateEmptyStructure(ovToString(args(3)), o);
        }
    }

    if (command == "ProcessRequests")
    {
        std::map<int32_t, boost::shared_ptr<OctServiceStub> > stubs2;
        {
            boost::recursive_mutex::scoped_lock lock(stubs_lock);
            stubs2 = stubs;
        }

        BOOST_FOREACH (boost::shared_ptr<OctServiceStub>& e, stubs2 | boost::adaptors::map_values)
        {
            e->OctProcessRequests();
        }
        return octave_value();
    }

    if (command == "FindService")
    {
        check_args(args, 2, 2, command);
        return FindService(args(1));
    }
    if (command == "FindNodeByID")
    {
        check_args(args, 2, 2, command);
        return FindNodeByID(args(1));
    }
    if (command == "FindNodeByName")
    {
        check_args(args, 2, 2, command);
        return FindNodeByName(args(1));
    }
    if (command == "UpdateDetectedNodes")
    {
        UpdateDetectedNodes();
        return octave_value();
    }
    if (command == "GetDetectedNodes")
    {
        return GetDetectedNodes();
    }

    if (command == "NowUTC")
        return octave_value(ptimeToString(RobotRaconteurNode::s()->NowUTC()));
    if (command == "NowNodeTime")
        return octave_value(ptimeToString(RobotRaconteurNode::s()->NowNodeTime()));
    if (command == "NodeSyncTimeUTC")
        return octave_value(ptimeToString(RobotRaconteurNode::s()->NodeSyncTimeUTC()));

    if (command == "Sleep")
    {
        check_args(args, 2, 2, command);
        if (!args(1).is_double_type() || args(1).numel() != 1)
            throw InvalidArgumentException("Sleep duration must be scalar double");
        double duration = GetDoubleScalar(args(1));
        double duration2 = duration * 1000000;
        RobotRaconteurNode::s()->Sleep(boost::posix_time::microseconds((long)duration2));
        return octave_value();
    }

    if (command == "CreateRate")
    {
        check_args(args, 2, 2, command);
        if (!args(1).is_double_type() || args(1).numel() != 1)
            throw InvalidArgumentException("Frequency must be scalar double");
        double rate = GetDoubleScalar(args(1));

        boost::recursive_mutex::scoped_lock lock(rate_lock);
        do
        {
            rate_count++;
            if (rate_count >= std::numeric_limits<int32_t>::max())
                rate_count = 0;
        } while (rates.find(rate_count) != rates.end());

        RR_SHARED_PTR<RobotRaconteur::Rate> r = RobotRaconteur::RobotRaconteurNode::s()->CreateRate(rate);
        rates.insert(std::make_pair(rate_count, r));
        return CreateInt32Scalar(rate_count);
    }

    if (command == "SleepRate")
    {
        check_args(args, 2, 2, command);
        if (!args(1).is_int32_type() || args(1).numel() != 1)
            throw InvalidArgumentException("id must be scalar int32");
        int32_t id = GetInt32Scalar(args(1));

        RR_SHARED_PTR<RobotRaconteur::Rate> r;
        {
            boost::recursive_mutex::scoped_lock lock(rate_lock);
            std::map<int32_t, RR_SHARED_PTR<RobotRaconteur::Rate> >::iterator e = rates.find(id);
            if (e != rates.end())
                r = e->second;
        }

        if (!r)
            throw InvalidArgumentException("Rate not found");
        r->Sleep();
        return octave_value();
    }

    if (command == "DeleteRate")
    {
        check_args(args, 2, 2, command);
        if (!args(1).is_int32_type() || args(1).numel() != 1)
            throw InvalidArgumentException("id must be scalar int32");
        int32_t id = GetInt32Scalar(args(1));
        boost::recursive_mutex::scoped_lock lock(rate_lock);
        rates.erase(id);
        return octave_value();
    }

    if (command == "GetServiceType")
    {
        check_args(args, 2, 2, command);
        std::string typen = ovToString(args(1));
        return octave_value(RobotRaconteurNode::s()->GetServiceType(typen)->DefString());
    }

    if (command == "GetRegisteredServiceTypes")
    {
        return ovCellColumnOfStrings(RobotRaconteurNode::s()->GetRegisteredServiceTypes());
    }

    if (command == "RegisterServiceType")
    {
        check_args(args, 2, 2, command);
        std::string defstr = ovToString(args(1));
        boost::shared_ptr<OctServiceFactory> m = boost::make_shared<OctServiceFactory>(defstr);

        std::vector<boost::shared_ptr<ServiceDefinition> > defs;
        std::vector<std::string> names = RobotRaconteurNode::s()->GetRegisteredServiceTypes();
        BOOST_FOREACH (std::string& e, names)
        {
            if (e != "RobotRaconteurServiceIndex")
                defs.push_back(RobotRaconteurNode::s()->GetServiceType(e)->ServiceDef());
        }
        defs.push_back(m->ServiceDef());

        VerifyServiceDefinitions(defs);

        RobotRaconteurNode::s()->RegisterServiceType(m);
        return octave_value();
    }

    if (command == "StartLocalServer" || command == "StartLocalClient")
    {
        check_args(args, 2, 2, command);
        std::string id = ovToString(args(1));

        boost::shared_ptr<LocalTransport> t2 = local_transport.lock();
        if (!t2)
            throw InvalidArgumentException("Internal error, could not start server");

        if (command == "StartLocalServer")
        {
            if (id.find('{') != std::string::npos)
                t2->StartServerAsNodeID(NodeID(id));
            else
                t2->StartServerAsNodeName(id);
        }
        else
        {
            if (id.find('{') != std::string::npos)
                RobotRaconteurNode::s()->SetNodeID(NodeID(id));
            else
                t2->StartClientAsNodeName(id);
        }
        return octave_value();
    }

    if (command == "StartTcpServer")
    {
        check_args(args, 2, 2, command);
        boost::shared_ptr<TcpTransport> t = tcp_transport.lock();
        if (!t)
            throw InvalidArgumentException("Internal error, could not start server");

        int32_t port = 0;
        const octave_value& p = args(1);
        if (p.is_double_type() && !p.iscomplex())
        {
            if (p.numel() != 1)
                throw InvalidArgumentException("Port must be a scalar");
            port = boost::numeric_cast<int32_t>(p.array_value()(0));
        }
        else if (p.is_int32_type())
        {
            port = GetInt32Scalar(p);
        }
        else if (ovIsString(p))
        {
            try
            {
                port = boost::lexical_cast<int32_t>(ovToString(p));
            }
            catch (std::exception&)
            {
                throw InvalidArgumentException("Could not parse port number");
            }
        }
        else
        {
            throw InvalidArgumentException("Port must be int32, double, or string");
        }

        t->StartServer(port);

        if (port == 0)
        {
            octave_stdout << "Server started on port: " << t->GetListenPort() << std::endl;
        }
        return octave_value();
    }

    if (command == "GetTcpListenPort")
    {
        boost::shared_ptr<TcpTransport> t = tcp_transport.lock();
        if (!t)
            throw InvalidOperationException("TcpTransport not running");
        return CreateInt32Scalar(t->GetListenPort());
    }

    if (command == "StartTcpServerUsingPortSharer")
    {
        boost::shared_ptr<TcpTransport> t = tcp_transport.lock();
        if (!t)
            throw InvalidOperationException("TcpTransport not running");
        t->StartServerUsingPortSharer();
        return octave_value();
    }

    if (command == "IsTcpPortSharerRunning")
    {
        boost::shared_ptr<TcpTransport> t = tcp_transport.lock();
        if (!t)
            throw InvalidOperationException("TcpTransport not running");
        return CreateLogicalScalar(t->IsPortSharerRunning());
    }

    if (command == "LoadTlsNodeCertificate")
    {
        boost::shared_ptr<TcpTransport> t = tcp_transport.lock();
        if (!t)
            throw InvalidOperationException("TcpTransport not running");
        t->LoadTlsNodeCertificate();
        return octave_value();
    }

    if (command == "IsTlsNodeCertificateLoaded")
    {
        boost::shared_ptr<TcpTransport> t = tcp_transport.lock();
        if (!t)
            throw InvalidOperationException("TcpTransport not running");
        return CreateLogicalScalar(t->IsTlsNodeCertificateLoaded());
    }

    if (command == "RegisterService")
    {
        check_args(args, 4, 5, command);
        std::string name = ovToString(args(1));
        std::string type = ovToString(args(2));
        OvPtr ovobj = MakeOvPtr(args(3));

        boost::tuple<boost::string_ref, boost::string_ref> s1 = SplitQualifiedName(type);
        boost::shared_ptr<ServiceDefinition> def = RobotRaconteurNode::s()->GetServiceType(s1.get<0>())->ServiceDef();
        boost::shared_ptr<ServiceEntryDefinition> type1;
        BOOST_FOREACH (boost::shared_ptr<ServiceEntryDefinition>& e, def->Objects)
        {
            if (e->Name == s1.get<1>())
            {
                type1 = e;
                break;
            }
        }

        if (!type1)
            throw ServiceException("Unknown service type: " + type);

        BOOST_FOREACH (boost::shared_ptr<MemberDefinition>& e, type1->Members)
        {
            if (boost::dynamic_pointer_cast<PropertyDefinition>(e) == 0 &&
                boost::dynamic_pointer_cast<FunctionDefinition>(e) == 0 &&
                boost::dynamic_pointer_cast<EventDefinition>(e) == 0)
                throw ServiceException(
                    "Octave service objects can only have members of type property, function, and event");
        }

        boost::shared_ptr<OctRRObject> o = boost::make_shared<OctRRObject>();
        o->ovobj = ovobj;
        o->type = type1;
        o->strtype = type;

        if (nrhs == 4)
        {
            RobotRaconteurNode::s()->RegisterService(name, s1.get<0>(), o);
        }
        else
        {
            std::string authdata = ovToString(args(4));

            RR_SHARED_PTR<PasswordFileUserAuthenticator> p = RR_MAKE_SHARED<PasswordFileUserAuthenticator>(authdata);
            std::map<std::string, std::string> policies;
            policies.insert(std::make_pair("requirevaliduser", "true"));
            policies.insert(std::make_pair("allowobjectlock", "true"));

            RR_SHARED_PTR<ServiceSecurityPolicy> s = RR_MAKE_SHARED<ServiceSecurityPolicy>(p, policies);

            RobotRaconteurNode::s()->RegisterService(name, s1.get<0>(), o, s);
        }
        return octave_value();
    }

    if (command == "CloseService")
    {
        check_args(args, 2, 2, command);
        RobotRaconteurNode::s()->CloseService(ovToString(args(1)));
        return octave_value();
    }

    if (command == "DispatchSkelEvent")
    {
        check_args(args, 4, 4, command);
        int32_t skelid = GetInt32Scalar(args(1));
        std::string name = ovToString(args(2));

        boost::shared_ptr<OctServiceSkel> skel;
        {
            boost::mutex::scoped_lock lock(skels_lock);
            std::map<int, boost::weak_ptr<OctServiceSkel> >::iterator e = skels.find(skelid);
            if (e != skels.end())
                skel = e->second.lock();
        }

        if (!skel)
            return octave_value();

        skel->DispatchOctEvent(name, args(3));
        return octave_value();
    }

    if (command == "NotifyEvent")
    {
        check_args(args, 4, 4, command);
        std::string name = ovToString(args(2));
        std::list<boost::shared_ptr<OctServiceSkel> > skels2;
        {
            boost::mutex::scoped_lock lock(skels_lock);
            for (std::map<int, boost::weak_ptr<OctServiceSkel> >::iterator e = skels.begin(); e != skels.end(); e++)
            {
                boost::shared_ptr<OctServiceSkel> s = e->second.lock();
                if (s)
                    skels2.push_back(s);
            }
        }
        BOOST_FOREACH (boost::shared_ptr<OctServiceSkel>& s, skels2)
        {
            if (s->obj && s->obj->ovobj && OvSameObject(*s->obj->ovobj, args(1)))
            {
                s->DispatchOctEvent(name, args(3));
            }
        }
        return octave_value();
    }

    if (command == "ProcessServerRequests")
    {
        check_args(args, 2, 2, command);
        int32_t timeout = ovToTimeout(args(1));

        skels_waiting.WaitOne(timeout);

        std::list<boost::weak_ptr<OctServiceSkel> > skels2;
        {
            boost::mutex::scoped_lock lock(skels_lock);
            for (std::map<int, boost::weak_ptr<OctServiceSkel> >::iterator e = skels.begin(); e != skels.end();)
            {
                boost::shared_ptr<OctServiceSkel> temp = e->second.lock();
                if (temp)
                {
                    skels2.push_back(e->second);
                    e++;
                }
                else
                {
                    skels.erase(e++);
                }
            }
        }

        BOOST_FOREACH (boost::weak_ptr<OctServiceSkel>& e, skels2)
        {
            boost::shared_ptr<OctServiceSkel> skel3 = e.lock();
            if (skel3)
                skel3->ProcessRequests();
        }
        return octave_value();
    }

    if (command == "SubscribeServiceInfo2")
    {
        check_args(args, 2, 3, command);
        return SubscribeServiceInfo2(args(1), arg_or_undef(args, 2));
    }

    if (command == "SubscribeServiceByType")
    {
        check_args(args, 2, 3, command);
        return SubscribeServiceByType(args(1), arg_or_undef(args, 2));
    }

    if (command == "SubscribeService")
    {
        if (nrhs != 2 && nrhs != 4)
            throw InvalidArgumentException("RobotRaconteurOct SubscribeService requires 2 or 4 input arguments");
        if (nrhs == 2)
            return SubscribeService(args(1), octave_value(), octave_value());
        return SubscribeService(args(1), args(2), args(3));
    }

    if (command == "GetTransportTimeout")
    {
        boost::shared_ptr<TcpTransport> t = tcp_transport.lock();
        if (!t)
            throw InternalErrorException("Internal error, could not contact transport");
        return CreateDoubleScalar(boost::lexical_cast<double>(t->GetDefaultReceiveTimeout()) / 1000);
    }

    if (command == "SetTransportTimeout")
    {
        check_args(args, 2, 2, command);
        int32_t timeout = ovToTimeout(args(1));
        boost::shared_ptr<TcpTransport> t = tcp_transport.lock();
        if (!t)
            throw InternalErrorException("Internal error, could not contact transport");
        t->SetDefaultReceiveTimeout(timeout);
        return octave_value();
    }

    if (command == "GetRequestTimeout")
    {
        return CreateDoubleScalar(boost::lexical_cast<double>(RobotRaconteurNode::s()->GetRequestTimeout()) / 1000);
    }

    if (command == "SetRequestTimeout")
    {
        check_args(args, 2, 2, command);
        RobotRaconteurNode::s()->SetRequestTimeout(ovToTimeout(args(1)));
        return octave_value();
    }

    if (command == "GetLogLevel")
    {
        std::string level;
        switch (RobotRaconteurNode::s()->GetLogLevel())
        {
        case RobotRaconteur_LogLevel_Fatal:
            level = "FATAL";
            break;
        case RobotRaconteur_LogLevel_Error:
            level = "ERROR";
            break;
        case RobotRaconteur_LogLevel_Warning:
            level = "WARNING";
            break;
        case RobotRaconteur_LogLevel_Info:
            level = "INFO";
            break;
        case RobotRaconteur_LogLevel_Debug:
            level = "DEBUG";
            break;
        case RobotRaconteur_LogLevel_Trace:
            level = "TRACE";
            break;
        default:
            level = "DISABLE";
            break;
        }
        return octave_value(level);
    }

    if (command == "SetLogLevel")
    {
        check_args(args, 2, 2, command);
        std::string level = ovToString(args(1));
        boost::to_lower(level);
        if (level == "disable")
            RobotRaconteurNode::s()->SetLogLevel(RobotRaconteur_LogLevel_Disable);
        else if (level == "fatal")
            RobotRaconteurNode::s()->SetLogLevel(RobotRaconteur_LogLevel_Fatal);
        else if (level == "error")
            RobotRaconteurNode::s()->SetLogLevel(RobotRaconteur_LogLevel_Error);
        else if (level == "warning")
            RobotRaconteurNode::s()->SetLogLevel(RobotRaconteur_LogLevel_Warning);
        else if (level == "info")
            RobotRaconteurNode::s()->SetLogLevel(RobotRaconteur_LogLevel_Info);
        else if (level == "debug")
            RobotRaconteurNode::s()->SetLogLevel(RobotRaconteur_LogLevel_Debug);
        else if (level == "trace")
            RobotRaconteurNode::s()->SetLogLevel(RobotRaconteur_LogLevel_Trace);
        else
            throw InvalidArgumentException("Invalid log level: " + level);
        return octave_value();
    }

    if (command == "OpenLogFile")
    {
        check_args(args, 2, 2, command);
        RR_SHARED_PTR<FileLogRecordHandler> fhandler = RR_MAKE_SHARED<FileLogRecordHandler>();
        fhandler->OpenFile(ovToString(args(1)));
        RobotRaconteurNode::s()->SetLogRecordHandler(fhandler);
        return octave_value();
    }

    if (command == "CloseLogFile")
    {
        RobotRaconteurNode::s()->SetLogRecordHandler(RR_SHARED_PTR<FileLogRecordHandler>());
        return octave_value();
    }

    throw InvalidArgumentException("Unknown command for RobotRaconteurOct: " + command);
}

DEFMETHOD_DLD(RobotRaconteurOct, interp, args, nargout,
              "-*- texinfo -*-\n"
              "@deftypefn {} {@var{ret} =} RobotRaconteurOct (@var{command}, @dots{})\n"
              "Internal Robot Raconteur entry point. Use the RobotRaconteur class instead.\n"
              "@end deftypefn")
{
    RR_UNUSED(nargout);

    // Errors are collected and raised after all C++ objects are destroyed so error() never unwinds
    // through Robot Raconteur code
    std::string err_id;
    std::string err_msg;
    octave_value ret;

    try
    {
        if (args.length() < 1)
            throw InvalidArgumentException("RobotRaconteurOct requires at least one argument");

        std::string command = ovToString(args(0));

        if (command == "__atexit__")
        {
            rrShutdown();
            return octave_value_list();
        }

        rrInit(interp);

        OvFreeDeferred();

        ret = DoCommand(command, args);

        OvFreeDeferred();
    }
    catch (RobotRaconteurException& e)
    {
        err_id = "RobotRaconteur:" + boost::replace_all_copy(e.Error, ".", "_");
        err_msg = "RobotRaconteur Error: " + e.Error + " " + e.Message;
    }
    catch (const octave::execution_exception&)
    {
        // An Octave error raised by an interpreter API call: let it propagate with its own message
        throw;
    }
    catch (std::exception& e)
    {
        err_id = "RobotRaconteur:Error";
        err_msg = "RobotRaconteur Error: " + std::string(typeid(e).name()) + " " + std::string(e.what());
    }

    if (!err_msg.empty())
    {
        error_with_id(err_id.c_str(), "%s", err_msg.c_str());
    }

    if (ret.is_defined())
        return octave_value_list(ret);
    return octave_value_list();
}
