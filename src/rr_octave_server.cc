// Robot Raconteur native GNU Octave binding - server side (service skel)
//
// Ported from the Robot Raconteur MATLAB MEX binding, Copyright 2011-2020 Wason Technology, LLC,
// Apache License 2.0.
//
// Threading: CallGetProperty / CallSetProperty / CallFunction run on Robot Raconteur threads and only
// queue the request. ProcessRequests runs on the interpreter thread (ProcessServerRequests command),
// calls into the Octave server object and sends the response asynchronously.

#include "rr_octave.h"

#include <boost/foreach.hpp>

// ---------------------------------------------------------------------------------------------
// Globals
// ---------------------------------------------------------------------------------------------

std::map<int, boost::weak_ptr<OctServiceSkel> > skels;
boost::mutex skels_lock;
int skelscount = 100;
AutoResetEvent skels_waiting;

// Requests are queued until the Octave script calls ProcessServerRequests. Bound the queues so a
// remote peer cannot grow them without limit while Octave is busy.
static const size_t OCT_MAX_QUEUED_REQUESTS = 1024;

static void OctServiceSkel_CheckRequestQueue(size_t queued)
{
    if (queued >= OCT_MAX_QUEUED_REQUESTS)
        throw OperationFailedException("Octave service request queue full");
}

static void OctServiceSkel_Recover()
{
    octave::interpreter* interp = OvGetInterpreter();
    if (interp)
        interp->recover_from_exception();
}

static octave_value OctServiceSkel_MakeDotS(const std::string& name)
{
    octave_scalar_map S;
    S.assign("type", octave_value("."));
    S.assign("subs", octave_value(name));
    return octave_value(S);
}

// ---------------------------------------------------------------------------------------------
// OctServiceSkel
// ---------------------------------------------------------------------------------------------

void OctServiceSkel::Init(boost::string_ref s, const RR_SHARED_PTR<RRObject>& o, const RR_SHARED_PTR<ServerContext>& c)
{
    {
        boost::mutex::scoped_lock lock(skels_lock);
        skelscount++;
        skelid = skelscount;
        boost::weak_ptr<OctServiceSkel> skelsp = boost::dynamic_pointer_cast<OctServiceSkel>(shared_from_this());
        skels.insert(std::make_pair(skelid, skelsp));
        obj = boost::dynamic_pointer_cast<OctRRObject>(o);
    }

    ServiceSkel::Init(s, o, c);
}

RR_INTRUSIVE_PTR<MessageEntry> OctServiceSkel::CallGetProperty(const RR_INTRUSIVE_PTR<MessageEntry>& m)
{
    boost::mutex::scoped_lock lock(request_lock);

    bool found = false;
    BOOST_FOREACH (boost::shared_ptr<MemberDefinition>& e, obj->type->Members)
    {
        if ((e)->Name == m->MemberName.str() && boost::dynamic_pointer_cast<PropertyDefinition>(e) != 0)
        {
            found = true;
            break;
        }
    }

    if (!found)
        throw MemberNotFoundException("Property " + m->MemberName.str() + " not found");

    OctServiceSkel_CheckRequestQueue(property_get_requests.size() + property_set_requests.size() +
                                     function_requests.size());
    property_get_requests.push_back(boost::make_tuple(m, ServerEndpoint::GetCurrentEndpoint()));
    skels_waiting.Set();
    return RR_INTRUSIVE_PTR<MessageEntry>();
}

RR_INTRUSIVE_PTR<MessageEntry> OctServiceSkel::CallSetProperty(const RR_INTRUSIVE_PTR<MessageEntry>& m)
{
    boost::mutex::scoped_lock lock(request_lock);

    bool found = false;
    BOOST_FOREACH (boost::shared_ptr<MemberDefinition>& e, obj->type->Members)
    {
        if ((e)->Name == m->MemberName.str() && boost::dynamic_pointer_cast<PropertyDefinition>(e) != 0)
        {
            found = true;
            break;
        }
    }

    if (!found)
        throw MemberNotFoundException("Property " + m->MemberName.str() + " not found");

    OctServiceSkel_CheckRequestQueue(property_get_requests.size() + property_set_requests.size() +
                                     function_requests.size());
    property_set_requests.push_back(boost::make_tuple(m, ServerEndpoint::GetCurrentEndpoint()));
    skels_waiting.Set();
    return RR_INTRUSIVE_PTR<MessageEntry>();
}

RR_INTRUSIVE_PTR<MessageEntry> OctServiceSkel::CallFunction(const RR_INTRUSIVE_PTR<MessageEntry>& m)
{
    boost::mutex::scoped_lock lock(request_lock);

    bool found = false;
    BOOST_FOREACH (boost::shared_ptr<MemberDefinition>& e, obj->type->Members)
    {
        if ((e)->Name == m->MemberName.str() && boost::dynamic_pointer_cast<FunctionDefinition>(e) != 0)
        {
            found = true;
            break;
        }
    }

    if (!found)
        throw MemberNotFoundException("Function " + m->MemberName.str() + " not found");

    OctServiceSkel_CheckRequestQueue(property_get_requests.size() + property_set_requests.size() +
                                     function_requests.size());
    function_requests.push_back(boost::make_tuple(m, ServerEndpoint::GetCurrentEndpoint()));
    skels_waiting.Set();
    return RR_INTRUSIVE_PTR<MessageEntry>();
}

void OctServiceSkel::RegisterEvents(const RR_SHARED_PTR<RRObject>& obj1)
{
    // Octave classdef does not implement events/notify. Service events are sent with
    // RobotRaconteur.NotifyEvent(obj, eventname, ...), which finds the skels serving obj
    // (see the NotifyEvent command in rr_octave.cc).
    RR_UNUSED(obj1);
}

void OctServiceSkel::DispatchOctEvent(const std::string& name, const octave_value& parameters)
{
    try
    {
        BOOST_FOREACH (boost::shared_ptr<MemberDefinition>& e, obj->type->Members)
        {
            if ((e)->Name == name)
            {
                boost::shared_ptr<EventDefinition> def = boost::dynamic_pointer_cast<EventDefinition>(e);
                if (def)
                {
                    if (!parameters.is_defined() || !parameters.iscell() ||
                        static_cast<size_t>(parameters.numel()) != def->Parameters.size())
                    {
                        OvWarning("", "Could not dispatch event " + name + " due to parameter mismatch");
                        return;
                    }

                    Cell params = parameters.cell_value();

                    RR_INTRUSIVE_PTR<MessageEntry> mm =
                        CreateMessageEntry(RobotRaconteur::MessageEntryType_EventReq, name);

                    for (size_t i = 0; i < def->Parameters.size(); i++)
                    {
                        try
                        {
                            RR_INTRUSIVE_PTR<MessageElement> el =
                                PackOvToMessageElement(params(static_cast<octave_idx_type>(i)), def->Parameters.at(i),
                                                       RR_SHARED_PTR<ServiceStub>());
                            mm->AddElement(el);
                        }
                        catch (const octave::execution_exception&)
                        {
                            OctServiceSkel_Recover();
                            OvWarning("", "Could not dispatch event " + name + " due to parameter mismatch");
                            return;
                        }
                        catch (std::exception&)
                        {
                            OvWarning("", "Could not dispatch event " + name + " due to parameter mismatch");
                            return;
                        }
                    }

                    SendEvent(mm);
                    return;
                }
            }
        }
    }
    catch (const octave::execution_exception&)
    {
        OctServiceSkel_Recover();
        OvWarning("", "Could not dispatch event");
        return;
    }
    catch (std::exception&)
    {
        OvWarning("", "Could not dispatch event");
        return;
    }
    OvWarning("", "Invalid event member for object");
}

// Call fn on the interpreter thread; on Octave error warn and throw OperationFailedException with the
// Octave error message (matches the MATLAB binding behavior).
static octave_value_list OctServiceSkel_Call(const std::string& fn, const octave_value_list& args, int nargout)
{
    octave_value_list out;
    std::string err_id;
    std::string err_msg;
    if (!OvTrapFeval(fn, args, nargout, out, err_id, err_msg))
    {
        OvWarning("", err_msg);
        throw OperationFailedException(err_msg);
    }
    return out;
}

void OctServiceSkel::ProcessRequests()
{
    while (true)
    {
        boost::tuple<RR_INTRUSIVE_PTR<MessageEntry>, boost::shared_ptr<ServerEndpoint> > pg;
        boost::tuple<RR_INTRUSIVE_PTR<MessageEntry>, boost::shared_ptr<ServerEndpoint> > ps;
        boost::tuple<RR_INTRUSIVE_PTR<MessageEntry>, boost::shared_ptr<ServerEndpoint> > f;

        {
            boost::mutex::scoped_lock lock(request_lock);
            if (!property_get_requests.empty())
            {
                pg = property_get_requests.front();
                property_get_requests.pop_front();
            }

            if (!property_set_requests.empty())
            {
                ps = property_set_requests.front();
                property_set_requests.pop_front();
            }

            if (!function_requests.empty())
            {
                f = function_requests.front();
                function_requests.pop_front();
            }
        }

        if (!pg.get<0>() && !ps.get<0>() && !f.get<0>())
            return;

        if (pg.get<0>())
        {
            try
            {
                RR_INTRUSIVE_PTR<MessageElement> ret;
                boost::shared_ptr<PropertyDefinition> def;

                BOOST_FOREACH (boost::shared_ptr<MemberDefinition>& e, obj->type->Members)
                {
                    if (pg.get<0>()->MemberName.str() == (e)->Name)
                    {
                        def = boost::dynamic_pointer_cast<PropertyDefinition>(e);
                        break;
                    }
                }

                if (!def)
                    throw MemberNotFoundException("Member not found: " + pg.get<0>()->MemberName.str());

                octave_value_list args2;
                args2(0) = *obj->ovobj;
                args2(1) = OctServiceSkel_MakeDotS(def->Name);

                octave_value_list out = OctServiceSkel_Call("subsref", args2, 1);
                if (out.length() < 1 || !out(0).is_defined())
                    throw OperationFailedException("Property get returned no value");

                ret = PackOvToMessageElement(out(0), def->Type, RR_SHARED_PTR<ServiceStub>());

                EndAsyncCallGetProperty(shared_from_this(), ret, boost::shared_ptr<RobotRaconteurException>(),
                                        pg.get<0>(), pg.get<1>());
            }
            catch (RobotRaconteurException& e)
            {
                boost::shared_ptr<RobotRaconteurException> sp_e = boost::make_shared<RobotRaconteurException>(e);
                EndAsyncCallGetProperty(shared_from_this(), RR_INTRUSIVE_PTR<MessageElement>(), sp_e, pg.get<0>(),
                                        pg.get<1>());
            }
            catch (const octave::execution_exception& e)
            {
                OctServiceSkel_Recover();
                boost::shared_ptr<RobotRaconteurException> sp_e =
                    boost::make_shared<RobotRaconteurRemoteException>("OctaveError", e.message());
                EndAsyncCallGetProperty(shared_from_this(), RR_INTRUSIVE_PTR<MessageElement>(), sp_e, pg.get<0>(),
                                        pg.get<1>());
            }
            catch (std::exception& e)
            {
                boost::shared_ptr<RobotRaconteurException> sp_e = boost::make_shared<RobotRaconteurRemoteException>(
                    std::string(typeid(e).name()), std::string(e.what()));
                EndAsyncCallGetProperty(shared_from_this(), RR_INTRUSIVE_PTR<MessageElement>(), sp_e, pg.get<0>(),
                                        pg.get<1>());
            }
        }

        if (ps.get<0>())
        {
            try
            {
                boost::shared_ptr<PropertyDefinition> def;

                BOOST_FOREACH (boost::shared_ptr<MemberDefinition>& e, obj->type->Members)
                {
                    if (ps.get<0>()->MemberName == (e)->Name)
                    {
                        def = boost::dynamic_pointer_cast<PropertyDefinition>(e);
                        break;
                    }
                }

                if (!def)
                    throw MemberNotFoundException("Member not found: " + ps.get<0>()->MemberName.str());

                octave_value val = UnpackMessageElementToOv(ps.get<0>()->FindElement("value"), def->Type,
                                                            RR_SHARED_PTR<ServiceStub>());

                octave_value_list args2;
                args2(0) = *obj->ovobj;
                args2(1) = OctServiceSkel_MakeDotS(def->Name);
                args2(2) = val;

                // Server objects are expected to be handle objects. For value objects (old-style classes,
                // structs) keep the modified object returned by subsasgn.
                octave_value_list out = OctServiceSkel_Call("subsasgn", args2, 1);
                if (out.length() > 0 && out(0).is_defined() && !(*obj->ovobj).is_classdef_object())
                {
                    *obj->ovobj = out(0);
                }

                EndAsyncCallSetProperty(shared_from_this(), boost::shared_ptr<RobotRaconteurException>(), ps.get<0>(),
                                        ps.get<1>());
            }
            catch (RobotRaconteurException& e)
            {
                boost::shared_ptr<RobotRaconteurException> sp_e = boost::make_shared<RobotRaconteurException>(e);
                EndAsyncCallSetProperty(shared_from_this(), sp_e, ps.get<0>(), ps.get<1>());
            }
            catch (const octave::execution_exception& e)
            {
                OctServiceSkel_Recover();
                boost::shared_ptr<RobotRaconteurException> sp_e =
                    boost::make_shared<RobotRaconteurRemoteException>("OctaveError", e.message());
                EndAsyncCallSetProperty(shared_from_this(), sp_e, ps.get<0>(), ps.get<1>());
            }
            catch (std::exception& e)
            {
                boost::shared_ptr<RobotRaconteurException> sp_e = boost::make_shared<RobotRaconteurRemoteException>(
                    std::string(typeid(e).name()), std::string(e.what()));
                EndAsyncCallSetProperty(shared_from_this(), sp_e, ps.get<0>(), ps.get<1>());
            }
        }

        if (f.get<0>())
        {
            try
            {
                RR_INTRUSIVE_PTR<MessageElement> ret;
                boost::shared_ptr<FunctionDefinition> calldef;
                BOOST_FOREACH (boost::shared_ptr<MemberDefinition>& ee, obj->type->Members)
                {
                    boost::shared_ptr<FunctionDefinition> calldef1 =
                        boost::dynamic_pointer_cast<FunctionDefinition>(ee);
                    if (calldef1)
                    {
                        if (calldef1->Name == f.get<0>()->MemberName.str())
                        {
                            calldef = calldef1;
                            break;
                        }
                    }
                }
                if (!calldef)
                    throw MemberNotFoundException("Invalid member name");

                std::string member_name = f.get<0>()->MemberName.str().to_string();

                // feval(member_name, obj, args...)
                octave_value_list args2;
                args2(0) = octave_value(member_name);
                args2(1) = *obj->ovobj;
                int argi = 2;
                BOOST_FOREACH (boost::shared_ptr<TypeDefinition>& ee, calldef->Parameters)
                {
                    RR_INTRUSIVE_PTR<MessageElement> arg = f.get<0>()->FindElement((ee)->Name);
                    args2(argi++) = UnpackMessageElementToOv(arg, ee, RR_SHARED_PTR<ServiceStub>());
                }

                if (calldef->ReturnType->Type == DataTypes_void_t)
                {
                    OctServiceSkel_Call("feval", args2, 0);
                }
                else
                {
                    octave_value_list out = OctServiceSkel_Call("feval", args2, 1);
                    if (out.length() < 1 || !out(0).is_defined())
                        throw OperationFailedException("Function " + member_name + " returned no value");

                    ret = PackOvToMessageElement(out(0), calldef->ReturnType, RR_SHARED_PTR<ServiceStub>());
                }

                EndAsyncCallFunction(shared_from_this(), ret, boost::shared_ptr<RobotRaconteurException>(), f.get<0>(),
                                     f.get<1>());
            }
            catch (RobotRaconteurException& e)
            {
                boost::shared_ptr<RobotRaconteurException> sp_e = boost::make_shared<RobotRaconteurException>(e);
                EndAsyncCallFunction(shared_from_this(), RR_INTRUSIVE_PTR<MessageElement>(), sp_e, f.get<0>(),
                                     f.get<1>());
            }
            catch (const octave::execution_exception& e)
            {
                OctServiceSkel_Recover();
                boost::shared_ptr<RobotRaconteurException> sp_e =
                    boost::make_shared<RobotRaconteurRemoteException>("OctaveError", e.message());
                EndAsyncCallFunction(shared_from_this(), RR_INTRUSIVE_PTR<MessageElement>(), sp_e, f.get<0>(),
                                     f.get<1>());
            }
            catch (std::exception& e)
            {
                boost::shared_ptr<RobotRaconteurException> sp_e = boost::make_shared<RobotRaconteurRemoteException>(
                    std::string(typeid(e).name()), std::string(e.what()));
                EndAsyncCallFunction(shared_from_this(), RR_INTRUSIVE_PTR<MessageElement>(), sp_e, f.get<0>(),
                                     f.get<1>());
            }
        }
    }
}
