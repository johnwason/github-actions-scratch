// Robot Raconteur native GNU Octave binding - service factory and client stub
//
// Ported from the Robot Raconteur MATLAB MEX binding, Copyright 2011-2020 Wason Technology, LLC,
// Apache License 2.0.

#include "rr_octave.h"

#include <boost/algorithm/string.hpp>
#include <boost/foreach.hpp>
#include <boost/range/algorithm.hpp>

std::map<int32_t, boost::shared_ptr<OctServiceStub> > stubs;
int stubcount = 100;
boost::recursive_mutex stubs_lock;

boost::shared_ptr<OctServiceStub> FindStub(int32_t stubid)
{
    boost::recursive_mutex::scoped_lock lock(stubs_lock);
    std::map<int32_t, RR_SHARED_PTR<OctServiceStub> >::iterator e1 = stubs.find(stubid);
    if (e1 == stubs.end())
        throw InvalidArgumentException("Cannot find stub");
    return e1->second;
}

// ---------------------------------------------------------------------------------------------
// Index struct helpers
// ---------------------------------------------------------------------------------------------

static std::string S_type(const octave_value& S, octave_idx_type i)
{
    octave_value t = OvGetField(S, i, "type");
    if (!ovIsString(t))
        throw InvalidArgumentException("RobotRaconteurOct error");
    return ovToString(t);
}

static octave_value S_subs(const octave_value& S, octave_idx_type i) { return OvGetField(S, i, "subs"); }

static Cell S_cell(const octave_value& S, octave_idx_type i)
{
    octave_value s = S_subs(S, i);
    if (!s.is_defined() || !s.iscell())
        throw InvalidArgumentException("RobotRaconteurOct error");
    return s.cell_value();
}

static octave_value EmptyDoubleColumn() { return octave_value(NDArray(dim_vector(0, 1))); }
static octave_value EmptyDoubleRow() { return octave_value(NDArray(dim_vector(1, 0))); }

// ---------------------------------------------------------------------------------------------
// OctServiceFactory
// ---------------------------------------------------------------------------------------------

OctServiceFactory::OctServiceFactory(const std::string& defstring)
{
    this->defstring = defstring;
    servicedef = RR_MAKE_SHARED<ServiceDefinition>();
    servicedef->FromString(defstring);
}

OctServiceFactory::OctServiceFactory(const boost::shared_ptr<RobotRaconteur::ServiceDefinition>& def)
{
    this->defstring = def->ToString();
    servicedef = def;
}

std::string OctServiceFactory::GetServiceName() { return servicedef->Name; }

std::string OctServiceFactory::DefString() { return defstring; }

RR_SHARED_PTR<ServiceDefinition> OctServiceFactory::ServiceDef() { return servicedef; }

RR_SHARED_PTR<RobotRaconteur::StructureStub> OctServiceFactory::FindStructureStub(boost::string_ref s)
{
    RR_UNUSED(s);
    throw ServiceException("Invalid for wrapped service type");
}

RR_INTRUSIVE_PTR<RobotRaconteur::MessageElementNestedElementList> OctServiceFactory::PackStructure(
    const RR_INTRUSIVE_PTR<RobotRaconteur::RRStructure>& structin)
{
    RR_UNUSED(structin);
    throw ServiceException("Invalid for wrapped service type");
}

RR_INTRUSIVE_PTR<RobotRaconteur::RRValue> OctServiceFactory::UnpackStructure(
    const RR_INTRUSIVE_PTR<RobotRaconteur::MessageElementNestedElementList>& mstructin)
{
    RR_UNUSED(mstructin);
    throw ServiceException("Invalid for wrapped service type");
}
RR_INTRUSIVE_PTR<MessageElementNestedElementList> OctServiceFactory::PackPodArray(
    const RR_INTRUSIVE_PTR<RobotRaconteur::RRPodBaseArray>& structure)
{
    RR_UNUSED(structure);
    throw ServiceException("Invalid for wrapped service type");
}
RR_INTRUSIVE_PTR<RRPodBaseArray> OctServiceFactory::UnpackPodArray(
    const RR_INTRUSIVE_PTR<RobotRaconteur::MessageElementNestedElementList>& structure)
{
    RR_UNUSED(structure);
    throw ServiceException("Invalid for wrapped service type");
}
RR_INTRUSIVE_PTR<MessageElementNestedElementList> OctServiceFactory::PackPodMultiDimArray(
    const RR_INTRUSIVE_PTR<RobotRaconteur::RRPodBaseMultiDimArray>& structure)
{
    RR_UNUSED(structure);
    throw ServiceException("Invalid for wrapped service type");
}
RR_INTRUSIVE_PTR<RRPodBaseMultiDimArray> OctServiceFactory::UnpackPodMultiDimArray(
    const RR_INTRUSIVE_PTR<RobotRaconteur::MessageElementNestedElementList>& structure)
{
    RR_UNUSED(structure);
    throw ServiceException("Invalid for wrapped service type");
}
RR_INTRUSIVE_PTR<MessageElementNestedElementList> OctServiceFactory::PackNamedArray(
    const RR_INTRUSIVE_PTR<RobotRaconteur::RRNamedBaseArray>& structure)
{
    RR_UNUSED(structure);
    throw ServiceException("Invalid for wrapped service type");
}
RR_INTRUSIVE_PTR<RRNamedBaseArray> OctServiceFactory::UnpackNamedArray(
    const RR_INTRUSIVE_PTR<RobotRaconteur::MessageElementNestedElementList>& structure)
{
    RR_UNUSED(structure);
    throw ServiceException("Invalid for wrapped service type");
}
RR_INTRUSIVE_PTR<MessageElementNestedElementList> OctServiceFactory::PackNamedMultiDimArray(
    const RR_INTRUSIVE_PTR<RobotRaconteur::RRNamedBaseMultiDimArray>& structure)
{
    RR_UNUSED(structure);
    throw ServiceException("Invalid for wrapped service type");
}
RR_INTRUSIVE_PTR<RRNamedBaseMultiDimArray> OctServiceFactory::UnpackNamedMultiDimArray(
    const RR_INTRUSIVE_PTR<RobotRaconteur::MessageElementNestedElementList>& structure)
{
    RR_UNUSED(structure);
    throw ServiceException("Invalid for wrapped service type");
}

RR_SHARED_PTR<RobotRaconteur::ServiceStub> OctServiceFactory::CreateStub(
    boost::string_ref type, boost::string_ref path, const RR_SHARED_PTR<RobotRaconteur::ClientContext>& context)
{
    boost::tuple<boost::string_ref, boost::string_ref> res = SplitQualifiedName(type);

    std::string servicetype = res.get<0>().to_string();
    std::string objecttype = res.get<1>().to_string();
    if (servicetype != GetServiceName())
        return RobotRaconteur::RobotRaconteurNode::s()->GetServiceType(servicetype)->CreateStub(type, path, context);
    BOOST_FOREACH (RR_SHARED_PTR<ServiceEntryDefinition>& ee, servicedef->Objects)
    {
        if (ee->Name == objecttype)
        {
            RR_SHARED_PTR<OctServiceStub> out = RR_MAKE_SHARED<OctServiceStub>(path, ee, context);
            out->RRInitStub();
            return out;
        }
    }
    throw RobotRaconteur::ServiceException("Invalid service stub type.");
}

RR_SHARED_PTR<RobotRaconteur::ServiceSkel> OctServiceFactory::CreateSkel(
    boost::string_ref type, boost::string_ref path, const RR_SHARED_PTR<RobotRaconteur::RRObject>& obj,
    const RR_SHARED_PTR<RobotRaconteur::ServerContext>& context)
{
    boost::tuple<boost::string_ref, boost::string_ref> res = SplitQualifiedName(type);

    std::string servicetype = res.get<0>().to_string();
    if (servicetype != GetServiceName())
        throw ServiceException("Octave cannot create objref skels");

    RR_SHARED_PTR<OctServiceSkel> out = RR_MAKE_SHARED<OctServiceSkel>();
    out->Init(path.to_string(), obj, context);
    return out;
}

RR_SHARED_PTR<ServiceFactory> OctDynamicServiceFactory::CreateServiceFactory(boost::string_ref def)
{
    return RR_MAKE_SHARED<OctServiceFactory>(def.to_string());
}

std::vector<RR_SHARED_PTR<ServiceFactory> > OctDynamicServiceFactory::CreateServiceFactories(
    const std::vector<std::string>& def)
{
    std::vector<RR_SHARED_PTR<ServiceFactory> > out;
    BOOST_FOREACH (const std::string& ee, def)
    {
        out.push_back(RR_MAKE_SHARED<OctServiceFactory>(ee));
    }
    return out;
}

// ---------------------------------------------------------------------------------------------
// OctServiceStub
// ---------------------------------------------------------------------------------------------

OctServiceStub::OctServiceStub(boost::string_ref path, const RR_SHARED_PTR<ServiceEntryDefinition>& type,
                               const RR_SHARED_PTR<RobotRaconteur::ClientContext>& c)
    : RobotRaconteur::ServiceStub(path, c)
{
    RR_objecttype = type;
    stubid = 0;
    EnableEvents = false;
    eventconnections_count = 10;
}

template <typename T>
static void InsertArrayMemory(OctServiceStub* stub, const RR_SHARED_PTR<MemoryDefinition>& m,
                              const RR_SHARED_PTR<ServiceStub>& self)
{
    if (m->Type->ArrayType == DataTypes_ArrayTypes_array)
    {
        RR_SHARED_PTR<ArrayMemoryBase> o = RR_MAKE_SHARED<ArrayMemoryClient<T> >(m->Name, self, m->Direction());
        stub->arraymemories.insert(std::make_pair(m->Name, o));
    }
    else
    {
        RR_SHARED_PTR<MultiDimArrayMemoryBase> o =
            RR_MAKE_SHARED<MultiDimArrayMemoryClient<T> >(m->Name, self, m->Direction());
        stub->multidimarraymemories.insert(std::make_pair(m->Name, o));
    }
}

void OctServiceStub::RRInitStub()
{
    BOOST_FOREACH (RR_SHARED_PTR<MemberDefinition>& e, RR_objecttype->Members)
    {
        RR_SHARED_PTR<PipeDefinition> p = boost::dynamic_pointer_cast<PipeDefinition>(e);
        if (p)
        {
            RR_SHARED_PTR<OctPipeClient> c =
                RR_MAKE_SHARED<OctPipeClient>(p->Name, shared_from_this(), p->Type, p->IsUnreliable(), p->Direction());
            pipes.insert(std::make_pair(p->Name, c));
        }

        RR_SHARED_PTR<WireDefinition> w = boost::dynamic_pointer_cast<WireDefinition>(e);
        if (w)
        {
            RR_SHARED_PTR<OctWireClient> c =
                RR_MAKE_SHARED<OctWireClient>(w->Name, shared_from_this(), w->Type, w->Direction());
            wires.insert(std::make_pair(w->Name, c));
        }

        RR_SHARED_PTR<MemoryDefinition> m = boost::dynamic_pointer_cast<MemoryDefinition>(e);
        if (m)
        {
            if (IsTypeNumeric(m->Type->Type))
            {
                RR_SHARED_PTR<ServiceStub> self = shared_from_this();
                switch (m->Type->Type)
                {
                case DataTypes_double_t:
                    InsertArrayMemory<double>(this, m, self);
                    break;
                case DataTypes_single_t:
                    InsertArrayMemory<float>(this, m, self);
                    break;
                case DataTypes_int8_t:
                    InsertArrayMemory<int8_t>(this, m, self);
                    break;
                case DataTypes_uint8_t:
                    InsertArrayMemory<uint8_t>(this, m, self);
                    break;
                case DataTypes_int16_t:
                    InsertArrayMemory<int16_t>(this, m, self);
                    break;
                case DataTypes_uint16_t:
                    InsertArrayMemory<uint16_t>(this, m, self);
                    break;
                case DataTypes_int32_t:
                    InsertArrayMemory<int32_t>(this, m, self);
                    break;
                case DataTypes_uint32_t:
                    InsertArrayMemory<uint32_t>(this, m, self);
                    break;
                case DataTypes_int64_t:
                    InsertArrayMemory<int64_t>(this, m, self);
                    break;
                case DataTypes_uint64_t:
                    InsertArrayMemory<uint64_t>(this, m, self);
                    break;
                case DataTypes_bool_t:
                    InsertArrayMemory<rr_bool>(this, m, self);
                    break;
                case DataTypes_cdouble_t:
                    InsertArrayMemory<cdouble>(this, m, self);
                    break;
                case DataTypes_csingle_t:
                    InsertArrayMemory<cfloat>(this, m, self);
                    break;
                default:
                    throw DataTypeException("Invalid memory data type");
                }
            }
            else
            {
                RR_SHARED_PTR<ServiceEntryDefinition> entry =
                    rr_cast<ServiceEntryDefinition>(m->Type->ResolveNamedType());

                switch (entry->EntryType)
                {
                case DataTypes_pod_t: {
                    std::vector<RR_SHARED_PTR<ServiceDefinition> > other_defs;
                    size_t element_size = EstimatePodPackedElementSize(entry, other_defs, RRGetNode());
                    if (m->Type->ArrayType == DataTypes_ArrayTypes_array)
                    {
                        RR_SHARED_PTR<ArrayMemoryBase> o = RR_MAKE_SHARED<OctPodArrayMemoryClient>(
                            m->Name, shared_from_this(), element_size, m->Direction(), m->Type);
                        arraymemories.insert(std::make_pair(m->Name, o));
                    }
                    else
                    {
                        RR_SHARED_PTR<MultiDimArrayMemoryBase> o = RR_MAKE_SHARED<OctPodMultiDimArrayMemoryClient>(
                            m->Name, shared_from_this(), element_size, m->Direction(), m->Type);
                        multidimarraymemories.insert(std::make_pair(m->Name, o));
                    }
                    break;
                }
                case DataTypes_namedarray_t: {
                    std::vector<RR_SHARED_PTR<ServiceDefinition> > other_defs;
                    boost::tuple<DataTypes, size_t> array_info =
                        GetNamedArrayElementTypeAndCount(entry, other_defs, RRGetNode());
                    if (m->Type->ArrayType == DataTypes_ArrayTypes_array)
                    {
                        RR_SHARED_PTR<ArrayMemoryBase> o = RR_MAKE_SHARED<OctNamedArrayMemoryClient>(
                            m->Name, shared_from_this(), array_info, m->Direction(), m->Type);
                        arraymemories.insert(std::make_pair(m->Name, o));
                    }
                    else
                    {
                        RR_SHARED_PTR<MultiDimArrayMemoryBase> o = RR_MAKE_SHARED<OctNamedMultiDimArrayMemoryClient>(
                            m->Name, shared_from_this(), array_info, m->Direction(), m->Type);
                        multidimarraymemories.insert(std::make_pair(m->Name, o));
                    }
                    break;
                }
                default:
                    throw InvalidArgumentException("Invalid memory data type");
                }
            }
        }
    }
}

template <typename T>
static boost::shared_ptr<T> FindMember(const RR_SHARED_PTR<ServiceEntryDefinition>& t, const std::string& name)
{
    BOOST_FOREACH (boost::shared_ptr<MemberDefinition>& e, t->Members)
    {
        if (name == e->Name)
        {
            return boost::dynamic_pointer_cast<T>(e);
        }
    }
    return boost::shared_ptr<T>();
}

octave_value OctServiceStub::PropertyGet(const std::string& PropertyName)
{
    boost::shared_ptr<PropertyDefinition> pdef = FindMember<PropertyDefinition>(RR_objecttype, PropertyName);
    if (!pdef)
        throw MemberNotFoundException("Property " + PropertyName + " not found");

    RR_INTRUSIVE_PTR<MessageEntry> req = CreateMessageEntry(MessageEntryType_PropertyGetReq, PropertyName);
    RR_INTRUSIVE_PTR<MessageEntry> res = ProcessRequest(req);
    return UnpackMessageElementToOv(res->FindElement("value"), pdef->Type, shared_from_this());
}

void OctServiceStub::PropertySet(const std::string& PropertyName, const octave_value& value)
{
    boost::shared_ptr<PropertyDefinition> pdef = FindMember<PropertyDefinition>(RR_objecttype, PropertyName);
    if (!pdef)
        throw MemberNotFoundException("Property " + PropertyName + " not found");

    RR_INTRUSIVE_PTR<MessageElement> value2 = PackOvToMessageElement(value, pdef->Type, shared_from_this());
    RR_INTRUSIVE_PTR<MessageEntry> req = CreateMessageEntry(MessageEntryType_PropertySetReq, PropertyName);
    value2->ElementName = "value";
    req->AddElement(value2);
    RR_INTRUSIVE_PTR<MessageEntry> res = ProcessRequest(req);
}

octave_value OctServiceStub::FunctionCall(const std::string& FunctionName, const octave_value_list& args)
{
    boost::shared_ptr<FunctionDefinition> fdef = FindMember<FunctionDefinition>(RR_objecttype, FunctionName);
    if (!fdef)
        throw MemberNotFoundException("Function " + FunctionName + " not found");

    size_t nargs = static_cast<size_t>(args.length());

    if (!fdef->IsGenerator())
    {
        if (nargs != fdef->Parameters.size())
            throw InvalidArgumentException(FunctionName + " expects " +
                                           boost::lexical_cast<std::string>(fdef->Parameters.size()) + " arguments");

        RR_INTRUSIVE_PTR<MessageEntry> req = CreateMessageEntry(MessageEntryType_FunctionCallReq, FunctionName);

        for (size_t i = 0; i < fdef->Parameters.size(); i++)
        {
            req->elements.push_back(PackOvToMessageElement(args(static_cast<octave_idx_type>(i)),
                                                           fdef->Parameters[i], shared_from_this()));
        }

        RR_INTRUSIVE_PTR<MessageEntry> res = ProcessRequest(req);
        if (fdef->ReturnType->Type == DataTypes_void_t)
        {
            return EmptyDoubleColumn();
        }
        else
        {
            return UnpackMessageElementToOv(res->FindElement("return"), fdef->ReturnType, shared_from_this());
        }
    }
    else
    {
        RR_SHARED_PTR<TypeDefinition> return_type;
        RR_SHARED_PTR<TypeDefinition> param_type;
        std::vector<RR_SHARED_PTR<TypeDefinition> > params;
        if (!fdef->Parameters.empty() && fdef->Parameters.back()->ContainerType == DataTypes_ContainerTypes_generator)
        {
            std::copy(fdef->Parameters.begin(), --fdef->Parameters.end(), std::back_inserter(params));
            param_type = RR_MAKE_SHARED<TypeDefinition>();
            fdef->Parameters.back()->CopyTo(*param_type);
            param_type->RemoveContainers();
        }
        else
        {
            boost::range::copy(fdef->Parameters, std::back_inserter(params));
        }

        if (fdef->ReturnType->Type != DataTypes_void_t)
        {
            return_type = RR_MAKE_SHARED<TypeDefinition>();
            fdef->ReturnType->CopyTo(*return_type);
            return_type->RemoveContainers();
        }

        if (nargs != params.size())
            throw InvalidArgumentException(FunctionName + " expects " +
                                           boost::lexical_cast<std::string>(params.size()) + " arguments");

        RR_INTRUSIVE_PTR<MessageEntry> req = CreateMessageEntry(MessageEntryType_FunctionCallReq, FunctionName);

        for (size_t i = 0; i < params.size(); i++)
        {
            req->elements.push_back(
                PackOvToMessageElement(args(static_cast<octave_idx_type>(i)), params[i], shared_from_this()));
        }

        RR_INTRUSIVE_PTR<MessageEntry> res = ProcessRequest(req);

        int32_t generator_index = RRArrayToScalar(res->FindElement("index")->CastData<RRArray<int32_t> >());

        int32_t genid = 0;
        {
            boost::mutex::scoped_lock lock(generators_lock);
            RR_SHARED_PTR<OctGeneratorClient> gen = RR_MAKE_SHARED<OctGeneratorClient>(
                fdef->Name, generator_index, shared_from_this(), return_type, param_type);
            gen->generatorid = ++generators_count;
            generators.insert(std::make_pair(gen->generatorid, gen));
            genid = gen->generatorid;
        }
        // Call into the interpreter without holding generators_lock
        return CreateGeneratorClientOv(genid);
    }
}

void OctServiceStub::AsyncPropertyGet(const std::string& PropertyName, const OvPtr& handler, const OvPtr& param,
                                      uint32_t timeout)
{
    boost::shared_ptr<PropertyDefinition> pdef = FindMember<PropertyDefinition>(RR_objecttype, PropertyName);
    if (!pdef)
        throw MemberNotFoundException("Property " + PropertyName + " not found");

    RR_INTRUSIVE_PTR<MessageEntry> req = CreateMessageEntry(MessageEntryType_PropertyGetReq, PropertyName);
    AsyncProcessRequest(req,
                        boost::bind(&OctServiceStub::EndAsyncPropertyGet, rr_cast<OctServiceStub>(shared_from_this()),
                                    RR_BOOST_PLACEHOLDERS(_1), RR_BOOST_PLACEHOLDERS(_2), handler, param, pdef),
                        boost::numeric_cast<int32_t>(timeout));
}

void OctServiceStub::EndAsyncPropertyGet(const RR_INTRUSIVE_PTR<MessageEntry>& res,
                                         const RR_SHARED_PTR<RobotRaconteur::RobotRaconteurException>& err,
                                         const OvPtr& handler, const OvPtr& param,
                                         const RR_SHARED_PTR<PropertyDefinition>& pdef)
{
    RR_SHARED_PTR<OctAsyncResult> ares;

    if (err)
    {
        ares = RR_MAKE_SHARED<OctAsyncResult>(handler, param, err);
    }
    else if (res->Error != RobotRaconteur::MessageErrorType_None)
    {
        ares = RR_MAKE_SHARED<OctAsyncResult>(handler, param,
                                              RobotRaconteur::RobotRaconteurExceptionUtil::MessageEntryToException(res));
    }
    else
    {
        ares = RR_MAKE_SHARED<OctAsyncResult>(handler, param, RR_SHARED_PTR<RobotRaconteurException>(), pdef->Type,
                                              res->FindElement("value"));
    }

    boost::mutex::scoped_lock lock(async_results_lock);
    async_results.push(ares);
}

void OctServiceStub::AsyncPropertySet(const std::string& PropertyName, const octave_value& value,
                                      const OvPtr& handler, const OvPtr& param, uint32_t timeout)
{
    boost::shared_ptr<PropertyDefinition> pdef = FindMember<PropertyDefinition>(RR_objecttype, PropertyName);
    if (!pdef)
        throw MemberNotFoundException("Property " + PropertyName + " not found");

    RR_INTRUSIVE_PTR<MessageElement> value2 = PackOvToMessageElement(value, pdef->Type, shared_from_this());
    RR_INTRUSIVE_PTR<MessageEntry> req = CreateMessageEntry(MessageEntryType_PropertySetReq, PropertyName);
    value2->ElementName = "value";
    req->AddElement(value2);
    AsyncProcessRequest(req,
                        boost::bind(&OctServiceStub::EndAsyncPropertySet, rr_cast<OctServiceStub>(shared_from_this()),
                                    RR_BOOST_PLACEHOLDERS(_1), RR_BOOST_PLACEHOLDERS(_2), handler, param, pdef),
                        boost::numeric_cast<int32_t>(timeout));
}

void OctServiceStub::EndAsyncPropertySet(const RR_INTRUSIVE_PTR<MessageEntry>& res,
                                         const RR_SHARED_PTR<RobotRaconteur::RobotRaconteurException>& err,
                                         const OvPtr& handler, const OvPtr& param,
                                         const RR_SHARED_PTR<PropertyDefinition>& pdef)
{
    RR_UNUSED(pdef);
    RR_SHARED_PTR<OctAsyncResult> ares;

    if (err)
    {
        ares = RR_MAKE_SHARED<OctAsyncResult>(handler, param, err);
    }
    else if (res->Error != RobotRaconteur::MessageErrorType_None)
    {
        ares = RR_MAKE_SHARED<OctAsyncResult>(handler, param,
                                              RobotRaconteur::RobotRaconteurExceptionUtil::MessageEntryToException(res));
    }
    else
    {
        ares = RR_MAKE_SHARED<OctAsyncResult>(handler, param, RR_SHARED_PTR<RobotRaconteurException>());
    }

    boost::mutex::scoped_lock lock(async_results_lock);
    async_results.push(ares);
}

void OctServiceStub::AsyncFunctionCall(const std::string& FunctionName, const octave_value_list& args,
                                       const OvPtr& handler, const OvPtr& param, uint32_t timeout)
{
    boost::shared_ptr<FunctionDefinition> fdef = FindMember<FunctionDefinition>(RR_objecttype, FunctionName);
    if (!fdef)
        throw MemberNotFoundException("Function " + FunctionName + " not found");

    if (fdef->IsGenerator())
        throw InvalidOperationException("Not supported for generator functions");

    if (static_cast<size_t>(args.length()) != fdef->Parameters.size())
        throw InvalidArgumentException(FunctionName + " expects " +
                                       boost::lexical_cast<std::string>(fdef->Parameters.size()) + " arguments");

    RR_INTRUSIVE_PTR<MessageEntry> req = CreateMessageEntry(MessageEntryType_FunctionCallReq, FunctionName);

    for (size_t i = 0; i < fdef->Parameters.size(); i++)
    {
        req->elements.push_back(
            PackOvToMessageElement(args(static_cast<octave_idx_type>(i)), fdef->Parameters[i], shared_from_this()));
    }

    AsyncProcessRequest(req,
                        boost::bind(&OctServiceStub::EndAsyncFunctionCall, rr_cast<OctServiceStub>(shared_from_this()),
                                    RR_BOOST_PLACEHOLDERS(_1), RR_BOOST_PLACEHOLDERS(_2), handler, param, fdef),
                        boost::numeric_cast<int32_t>(timeout));
}

void OctServiceStub::EndAsyncFunctionCall(const RR_INTRUSIVE_PTR<MessageEntry>& res,
                                          const RR_SHARED_PTR<RobotRaconteur::RobotRaconteurException>& err,
                                          const OvPtr& handler, const OvPtr& param,
                                          const RR_SHARED_PTR<FunctionDefinition>& fdef)
{
    RR_SHARED_PTR<OctAsyncResult> ares;
    if (err)
    {
        ares = RR_MAKE_SHARED<OctAsyncResult>(handler, param, err);
    }
    else if (res->Error != RobotRaconteur::MessageErrorType_None)
    {
        ares = RR_MAKE_SHARED<OctAsyncResult>(handler, param,
                                              RobotRaconteur::RobotRaconteurExceptionUtil::MessageEntryToException(res));
    }
    else
    {
        ares = RR_MAKE_SHARED<OctAsyncResult>(handler, param, RR_SHARED_PTR<RobotRaconteurException>());
    }

    if (fdef->ReturnType->Type != DataTypes_void_t)
    {
        ares->return_type = fdef->ReturnType;
        if (!ares->error)
        {
            ares->return_value = res->FindElement("return");
        }
    }
    boost::mutex::scoped_lock lock(async_results_lock);
    async_results.push(ares);
}

// Requests, events and callback calls are queued until the Octave script calls ProcessRequests. Bound the
// queues so a remote peer cannot grow them without limit while Octave is busy.
static const size_t OCT_MAX_QUEUED_REQUESTS = 1024;

void OctServiceStub::DispatchEvent(const RR_INTRUSIVE_PTR<MessageEntry>& m)
{
    if (!EnableEvents)
        return;
    boost::recursive_mutex::scoped_lock lock2(events_lock);
    if (events.size() >= OCT_MAX_QUEUED_REQUESTS)
    {
        // Drop the oldest event rather than growing the queue without bound
        events.pop_front();
    }
    events.push_back(m);
}

void OctServiceStub::DispatchPipeMessage(const RR_INTRUSIVE_PTR<MessageEntry>& m)
{
    std::map<std::string, RR_SHARED_PTR<OctPipeClient> >::iterator e = pipes.find(m->MemberName.str().to_string());
    if (e == pipes.end())
        throw MemberNotFoundException("Pipe Member Not Found");
    e->second->PipePacketReceived(m);
}

void OctServiceStub::DispatchWireMessage(const RR_INTRUSIVE_PTR<MessageEntry>& m)
{
    std::map<std::string, RR_SHARED_PTR<OctWireClient> >::iterator e = wires.find(m->MemberName.str().to_string());
    if (e == wires.end())
        throw MemberNotFoundException("Wire Member Not Found");
    e->second->WirePacketReceived(m);
}

void OctServiceStub::RRClose()
{
    // May be called on any thread. OvPtr defers destruction of Octave values to the interpreter thread.
    if (stubid != 0)
    {
        try
        {
            boost::recursive_mutex::scoped_lock lock(stubs_lock);
            stubs.erase(stubid);
        }
        catch (...)
        {}

        try
        {
            boost::recursive_mutex::scoped_lock lock(eventconnections_lock);
            eventconnections.clear();
        }
        catch (...)
        {}

        try
        {
            boost::recursive_mutex::scoped_lock lock(callback_lock);
            callbacks.clear();
        }
        catch (...)
        {}
    }

    ServiceStub::RRClose();
}

std::string OctServiceStub::RRType() { return RR_objecttype->Name; }

RR_SHARED_PTR<PipeClientBase> OctServiceStub::RRGetPipeClient(boost::string_ref membername)
{
    std::map<std::string, RR_SHARED_PTR<OctPipeClient> >::iterator e = pipes.find(membername.to_string());
    if (e == pipes.end())
        throw MemberNotFoundException("Pipe Member Not Found");
    return e->second;
}

RR_SHARED_PTR<WireClientBase> OctServiceStub::RRGetWireClient(boost::string_ref membername)
{
    std::map<std::string, RR_SHARED_PTR<OctWireClient> >::iterator e = wires.find(membername.to_string());
    if (e == wires.end())
        throw MemberNotFoundException("Wire Member Not Found");
    return e->second;
}

static int32_t PipeIndexFromOv(const octave_value& ovindex)
{
    if (!ovindex.is_defined() || ovindex.numel() != 1)
        throw InvalidArgumentException("Pipe connect expects 1 argument");
    if (ovindex.is_int32_type())
    {
        return GetInt32Scalar(ovindex);
    }
    else if (ovindex.is_double_type() && !ovindex.iscomplex())
    {
        return (int32_t)ovindex.array_value()(0);
    }
    throw InvalidArgumentException("Pipe connect expects 1 int32 or double argument");
}

static octave_value ConnectPipeEndpoint(OctServiceStub* stub, const std::string& name, int32_t index)
{
    boost::shared_ptr<OctPipeEndpoint> ep = stub->pipes.at(name)->Connect(index);
    int32_t id = 0;
    {
        boost::recursive_mutex::scoped_lock lock(pipeendpoints_lock);
        do
        {
            pipeendpoints_count++;
            if (pipeendpoints_count >= std::numeric_limits<int32_t>::max())
                pipeendpoints_count = 0;
        } while (pipeendpoints.find(pipeendpoints_count) != pipeendpoints.end());
        ep->pipeendpointid = pipeendpoints_count;
        pipeendpoints.insert(std::make_pair(ep->pipeendpointid, ep));
        id = ep->pipeendpointid;
    }
    return CreatePipeEndpointOv(id);
}

octave_value OctServiceStub::subsref(const octave_value& S)
{
    if (!S.is_defined() || !S.isstruct())
        throw InvalidArgumentException("RobotRaconteurOct error");

    octave_idx_type c1 = S.numel();
    if (c1 == 0)
        throw InvalidArgumentException("RobotRaconteurOct error");

    std::string type = S_type(S, 0);

    if (type != ".")
        throw InvalidArgumentException("RobotRaconteur object expects 'dot' notation");

    if (!ovIsString(S_subs(S, 0)))
        throw InvalidArgumentException("RobotRaconteur object expects 'dot' notation");

    std::string membername = ovToString(S_subs(S, 0));

    boost::shared_ptr<MemberDefinition> memdef;

    if (boost::starts_with(membername, "async_"))
    {
        if (c1 != 2)
            throw InvalidArgumentException("async operation expects () notation");
        std::string type2 = S_type(S, 1);
        if (type2 != "()")
            throw InvalidArgumentException("Function call must use '()' notation");
        Cell cell_args = S_cell(S, 1);

        size_t c2 = static_cast<size_t>(cell_args.numel());

        if (boost::starts_with(membername, "async_get_"))
        {
            membername = boost::replace_first_copy(membername, "async_get_", "");

            if (c2 != 2 && c2 != 3)
                throw InvalidArgumentException("async_get expects 2 or 3 arguments");

            int32_t timeout = RR_TIMEOUT_INFINITE;
            if (c2 == 3)
            {
                timeout = ovToTimeoutAdjusted(cell_args(2));
            }

            if (!cell_args(0).is_function_handle())
                throw InvalidArgumentException("handler must be a function handle");

            OvPtr handler = MakeOvPtr(cell_args(0));
            OvPtr param = MakeOvPtr(cell_args(1));

            AsyncPropertyGet(membername, handler, param, timeout);

            return EmptyDoubleColumn();
        }
        else if (boost::starts_with(membername, "async_set_"))
        {
            membername = boost::replace_first_copy(membername, "async_set_", "");

            if (c2 != 3 && c2 != 4)
                throw InvalidArgumentException("async_set expects 3 or 4 arguments");

            int32_t timeout = RR_TIMEOUT_INFINITE;
            if (c2 == 4)
            {
                timeout = ovToTimeoutAdjusted(cell_args(3));
            }

            if (!cell_args(1).is_function_handle())
                throw InvalidArgumentException("handler must be a function handle");

            OvPtr handler = MakeOvPtr(cell_args(1));
            OvPtr param = MakeOvPtr(cell_args(2));

            AsyncPropertySet(membername, cell_args(0), handler, param, timeout);

            return EmptyDoubleColumn();
        }
        else
        {
            membername = boost::replace_first_copy(membername, "async_", "");

            RR_SHARED_PTR<FunctionDefinition> fdef = FindMember<FunctionDefinition>(RR_objecttype, membername);
            if (!fdef)
                throw MemberNotFoundException("Function " + membername + " not found");

            size_t pcount = fdef->Parameters.size();

            if (c2 != pcount + 2 && c2 != pcount + 3)
                throw InvalidArgumentException("async_func expects parameters plus 2 or 3 arguments");

            int32_t timeout = RR_TIMEOUT_INFINITE;
            if (c2 == pcount + 3)
            {
                timeout = ovToTimeoutAdjusted(cell_args(static_cast<octave_idx_type>(pcount + 2)));
            }

            octave_value_list params;
            for (size_t i = 0; i < pcount; i++)
            {
                params(static_cast<octave_idx_type>(i)) = cell_args(static_cast<octave_idx_type>(i));
            }

            if (!cell_args(static_cast<octave_idx_type>(pcount)).is_function_handle())
                throw InvalidArgumentException("handler must be a function handle");

            OvPtr handler = MakeOvPtr(cell_args(static_cast<octave_idx_type>(pcount)));
            OvPtr param = MakeOvPtr(cell_args(static_cast<octave_idx_type>(pcount + 1)));

            AsyncFunctionCall(membername, params, handler, param, timeout);

            return EmptyDoubleColumn();
        }
    }

    BOOST_FOREACH (boost::shared_ptr<MemberDefinition>& e, RR_objecttype->Members)
    {
        if (e->Name == membername)
        {
            memdef = e;
            break;
        }
    }

    if (c1 == 1)
    {
        if (!memdef)
            throw MemberNotFoundException("Member " + membername + " not found in object type " + RR_objecttype->Name);

        boost::shared_ptr<PropertyDefinition> pdef = boost::dynamic_pointer_cast<PropertyDefinition>(memdef);
        boost::shared_ptr<MemoryDefinition> mdef = boost::dynamic_pointer_cast<MemoryDefinition>(memdef);
        if (!pdef && !mdef)
            throw MemberNotFoundException("Member " + membername + " is not a property or memory");

        if (pdef)
        {
            return PropertyGet(membername);
        }

        if (mdef)
        {
            octave_value_list rhs;
            rhs(0) = CreateInt32Scalar(RR_OCT_STUB);
            rhs(1) = CreateInt32Scalar(stubid);
            rhs(2) = octave_value(mdef->Name);
            return OvCallConstructor("RobotRaconteurMemoryClient", rhs);
        }
    }

    if (c1 == 2)
    {
        boost::shared_ptr<FunctionDefinition> fdef = boost::dynamic_pointer_cast<FunctionDefinition>(memdef);
        if (fdef)
        {
            std::string type2 = S_type(S, 1);
            if (type2 != "()")
                throw InvalidArgumentException("Function call must use '()' notation");
            Cell cell_args = S_cell(S, 1);
            octave_value_list args;
            for (octave_idx_type i = 0; i < cell_args.numel(); i++)
            {
                args(i) = cell_args(i);
            }

            return FunctionCall(membername, args);
        }

        boost::shared_ptr<MemberDefinition> memdef2;

        BOOST_FOREACH (boost::shared_ptr<MemberDefinition>& e, RR_objecttype->Members)
        {
            if ("get_" + (e)->Name == membername)
            {
                memdef2 = e;
                break;
            }
        }

        boost::shared_ptr<ObjRefDefinition> odef = boost::dynamic_pointer_cast<ObjRefDefinition>(memdef2);
        if (odef)
        {
            std::string type2 = S_type(S, 1);
            if (type2 != "()")
                throw InvalidArgumentException("Function call must use '()' notation");
            Cell cell_args = S_cell(S, 1);
            size_t argc = static_cast<size_t>(cell_args.numel());

            boost::shared_ptr<OctServiceStub> ostub;

            if (odef->ArrayType == DataTypes_ArrayTypes_none && odef->ContainerType == DataTypes_ContainerTypes_none)
            {
                if (argc != 0)
                    throw InvalidArgumentException("ObjRef " + odef->Name + " is not indexed");
                ostub = rr_cast<OctServiceStub>(FindObjRef(odef->Name));
            }
            else if (odef->ArrayType == DataTypes_ArrayTypes_array ||
                     odef->ContainerType == DataTypes_ContainerTypes_map_int32)
            {
                if (argc != 1)
                    throw InvalidArgumentException("ObjRef " + odef->Name + " is indexed by int32");
                octave_value index = cell_args(0);
                if (!(index.is_double_type() && !index.iscomplex()) && !index.is_int32_type())
                    throw InvalidArgumentException("ObjRef " + odef->Name + " is indexed by int32");
                if (index.numel() != 1)
                    throw InvalidArgumentException("ObjRef " + odef->Name + " is indexed by scalar int32");
                int32_t iindex = 0;
                if (index.is_double_type())
                {
                    iindex = boost::numeric_cast<int32_t>(index.array_value()(0));
                }
                else
                {
                    iindex = GetInt32Scalar(index);
                }

                ostub = rr_cast<OctServiceStub>(FindObjRef(odef->Name, boost::lexical_cast<std::string>(iindex)));
            }
            else if (odef->ContainerType == DataTypes_ContainerTypes_map_string)
            {
                if (argc != 1)
                    throw InvalidArgumentException("ObjRef " + odef->Name + " is indexed by string");
                octave_value index = cell_args(0);
                if (!ovIsString(index))
                    throw InvalidArgumentException("ObjRef " + odef->Name + " is indexed by string");

                std::string iindex = ovToString(index);

                ostub = rr_cast<OctServiceStub>(FindObjRef(odef->Name, iindex));
            }
            else
                throw InvalidArgumentException("Invalid objref indexer");

            if (!ostub)
                throw InvalidArgumentException("Could not get objref");

            boost::recursive_mutex::scoped_lock lock(stubs_lock);
            // FindObjRef returns the same stub for the same path. Reuse its id and Octave object
            // instead of inserting the stub into stubs again under a new id
            if (ostub->stubptr && ostub->stubid != 0)
            {
                std::map<int32_t, boost::shared_ptr<OctServiceStub> >::iterator e_stub = stubs.find(ostub->stubid);
                if (e_stub != stubs.end() && e_stub->second == ostub)
                    return *ostub->stubptr;
            }
            do
            {
                stubcount++;
                if (stubcount >= std::numeric_limits<int32_t>::max())
                    stubcount = 0;
            } while (stubs.find(stubcount) != stubs.end());

            int new_stubid = stubcount;
            ostub->stubid = new_stubid;
            octave_value ovstub = OctaveObjectFromOctStub(ostub);
            stubs.insert(std::make_pair(new_stubid, ostub));

            return ovstub;
        }

        boost::shared_ptr<MemberDefinition> memdef3;

        BOOST_FOREACH (boost::shared_ptr<MemberDefinition>& e, RR_objecttype->Members)
        {
            if ("connect_" + (e)->Name == membername)
            {
                memdef3 = e;
                break;
            }
        }

        boost::shared_ptr<PipeDefinition> ppdef = boost::dynamic_pointer_cast<PipeDefinition>(memdef3);
        if (ppdef)
        {
            std::string type2 = S_type(S, 1);
            if (type2 != "()")
                throw InvalidArgumentException("Function call must use '()' notation");
            Cell cell_args = S_cell(S, 1);
            if (cell_args.numel() != 1)
                throw InvalidArgumentException("Pipe connect expects 1 argument");
            int32_t index = PipeIndexFromOv(cell_args(0));
            return ConnectPipeEndpoint(this, ppdef->Name, index);
        }

        throw MemberNotFoundException("Member " + membername + " is not a function or objref");
    }

    if (c1 == 3)
    {
        boost::shared_ptr<PipeDefinition> ppdef = boost::dynamic_pointer_cast<PipeDefinition>(memdef);
        boost::shared_ptr<WireDefinition> wdef = boost::dynamic_pointer_cast<WireDefinition>(memdef);
        if (ppdef)
        {
            std::string type2 = S_type(S, 1);
            if (type2 != ".")
                throw InvalidArgumentException("Pipe function must use '.' notation twice");

            std::string sfuncname = ovToString(S_subs(S, 1));
            if (sfuncname != "Connect")
                throw InvalidArgumentException("Unknown pipe function " + sfuncname);

            std::string type3 = S_type(S, 2);
            if (type3 != "()")
                throw InvalidArgumentException("Pipe function must use '()' notation");
            Cell cell_args = S_cell(S, 2);
            if (cell_args.numel() != 1)
                throw InvalidArgumentException("Pipe connect expects one argument");
            int32_t index = PipeIndexFromOv(cell_args(0));
            return ConnectPipeEndpoint(this, ppdef->Name, index);
        }

        if (wdef)
        {
            std::string type2 = S_type(S, 1);
            if (type2 != ".")
                throw InvalidArgumentException("Wire function must use '.' notation twice");

            std::string sfuncname = ovToString(S_subs(S, 1));

            std::string type3 = S_type(S, 2);
            if (type3 != "()")
                throw InvalidArgumentException("Wire function must use '()' notation");
            Cell cell_args = S_cell(S, 2);
            size_t argc = static_cast<size_t>(cell_args.numel());

            if (sfuncname == "Connect")
            {
                if (argc != 0)
                    throw InvalidArgumentException("Wire connect expects zero arguments");

                boost::shared_ptr<OctWireConnection> ep = wires.at(wdef->Name)->Connect();
                int32_t id = 0;
                {
                    boost::recursive_mutex::scoped_lock lock(wireconnections_lock);
                    do
                    {
                        wireconnections_count++;
                        if (wireconnections_count >= std::numeric_limits<int32_t>::max())
                            wireconnections_count = 0;
                    } while (wireconnections.find(wireconnections_count) != wireconnections.end());
                    ep->wireconnectionid = wireconnections_count;
                    wireconnections.insert(std::make_pair(ep->wireconnectionid, ep));
                    id = ep->wireconnectionid;
                }
                return CreateWireConnectionOv(id);
            }

            if (sfuncname == "PeekInValue")
            {
                if (argc != 0)
                    throw InvalidArgumentException("Wire PeekInValue expects zero arguments");
                return wires.at(wdef->Name)->PeekInValue();
            }

            if (sfuncname == "PeekOutValue")
            {
                if (argc != 0)
                    throw InvalidArgumentException("Wire PeekOutValue expects zero arguments");
                return wires.at(wdef->Name)->PeekOutValue();
            }

            if (sfuncname == "PokeOutValue")
            {
                if (argc != 1)
                    throw InvalidArgumentException("Wire PokeOutValue expects one argument");
                wires.at(wdef->Name)->PokeOutValue(cell_args(0));
                return EmptyDoubleColumn();
            }

            throw InvalidArgumentException("Unknown wire function " + sfuncname);
        }

        throw MemberNotFoundException("Member " + membername + " is not a pipe or wire");
    }

    throw InvalidArgumentException("RobotRaconteur object expects 'dot' notation");
}

void OctServiceStub::subsasgn(const octave_value& S, const octave_value& value)
{
    if (!S.is_defined() || !S.isstruct())
        throw InvalidArgumentException("RobotRaconteurOct error");

    octave_idx_type c1 = S.numel();
    if (c1 == 0)
        throw InvalidArgumentException("RobotRaconteurOct error");

    std::string type = S_type(S, 0);

    if (type != ".")
        throw InvalidArgumentException("RobotRaconteur object expects 'dot' notation");

    if (!ovIsString(S_subs(S, 0)))
        throw InvalidArgumentException("RobotRaconteur object expects 'dot' notation");

    std::string membername = ovToString(S_subs(S, 0));

    boost::shared_ptr<MemberDefinition> memdef;

    BOOST_FOREACH (boost::shared_ptr<MemberDefinition>& e, RR_objecttype->Members)
    {
        if ((e)->Name == membername)
        {
            memdef = e;
            break;
        }
    }

    if (!memdef)
        throw MemberNotFoundException("RobotRaconteur member " + membername + " not found in object type " +
                                      RR_objecttype->Name);

    if (c1 == 1)
    {
        boost::shared_ptr<PropertyDefinition> pdef = boost::dynamic_pointer_cast<PropertyDefinition>(memdef);
        boost::shared_ptr<CallbackDefinition> cdef = boost::dynamic_pointer_cast<CallbackDefinition>(memdef);
        if (!pdef && !cdef)
            throw MemberNotFoundException("Member " + membername + " is not a property or callback");
        if (pdef)
        {
            PropertySet(membername, value);
            return;
        }
        if (cdef)
        {
            bool is_empty = value.is_defined() && !value.is_function_handle() && value.isempty();
            if (!is_empty && !value.is_function_handle())
                throw InvalidArgumentException("Supplied value is not a function handle");
            boost::recursive_mutex::scoped_lock lock(callback_lock);

            callbacks.erase(cdef->Name);

            if (!is_empty)
            {
                callbacks.insert(std::make_pair(cdef->Name, MakeOvPtr(value)));
            }
            return;
        }
        return;
    }

    throw InvalidArgumentException("RobotRaconteur object expects 'dot' notation");
}

RR_INTRUSIVE_PTR<MessageEntry> OctServiceStub::CallbackCall(const RR_INTRUSIVE_PTR<MessageEntry>& m)
{
    // Runs on an RR thread. Queue the request for the interpreter thread and wait.
    boost::shared_ptr<OctCallbackCall> req = boost::make_shared<OctCallbackCall>(m);

    {
        boost::recursive_mutex::scoped_lock lock(callback_lock);
        std::map<std::string, OvPtr>::iterator e1 = callbacks.find(m->MemberName.str().to_string());
        if (e1 == callbacks.end() || !e1->second)
        {
            throw InvalidOperationException("Octave callback function not set");
        }

        if (callback_requests.size() >= OCT_MAX_QUEUED_REQUESTS)
            throw OperationFailedException("Octave callback request queue full");
        callback_requests.push_back(req);
    }
    req->ev.WaitOne(10000);

    boost::recursive_mutex::scoped_lock lock(callback_lock);
    if (!req->response)
    {
        // Do not run a callback call that already timed out later
        std::deque<boost::shared_ptr<OctCallbackCall> >::iterator e2 =
            std::find(callback_requests.begin(), callback_requests.end(), req);
        if (e2 != callback_requests.end())
            callback_requests.erase(e2);
        throw OperationFailedException("Callback was not called");
    }

    return req->response;
}

void OctServiceStub::OctProcessRequests()
{
    // Events
    {
        std::deque<RR_INTRUSIVE_PTR<MessageEntry> > events1;
        {
            boost::recursive_mutex::scoped_lock lock2(events_lock);
            events1.swap(this->events);
        }

        while (!events1.empty())
        {
            RR_INTRUSIVE_PTR<MessageEntry> e = events1.front();
            events1.pop_front();
            try
            {
                boost::shared_ptr<EventDefinition> eventdef =
                    FindMember<EventDefinition>(RR_objecttype, e->MemberName.str().to_string());
                if (eventdef)
                {
                    octave_value_list args;
                    octave_idx_type argi = 1;
                    BOOST_FOREACH (boost::shared_ptr<TypeDefinition>& ee, eventdef->Parameters)
                    {
                        RR_INTRUSIVE_PTR<MessageElement> arg = e->FindElement(ee->Name);
                        args(argi++) = UnpackMessageElementToOv(arg, ee, shared_from_this());
                    }

                    std::map<int32_t, boost::shared_ptr<OctEventConnection> > eventconnections1;
                    {
                        boost::recursive_mutex::scoped_lock lock(eventconnections_lock);
                        eventconnections1 = this->eventconnections;
                    }
                    for (std::map<int32_t, boost::shared_ptr<OctEventConnection> >::iterator ee =
                             eventconnections1.begin();
                         ee != eventconnections1.end(); ++ee)
                    {
                        if (ee->second->membername != eventdef->Name)
                            continue;
                        // feval(handle, args...)
                        octave_value_list args2 = args;
                        args2(0) = *ee->second->functionhandle;
                        octave_value_list out;
                        std::string err_id;
                        std::string err_msg;
                        if (!OvTrapFeval("feval", args2, 0, out, err_id, err_msg))
                        {
                            OvWarning(err_id, err_msg);
                        }
                    }
                }
            }
            catch (std::exception& err)
            {
                OvWarning("", std::string("Warning: error dispatching event: ") + std::string(err.what()));
            }
        }
    }

    // Callbacks
    {
        std::deque<boost::shared_ptr<OctCallbackCall> > callback_requests1;
        {
            boost::recursive_mutex::scoped_lock lock3(callback_lock);
            callback_requests1.swap(this->callback_requests);
        }
        while (!callback_requests1.empty())
        {
            boost::shared_ptr<OctCallbackCall> e = callback_requests1.front();
            callback_requests1.pop_front();
            RR_INTRUSIVE_PTR<MessageEntry> ret =
                CreateMessageEntry(MessageEntryType_CallbackCallRet, e->request->MemberName);
            ret->RequestID = e->request->RequestID;
            ret->ServicePath = e->request->ServicePath;
            try
            {
                boost::shared_ptr<CallbackDefinition> calldef =
                    FindMember<CallbackDefinition>(RR_objecttype, e->request->MemberName.str().to_string());
                if (!calldef)
                    throw MemberNotFoundException("Invalid member name");

                octave_value_list args;
                octave_idx_type argi = 1;
                BOOST_FOREACH (boost::shared_ptr<TypeDefinition>& ee, calldef->Parameters)
                {
                    RR_INTRUSIVE_PTR<MessageElement> arg = e->request->FindElement(ee->Name);
                    args(argi++) = UnpackMessageElementToOv(arg, ee, shared_from_this());
                }

                OvPtr callbackfunc;
                {
                    boost::recursive_mutex::scoped_lock lock3(callback_lock);
                    std::map<std::string, OvPtr>::iterator e1 =
                        callbacks.find(e->request->MemberName.str().to_string());
                    if (e1 != callbacks.end())
                        callbackfunc = e1->second;
                }
                if (!callbackfunc)
                    throw InvalidOperationException("Octave callback function not set");

                args(0) = *callbackfunc;

                int nout = calldef->ReturnType->Type == DataTypes_void_t ? 0 : 1;
                octave_value_list out;
                std::string err_id;
                std::string err_msg;
                if (!OvTrapFeval("feval", args, nout, out, err_id, err_msg))
                {
                    OvWarning(err_id, err_msg);
                    throw OperationFailedException(err_msg);
                }

                if (nout == 0)
                {
                    ret->AddElement("return", ScalarToRRArray<int32_t>(0));
                }
                else
                {
                    if (out.length() < 1 || !out(0).is_defined())
                        throw OperationFailedException("Octave callback did not return a value");
                    RR_INTRUSIVE_PTR<MessageElement> mret =
                        PackOvToMessageElement(out(0), calldef->ReturnType, shared_from_this());
                    mret->ElementName = "return";
                    ret->AddElement(mret);
                }
            }
            catch (std::exception& err)
            {
                OvWarning("", std::string("Warning: error in callback: ") + std::string(err.what()));
                RobotRaconteurExceptionUtil::ExceptionToMessageEntry(err, ret);
            }

            {
                boost::recursive_mutex::scoped_lock lock3(callback_lock);
                e->response = ret;
            }
            e->ev.Set();
        }
    }

    // Async results
    {
        std::queue<RR_SHARED_PTR<OctAsyncResult> > async_results1;
        {
            boost::mutex::scoped_lock lock5(async_results_lock);
            async_results1.swap(this->async_results);
        }
        while (!async_results1.empty())
        {
            RR_SHARED_PTR<OctAsyncResult> e = async_results1.front();
            async_results1.pop();
            try
            {
                octave_value_list plhs;
                plhs(0) = *e->handler;
                plhs(1) = *e->param;

                bool unpack_failed = false;
                if (e->return_type)
                {
                    if (e->return_value)
                    {
                        try
                        {
                            plhs(2) = UnpackMessageElementToOv(e->return_value, e->return_type, shared_from_this());
                        }
                        catch (std::exception& err)
                        {
                            plhs(2) = EmptyDoubleRow();
                            plhs(3) = octave_value(std::string(typeid(err).name()) + " " + std::string(err.what()));
                            unpack_failed = true;
                        }
                    }
                    else
                    {
                        plhs(2) = EmptyDoubleRow();
                    }
                }

                if (!unpack_failed)
                {
                    if (e->error)
                    {
                        plhs(plhs.length()) = octave_value(e->error->ToString());
                    }
                    else
                    {
                        plhs(plhs.length()) = EmptyDoubleRow();
                    }
                }

                octave_value_list out;
                std::string err_id;
                std::string err_msg;
                if (!OvTrapFeval("feval", plhs, 0, out, err_id, err_msg))
                {
                    OvWarning(err_id, err_msg);
                }
            }
            catch (std::exception& err)
            {
                OvWarning("", std::string("Warning: error in async handler: ") + std::string(err.what()));
            }
        }
    }
}

octave_value OctServiceStub::addlistener(const octave_value& name, const octave_value& functionhandle)
{
    std::string sname = ovToString(name);

    boost::shared_ptr<EventDefinition> eventdef = FindMember<EventDefinition>(RR_objecttype, sname);
    if (!eventdef)
    {
        throw InvalidArgumentException("Unknown event name");
    }

    if (!functionhandle.is_function_handle())
        throw InvalidArgumentException("Event listener must be a function handle");

    int32_t id = 0;
    {
        boost::recursive_mutex::scoped_lock lock(eventconnections_lock);
        eventconnections_count++;
        id = eventconnections_count;
        eventconnections.insert(
            std::make_pair(id, boost::make_shared<OctEventConnection>(sname, id, MakeOvPtr(functionhandle))));
    }

    octave_value_list rhs;
    rhs(0) = CreateInt32Scalar(RR_OCT_STUB);
    rhs(1) = CreateInt32Scalar(stubid);
    rhs(2) = CreateInt32Scalar(id);
    return OvCallConstructor("RobotRaconteurEventListener", rhs);
}

void OctServiceStub::deletelistener(const octave_value& eventid)
{
    int32_t ieventid = GetInt32Scalar(eventid);
    boost::recursive_mutex::scoped_lock lock(eventconnections_lock);
    if (eventconnections.find(ieventid) != eventconnections.end())
    {
        eventconnections.erase(ieventid);
    }
    else
    {
        throw InvalidOperationException("Listener not connected");
    }
}

// ---------------------------------------------------------------------------------------------
// Memories
// ---------------------------------------------------------------------------------------------

static void convert_indices(const octave_value& ind, int64_t& start, int64_t& count)
{
    if (!ind.is_defined() || !(ind.isnumeric() || ind.islogical()) || ind.iscomplex())
        throw InvalidArgumentException("Invalid memory read/write request");

    int64NDArray ind2 = ind.int64_array_value();

    octave_idx_type ninds = ind2.numel();
    if (ninds == 0)
        throw InvalidArgumentException("Invalid memory read/write request");

    const octave_int64* pind = ind2.data();
    if (ninds == 1)
    {
        start = pind[0].value() - 1;
        count = 1;
        if (start < 0)
            throw InvalidArgumentException("Invalid memory read/write request");
        return;
    }

    for (octave_idx_type i = 0; i < (ninds - 1); i++)
    {
        if ((pind[i + 1].value() - pind[i].value()) != 1)
            throw InvalidArgumentException("Invalid memory read/write request");
    }

    int64_t i1 = pind[0].value();
    int64_t i2 = pind[ninds - 1].value();

    start = i1 - 1;
    count = i2 - i1 + 1;

    if (start < 0)
        throw InvalidArgumentException("Invalid memory read/write request");
    if (count < 0)
        throw InvalidArgumentException("Invalid memory read/write request");
}

// Repeat a scalar numeric value to fill an array of the given dimensions
static octave_value BroadcastScalar(const octave_value& data, const std::vector<size_t>& dims)
{
    RR_INTRUSIVE_PTR<RRBaseArray> a = GetRRArrayFromOv(data);
    if (a->size() != 1)
        throw InvalidArgumentException("Expected scalar");
    size_t n = 1;
    BOOST_FOREACH (size_t d, dims)
        n *= d;
    RR_INTRUSIVE_PTR<RRBaseArray> b = AllocateRRArrayByType(a->GetTypeID(), n);
    size_t s = a->ElementSize();
    uint8_t* dest = static_cast<uint8_t*>(b->void_ptr());
    const uint8_t* orig = static_cast<const uint8_t*>(a->void_ptr());
    for (size_t i = 0; i < n; i++)
    {
        memcpy(dest + (i * s), orig, s);
    }
    return GetOvFromRRArray(b, dims);
}

static octave_value SizeRow(const std::vector<double>& v)
{
    NDArray out(dim_vector(1, static_cast<octave_idx_type>(v.size())));
    for (size_t i = 0; i < v.size(); i++)
        out(static_cast<octave_idx_type>(i)) = v[i];
    return octave_value(out);
}

octave_value OctServiceStub::MemoryOp(const octave_value& member, const octave_value& command,
                                      const octave_value& S, const octave_value& data)
{
    std::string smember = ovToString(member);
    std::string scommand = ovToString(command);

    if (arraymemories.count(smember) != 0)
    {
        boost::shared_ptr<ArrayMemoryBase> mem = arraymemories.at(smember);

        if (scommand == "numel")
        {
            uint64_t len = mem->Length();
            return CreateDoubleScalar((double)len);
        }

        if (scommand == "size")
        {
            uint64_t len = mem->Length();
            std::vector<double> s;
            s.push_back((double)len);
            s.push_back(1);
            return SizeRow(s);
        }

        int64_t start = -1;
        int64_t count = -1;
        if (scommand == "read" || scommand == "write")
        {
            if (!S.is_defined())
                throw InvalidArgumentException("Invalid memory read/write request");

            if (OvNumel(S) != 1)
                throw InvalidArgumentException("Invalid memory read/write request");
            std::string type = S_type(S, 0);
            if (type != "()")
                throw InvalidArgumentException("Invalid memory read/write request");
            Cell subs = S_cell(S, 0);
            octave_idx_type narg = subs.numel();

            if (narg == 0)
            {
                count = -1;
                start = -1;
            }
            else if (narg == 1)
            {
                octave_value arg = subs(0);
                if (ovIsString(arg))
                {
                    std::string strarg = ovToString(arg);
                    if (strarg != ":")
                        throw InvalidArgumentException("Invalid memory read/write request");
                    count = -1;
                    start = -1;
                }
                else
                {
                    if (!(arg.isnumeric() || arg.islogical()))
                        throw InvalidArgumentException("Invalid memory read/write request");
                    convert_indices(arg, start, count);
                }
            }
            else
            {
                RR_SHARED_PTR<OctNamedArrayMemoryClient> named_mem =
                    RR_DYNAMIC_POINTER_CAST<OctNamedArrayMemoryClient>(mem);
                if (narg == 2 && named_mem)
                {
                    octave_value arg1 = subs(0);
                    if (!(ovIsString(arg1) && ovToString(arg1) == ":"))
                        throw InvalidArgumentException("Invalid memory read/write request for named array");

                    octave_value arg = subs(1);
                    if (ovIsString(arg))
                    {
                        std::string strarg = ovToString(arg);
                        if (strarg != ":")
                            throw InvalidArgumentException("Invalid memory read/write request");
                        count = -1;
                        start = -1;
                    }
                    else
                    {
                        if (!(arg.isnumeric() || arg.islogical()))
                            throw InvalidArgumentException("Invalid memory read/write request");
                        convert_indices(arg, start, count);
                    }

                    if (scommand == "read")
                    {
                        if (start < 0)
                            start = 0;
                        if (count < 0)
                            count = boost::numeric_cast<int64_t>(mem->Length());
                        return named_mem->Read(start, 0, count);
                    }

                    if (scommand == "write")
                    {
                        if (!data.is_defined())
                            throw InvalidArgumentException("Invalid memory read/write request");
                        if (start < 0)
                            start = 0;
                        if (count < 0)
                            count = boost::numeric_cast<int64_t>(data.numel());
                        if (data.columns() < count)
                            throw OutOfRangeException("Invalid indices");
                        named_mem->Write(start, data, 0, count);
                        return EmptyDoubleRow();
                    }
                    throw InvalidArgumentException("Unknown memory command");
                }

                throw OutOfRangeException("Index exceeds matrix dimensions");
            }

            if (scommand == "read")
            {
                if (start < 0)
                    start = 0;
                if (count < 0)
                    count = boost::numeric_cast<int64_t>(mem->Length());

                RR_SHARED_PTR<OctPodArrayMemoryClient> pod_mem = RR_DYNAMIC_POINTER_CAST<OctPodArrayMemoryClient>(mem);
                if (pod_mem)
                {
                    return pod_mem->Read(start, 0, count);
                }

                return OctArrayMemoryClientUtil::Read(mem, start, count);
            }

            if (scommand == "write")
            {
                if (!data.is_defined())
                    throw InvalidArgumentException("Invalid memory read/write request");
                if (start < 0)
                    start = 0;
                if (count < 0)
                    count = boost::numeric_cast<int64_t>(data.numel());
                RR_SHARED_PTR<OctPodArrayMemoryClient> pod_mem = RR_DYNAMIC_POINTER_CAST<OctPodArrayMemoryClient>(mem);
                if (pod_mem)
                {
                    if (data.numel() < count)
                        throw OutOfRangeException("Invalid indices");
                    pod_mem->Write(start, data, 0, count);
                    return EmptyDoubleRow();
                }
                if (!(data.isnumeric() || data.islogical()))
                    throw InvalidArgumentException("Invalid type for memory write");
                if (count != data.numel() && data.numel() == 1)
                {
                    std::vector<size_t> d2;
                    d2.push_back(boost::numeric_cast<size_t>(count));
                    d2.push_back(1);
                    octave_value data2 = BroadcastScalar(data, d2);
                    OctArrayMemoryClientUtil::Write(mem, start, data2, 0, count);
                }
                else
                {
                    OctArrayMemoryClientUtil::Write(mem, start, data, 0, count);
                }
                return EmptyDoubleRow();
            }
        }

        throw InvalidArgumentException("Unknown memory command");
    }

    std::map<std::string, RR_SHARED_PTR<MultiDimArrayMemoryBase> >::iterator e1 = multidimarraymemories.find(smember);
    if (e1 != multidimarraymemories.end())
    {
        boost::shared_ptr<MultiDimArrayMemoryBase> mem = e1->second;

        if (scommand == "numel")
        {
            std::vector<uint64_t> size = mem->Dimensions();
            uint64_t numel = 1;
            for (size_t i = 0; i < size.size(); i++)
            {
                numel *= size[i];
            }
            return CreateDoubleScalar((double)numel);
        }

        if (scommand == "ndims")
        {
            uint64_t ndims = mem->DimCount();
            return CreateDoubleScalar((double)ndims);
        }

        if (scommand == "size")
        {
            std::vector<uint64_t> size = mem->Dimensions();
            std::vector<double> s;
            if (size.size() == 1)
            {
                s.push_back((double)size[0]);
                s.push_back(1);
            }
            else
            {
                for (size_t i = 0; i < size.size(); i++)
                    s.push_back((double)size[i]);
            }
            return SizeRow(s);
        }

        std::vector<uint64_t> start;
        std::vector<uint64_t> count;
        if (scommand == "read" || scommand == "write")
        {
            if (!S.is_defined())
                throw InvalidArgumentException("Invalid memory read/write request");

            if (OvNumel(S) != 1)
                throw InvalidArgumentException("Invalid memory read/write request");
            std::string type = S_type(S, 0);
            if (type != "()")
                throw InvalidArgumentException("Invalid memory read/write request");
            Cell subs = S_cell(S, 0);
            octave_idx_type narg = subs.numel();

            RR_SHARED_PTR<OctNamedMultiDimArrayMemoryClient> named_mem =
                RR_DYNAMIC_POINTER_CAST<OctNamedMultiDimArrayMemoryClient>(mem);
            if (named_mem)
            {
                if (narg < 1)
                    throw InvalidArgumentException("Invalid memory read/write request");
                octave_value arg = subs(0);
                if (!ovIsString(arg))
                    throw InvalidArgumentException("Invalid memory read/write request");

                std::string strarg = ovToString(arg);
                if (strarg != ":")
                    throw InvalidArgumentException("Invalid memory namedarray read/write request");

                if (narg == 1)
                {
                    count.clear();
                    start.clear();
                }
                else
                {
                    octave_value arg2 = subs(1);
                    if (ovIsString(arg2))
                    {
                        std::string strarg2 = ovToString(arg2);
                        if (strarg2 != ":")
                            throw InvalidArgumentException("Invalid memory namedarray read/write request");
                        if (narg != 2)
                            throw InvalidArgumentException("Invalid memory namedarray read/write request");
                        count.clear();
                        start.clear();
                    }
                    else
                    {
                        for (octave_idx_type i = 1; i < narg; i++)
                        {
                            arg = subs(i);
                            if (!(arg.isnumeric() || arg.islogical()))
                                throw InvalidArgumentException("Invalid memory read/write request");
                            int64_t start1 = 0;
                            int64_t count1 = 0;
                            convert_indices(arg, start1, count1);
                            start.push_back(start1);
                            count.push_back(count1);
                        }
                    }
                }
            }
            else
            {
                if (narg == 0)
                {
                    count.clear();
                    start.clear();
                }
                else
                {
                    octave_value arg = subs(0);
                    if (ovIsString(arg))
                    {
                        std::string strarg = ovToString(arg);
                        if (strarg != ":")
                            throw InvalidArgumentException("Invalid memory read/write request");
                        if (narg != 1)
                            throw InvalidArgumentException("Invalid memory read/write request");
                        count.clear();
                        start.clear();
                    }
                    else
                    {
                        for (octave_idx_type i = 0; i < narg; i++)
                        {
                            arg = subs(i);
                            if (!(arg.isnumeric() || arg.islogical()))
                                throw InvalidArgumentException("Invalid memory read/write request");
                            int64_t start1 = 0;
                            int64_t count1 = 0;
                            convert_indices(arg, start1, count1);
                            start.push_back(start1);
                            count.push_back(count1);
                        }
                    }
                }
            }

            if (scommand == "read")
            {
                if (count.empty())
                    count = mem->Dimensions();
                if (start.empty())
                    for (size_t i = 0; i < count.size(); i++)
                        start.push_back(0);

                RR_SHARED_PTR<OctPodMultiDimArrayMemoryClient> pod_mem =
                    RR_DYNAMIC_POINTER_CAST<OctPodMultiDimArrayMemoryClient>(mem);
                if (pod_mem)
                {
                    return pod_mem->Read(start, std::vector<uint64_t>(count.size()), count);
                }

                if (named_mem)
                {
                    return named_mem->Read(start, std::vector<uint64_t>(count.size()), count);
                }

                return OctMultiDimArrayMemoryClientUtil::Read(mem, start, count);
            }

            if (scommand == "write")
            {
                if (!data.is_defined())
                    throw InvalidArgumentException("Invalid memory read/write request");

                if (count.empty())
                {
                    if (data.numel() == 1)
                    {
                        count = mem->Dimensions();
                    }
                    else
                    {
                        std::vector<size_t> ddims = OvGetDims(data);
                        for (size_t i = 0; i < ddims.size(); i++)
                        {
                            if (!(i == 0 && named_mem))
                            {
                                count.push_back(ddims[i]);
                            }
                        }
                    }
                }

                uint64_t numcount = 1;
                for (size_t i = 0; i < count.size(); i++)
                    numcount *= count[i];

                if (start.empty())
                    for (size_t i = 0; i < count.size(); i++)
                        start.push_back(0);
                std::vector<uint64_t> bufferpos(count.size(), 0);

                RR_SHARED_PTR<OctPodMultiDimArrayMemoryClient> pod_mem =
                    RR_DYNAMIC_POINTER_CAST<OctPodMultiDimArrayMemoryClient>(mem);
                if (pod_mem)
                {
                    pod_mem->Write(start, data, std::vector<uint64_t>(count.size()), count);
                    return EmptyDoubleRow();
                }

                if (named_mem)
                {
                    named_mem->Write(start, data, std::vector<uint64_t>(count.size()), count);
                    return EmptyDoubleRow();
                }

                if (!(data.isnumeric() || data.islogical()))
                    throw InvalidArgumentException("Invalid type for memory write");

                if (numcount != static_cast<uint64_t>(data.numel()) && data.numel() == 1)
                {
                    std::vector<size_t> count2;
                    for (size_t i = 0; i < count.size(); i++)
                        count2.push_back((size_t)count[i]);
                    octave_value data2 = BroadcastScalar(data, count2);
                    OctMultiDimArrayMemoryClientUtil::Write(mem, start, data2, bufferpos, count);
                }
                else
                {
                    OctMultiDimArrayMemoryClientUtil::Write(mem, start, data, bufferpos, count);
                }
                return EmptyDoubleRow();
            }
        }

        throw InvalidArgumentException("Unknown memory command");
    }

    throw MemberNotFoundException("Memory " + smember + " not found");
}

void OctServiceStub::LockOp(const octave_value& command)
{
    std::string scommand = ovToString(command);

    if (scommand == "RequestUserLock")
    {
        RobotRaconteurNode::s()->RequestObjectLock(shared_from_this(), RobotRaconteurObjectLockFlags_USER_LOCK);
        return;
    }

    if (scommand == "ReleaseUserLock")
    {
        RobotRaconteurNode::s()->ReleaseObjectLock(shared_from_this());
        return;
    }

    if (scommand == "RequestClientLock")
    {
        RobotRaconteurNode::s()->RequestObjectLock(shared_from_this(), RobotRaconteurObjectLockFlags_CLIENT_LOCK);
        return;
    }

    if (scommand == "ReleaseClientLock")
    {
        RobotRaconteurNode::s()->ReleaseObjectLock(shared_from_this());
        return;
    }

    if (scommand == "MonitorEnter")
    {
        RobotRaconteurNode::s()->MonitorEnter(shared_from_this());
        return;
    }

    if (scommand == "MonitorExit")
    {
        RobotRaconteurNode::s()->MonitorExit(shared_from_this());
        return;
    }

    throw InvalidArgumentException("Unknown LockOp command");
}

// ---------------------------------------------------------------------------------------------
// Connect
// ---------------------------------------------------------------------------------------------

octave_value ConnectClient(const octave_value& url, const octave_value& username, const octave_value& credentials)
{
    std::string susername;
    RR_INTRUSIVE_PTR<RRMap<std::string, RRValue> > mcredentials;

    if (username.is_defined() && credentials.is_defined())
    {
        susername = ovToString(username);
        mcredentials = ovToRRMap(credentials);
    }

    std::vector<std::string> urls;

    if (url.iscell())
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

    boost::shared_ptr<OctServiceStub> s =
        rr_cast<OctServiceStub>(RobotRaconteurNode::s()->ConnectService(urls, susername, mcredentials));

    boost::recursive_mutex::scoped_lock lock(stubs_lock);
    if (s->stubptr && s->stubid != 0 && stubs.find(s->stubid) != stubs.end())
    {
        return *s->stubptr;
    }
    else
    {
        do
        {
            stubcount++;
            if (stubcount >= std::numeric_limits<int32_t>::max())
                stubcount = 0;
        } while (stubs.find(stubcount) != stubs.end());
        int new_stubid = stubcount;
        s->stubid = new_stubid;
        octave_value ovstub = OctaveObjectFromOctStub(s);
        stubs.insert(std::make_pair(new_stubid, s));
        return ovstub;
    }
}

octave_value OctaveObjectFromOctStub(const boost::shared_ptr<OctServiceStub>& stub)
{
    octave_value_list rhs;
    rhs(0) = CreateInt32Scalar(RR_OCT_STUB);
    rhs(1) = CreateInt32Scalar(stub->stubid);

    octave_value ovstub = OvCallConstructor("RobotRaconteurObject", rhs);
    stub->stubptr = MakeOvPtr(ovstub);
    return ovstub;
}
