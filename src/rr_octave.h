// Robot Raconteur native GNU Octave binding
//
// Ported from the Robot Raconteur MATLAB MEX binding (RobotRaconteurMex), which is
// Copyright 2011-2020 Wason Technology, LLC and licensed under the Apache License, Version 2.0.
//
// Design rules (see README.md):
//  * Only the interpreter thread may touch the Octave interpreter or create/destroy octave_value
//    objects that may hold interpreter resources (handles, classdef objects).
//  * Robot Raconteur worker threads only queue work. The queues are drained by
//    RobotRaconteur.ProcessRequests / ProcessServerRequests on the interpreter thread.
//  * octave_value objects held by RR objects are stored as OvPtr. The deleter of OvPtr defers
//    destruction to the interpreter thread when the last reference is dropped elsewhere.
//  * All calls back into the interpreter go through OvTrapFeval which never lets an
//    octave::execution_exception unwind through Robot Raconteur code.

#pragma once

#include <octave/oct.h>
#include <octave/Cell.h>
#include <octave/ov-struct.h>
#include <octave/oct-map.h>
#include <octave/parse.h>
#include <octave/interpreter.h>

#include <RobotRaconteur.h>
#include <boost/shared_ptr.hpp>
#include <boost/tuple/tuple.hpp>
#include <algorithm>
#include <deque>
#include <list>
#include <map>
#include <queue>
#include <string>
#include <vector>

using namespace RobotRaconteur;

enum RobotRaconteurOctObjectTypes
{
    RR_OCT_STUB = 1,
    RR_OCT_PIPE_ENDPOINT,
    RR_OCT_WIRE_CONNECTION,
    RR_OCT_MEMORY_CLIENT,
    RR_OCT_SERVICEINFO2_SUBSCRIPTION,
    RR_OCT_SERVICE_SUBSCRIPTION,
    RR_OCT_WIRE_SUBSCRIPTION,
    RR_OCT_PIPE_SUBSCRIPTION,
    RR_OCT_GENERATOR_CLIENT,
    RR_OCT_SUBOBJECT_SUBSCRIPTION
};

// ---------------------------------------------------------------------------------------------
// Interpreter-thread utilities (rr_octave_util.cc)
// ---------------------------------------------------------------------------------------------

// Shared pointer to an octave_value. Destruction is deferred to the interpreter thread.
typedef boost::shared_ptr<octave_value> OvPtr;
OvPtr MakeOvPtr(const octave_value& v);
// Record the interpreter and its thread. Called on first entry.
void OvSetInterpreter(octave::interpreter* interp);
octave::interpreter* OvGetInterpreter();
void OvSetInterpreterThread();
bool OvIsInterpreterThread();
// Destroy octave_values whose last reference was dropped on a worker thread.
void OvFreeDeferred();

// Call a function (name or function handle) on the interpreter thread, trapping errors.
// Returns true on success. On error, err_id and err_msg are filled and false is returned.
bool OvTrapFeval(const octave_value& fn, const octave_value_list& args, int nargout, octave_value_list& out,
                 std::string& err_id, std::string& err_msg);
bool OvTrapFeval(const std::string& fn, const octave_value_list& args, int nargout, octave_value_list& out,
                 std::string& err_id, std::string& err_msg);
bool OvTrapFeval(const char* fn, const octave_value_list& args, int nargout, octave_value_list& out,
                 std::string& err_id, std::string& err_msg);
// Call a function; on Octave error throw RobotRaconteur OperationFailedException-like exception.
octave_value_list OvFevalOrThrow(const std::string& fn, const octave_value_list& args, int nargout);
// Issue an Octave warning (interpreter thread only)
void OvWarning(const std::string& id, const std::string& msg);

// Strings
bool ovIsString(const octave_value& v);
std::string ovToString(const octave_value& v);
RR_INTRUSIVE_PTR<RRArray<char> > ovToStringRRArray(const octave_value& v);
void ovToVectorString(const octave_value& in, std::vector<std::string>& vec, const std::string& error_message);
octave_value ovFromString(const std::string& s);
octave_value ovCellColumnOfStrings(const std::vector<std::string>& s);

// Scalars
int32_t GetInt32Scalar(const octave_value& v);
double GetDoubleScalar(const octave_value& v);
bool GetLogicalScalar(const octave_value& v);
octave_value CreateInt32Scalar(int32_t v);
octave_value CreateDoubleScalar(double v);
octave_value CreateLogicalScalar(bool v);
int32_t ovToTimeout(const octave_value& v);
int32_t ovToTimeoutAdjusted(const octave_value& v);

// Null (MATLAB "missing") representation
octave_value OvCreateMissing();
bool OvIsMissing(const octave_value& v);

// Struct helpers. "S" index structs passed from overloaded subsref/subsasgn.
// Returns number of elements of the index struct array
octave_idx_type OvNumel(const octave_value& v);
// Get field value of struct array element i. Returns undefined octave_value if missing.
octave_value OvGetField(const octave_value& s, octave_idx_type i, const std::string& field);
bool OvHasField(const octave_value& s, const std::string& field);
// Get property of classdef object or field of struct
octave_value OvGetProperty(const octave_value& obj, const std::string& name);

// True if a and b are the same handle object (classdef identity) or equal values
bool OvSameObject(const octave_value& a, const octave_value& b);

// containers.Map helpers
octave_value OvCreateMap(const std::string& key_type);
void OvMapSet(octave_value& map, const octave_value& key, const octave_value& value);
void OvMapKeysValues(const octave_value& map, Cell& keys, Cell& values);

// Dimension helpers
dim_vector OvMakeDims(const std::vector<size_t>& dims);
std::vector<size_t> OvGetDims(const octave_value& v);

// Construct Octave objects through the .m class constructors
octave_value OvCallConstructor(const std::string& classname, const octave_value_list& args);

std::string ptimeToString(const boost::posix_time::ptime& now);
RR_INTRUSIVE_PTR<RRMap<std::string, RRValue> > ovToRRMap(const octave_value& in);

// ---------------------------------------------------------------------------------------------
// Data conversion (rr_octave_convert.cc)
// ---------------------------------------------------------------------------------------------

DataTypes ovClassToRRDataType(const octave_value& v);
RR_INTRUSIVE_PTR<RRBaseArray> GetRRArrayFromOv(const octave_value& v);
octave_value GetOvFromRRArray(const RR_INTRUSIVE_PTR<RRBaseArray>& array_,
                              std::vector<size_t> dims = std::vector<size_t>());
RR_INTRUSIVE_PTR<MessageElement> PackOvToMessageElement(const octave_value& v,
                                                        const boost::shared_ptr<TypeDefinition>& tdef,
                                                        const RR_SHARED_PTR<ServiceStub>& stub, bool allow_null = true);
RR_INTRUSIVE_PTR<MessageElementNestedElementList> PackOvToMessageElement_pod(
    const octave_value& v, const boost::shared_ptr<TypeDefinition>& type1, const boost::shared_ptr<ServiceStub>& obj);
octave_value UnpackMessageElementToOv(const RR_INTRUSIVE_PTR<MessageElement>& m,
                                      const boost::shared_ptr<TypeDefinition>& tdef,
                                      const RR_SHARED_PTR<ServiceStub>& stub);
octave_value UnpackMessageElementToOv_pod(const RR_INTRUSIVE_PTR<MessageElement>& m,
                                          const boost::shared_ptr<TypeDefinition>& tdef,
                                          const RR_SHARED_PTR<ServiceStub>& stub);

// Empty values (rr_octave_convert.cc)
std::vector<size_t> CreateEmptyValue_default_array_dims(const boost::shared_ptr<TypeDefinition>& type1);
octave_value CreateEmptyValue(const boost::shared_ptr<TypeDefinition>& type1, const boost::shared_ptr<ServiceStub>& obj);
octave_value CreateEmptyStructure(const boost::shared_ptr<TypeDefinition>& type1,
                                  const boost::shared_ptr<ServiceStub>& obj);
octave_value CreateEmptyStructure(const std::string& type_str, const boost::shared_ptr<ServiceStub>& obj);

// ---------------------------------------------------------------------------------------------
// Service factory (rr_octave_stub.cc)
// ---------------------------------------------------------------------------------------------

class OctServiceFactory : public virtual RobotRaconteur::ServiceFactory
{
  public:
    OctServiceFactory(const std::string& defstring);
    OctServiceFactory(const boost::shared_ptr<RobotRaconteur::ServiceDefinition>& def);
    RR_OVIRTUAL std::string GetServiceName() RR_OVERRIDE;
    RR_OVIRTUAL std::string DefString() RR_OVERRIDE;
    RR_OVIRTUAL RR_SHARED_PTR<ServiceDefinition> ServiceDef() RR_OVERRIDE;
    RR_OVIRTUAL RR_SHARED_PTR<RobotRaconteur::StructureStub> FindStructureStub(boost::string_ref s) RR_OVERRIDE;
    RR_OVIRTUAL RR_INTRUSIVE_PTR<RobotRaconteur::MessageElementNestedElementList> PackStructure(
        const RR_INTRUSIVE_PTR<RobotRaconteur::RRStructure>& structin) RR_OVERRIDE;
    RR_OVIRTUAL RR_INTRUSIVE_PTR<RobotRaconteur::RRValue> UnpackStructure(
        const RR_INTRUSIVE_PTR<RobotRaconteur::MessageElementNestedElementList>& mstructin) RR_OVERRIDE;
    RR_OVIRTUAL RR_INTRUSIVE_PTR<MessageElementNestedElementList> PackPodArray(
        const RR_INTRUSIVE_PTR<RobotRaconteur::RRPodBaseArray>& structure) RR_OVERRIDE;
    RR_OVIRTUAL RR_INTRUSIVE_PTR<RRPodBaseArray> UnpackPodArray(
        const RR_INTRUSIVE_PTR<RobotRaconteur::MessageElementNestedElementList>& structure) RR_OVERRIDE;
    RR_OVIRTUAL RR_INTRUSIVE_PTR<MessageElementNestedElementList> PackPodMultiDimArray(
        const RR_INTRUSIVE_PTR<RobotRaconteur::RRPodBaseMultiDimArray>& structure) RR_OVERRIDE;
    RR_OVIRTUAL RR_INTRUSIVE_PTR<RRPodBaseMultiDimArray> UnpackPodMultiDimArray(
        const RR_INTRUSIVE_PTR<RobotRaconteur::MessageElementNestedElementList>& structure) RR_OVERRIDE;
    RR_OVIRTUAL RR_INTRUSIVE_PTR<MessageElementNestedElementList> PackNamedArray(
        const RR_INTRUSIVE_PTR<RobotRaconteur::RRNamedBaseArray>& structure) RR_OVERRIDE;
    RR_OVIRTUAL RR_INTRUSIVE_PTR<RRNamedBaseArray> UnpackNamedArray(
        const RR_INTRUSIVE_PTR<RobotRaconteur::MessageElementNestedElementList>& structure) RR_OVERRIDE;
    RR_OVIRTUAL RR_INTRUSIVE_PTR<MessageElementNestedElementList> PackNamedMultiDimArray(
        const RR_INTRUSIVE_PTR<RobotRaconteur::RRNamedBaseMultiDimArray>& structure) RR_OVERRIDE;
    RR_OVIRTUAL RR_INTRUSIVE_PTR<RRNamedBaseMultiDimArray> UnpackNamedMultiDimArray(
        const RR_INTRUSIVE_PTR<RobotRaconteur::MessageElementNestedElementList>& structure) RR_OVERRIDE;
    RR_OVIRTUAL RR_SHARED_PTR<RobotRaconteur::ServiceStub> CreateStub(
        boost::string_ref objecttype, boost::string_ref path,
        const RR_SHARED_PTR<RobotRaconteur::ClientContext>& context) RR_OVERRIDE;
    RR_OVIRTUAL RR_SHARED_PTR<RobotRaconteur::ServiceSkel> CreateSkel(
        boost::string_ref objecttype, boost::string_ref path, const RR_SHARED_PTR<RobotRaconteur::RRObject>& obj,
        const RR_SHARED_PTR<RobotRaconteur::ServerContext>& context) RR_OVERRIDE;
    RR_OVIRTUAL void DownCastAndThrowException(RobotRaconteurException& exp) RR_OVERRIDE { throw exp; }
    RR_OVIRTUAL RR_SHARED_PTR<RobotRaconteurException> DownCastException(
        const RR_SHARED_PTR<RobotRaconteurException>& exp) RR_OVERRIDE
    {
        return exp;
    }

  private:
    RR_SHARED_PTR<ServiceDefinition> servicedef;
    std::string defstring;
};

class OctDynamicServiceFactory : public virtual DynamicServiceFactory
{
  public:
    RR_OVIRTUAL RR_SHARED_PTR<ServiceFactory> CreateServiceFactory(boost::string_ref def) RR_OVERRIDE;
    RR_OVIRTUAL std::vector<RR_SHARED_PTR<ServiceFactory> > CreateServiceFactories(const std::vector<std::string>& def)
        RR_OVERRIDE;
};

// ---------------------------------------------------------------------------------------------
// Client stub (rr_octave_stub.cc)
// ---------------------------------------------------------------------------------------------

class OctEventConnection
{
  public:
    std::string membername;
    int32_t eventconnectionid;
    OvPtr functionhandle;
    OctEventConnection(const std::string& membername, int32_t eventconnectionid, const OvPtr& functionhandle)
        : membername(membername), eventconnectionid(eventconnectionid), functionhandle(functionhandle)
    {}
};

class OctCallbackCall
{
  public:
    AutoResetEvent ev;
    RR_INTRUSIVE_PTR<MessageEntry> request;
    RR_INTRUSIVE_PTR<MessageEntry> response;
    OctCallbackCall(const RR_INTRUSIVE_PTR<MessageEntry>& req) { this->request = req; }
};

class OctAsyncResult
{
  public:
    OvPtr handler;
    OvPtr param;
    RR_SHARED_PTR<RobotRaconteurException> error;
    RR_SHARED_PTR<TypeDefinition> return_type;
    RR_INTRUSIVE_PTR<MessageElement> return_value;
    OctAsyncResult(const OvPtr& handler, const OvPtr& param, const RR_SHARED_PTR<RobotRaconteurException>& error,
                   const RR_SHARED_PTR<TypeDefinition>& return_type = RR_SHARED_PTR<TypeDefinition>(),
                   const RR_INTRUSIVE_PTR<MessageElement>& return_value = RR_INTRUSIVE_PTR<MessageElement>())
        : handler(handler), param(param), error(error), return_type(return_type), return_value(return_value)
    {}
};

class OctPipeClient;
class OctWireClient;

class OctServiceStub : public virtual RobotRaconteur::ServiceStub
{
  public:
    OctServiceStub(boost::string_ref path, const RR_SHARED_PTR<ServiceEntryDefinition>& type,
                   const RR_SHARED_PTR<RobotRaconteur::ClientContext>& c);

    octave_value PropertyGet(const std::string& PropertyName);
    void PropertySet(const std::string& PropertyName, const octave_value& value);
    octave_value FunctionCall(const std::string& FunctionName, const octave_value_list& args);

    void AsyncPropertyGet(const std::string& PropertyName, const OvPtr& handler, const OvPtr& param,
                          uint32_t timeout);
    void AsyncPropertySet(const std::string& PropertyName, const octave_value& value, const OvPtr& handler,
                          const OvPtr& param, uint32_t timeout);
    void AsyncFunctionCall(const std::string& FunctionName, const octave_value_list& args, const OvPtr& handler,
                           const OvPtr& param, uint32_t timeout);

    void EndAsyncPropertyGet(const RR_INTRUSIVE_PTR<MessageEntry>&,
                             const RR_SHARED_PTR<RobotRaconteur::RobotRaconteurException>&, const OvPtr& handler,
                             const OvPtr& param, const RR_SHARED_PTR<PropertyDefinition>& def);
    void EndAsyncPropertySet(const RR_INTRUSIVE_PTR<MessageEntry>&,
                             const RR_SHARED_PTR<RobotRaconteur::RobotRaconteurException>&, const OvPtr& handler,
                             const OvPtr& param, const RR_SHARED_PTR<PropertyDefinition>& def);
    void EndAsyncFunctionCall(const RR_INTRUSIVE_PTR<MessageEntry>&,
                              const RR_SHARED_PTR<RobotRaconteur::RobotRaconteurException>&, const OvPtr& handler,
                              const OvPtr& param, const RR_SHARED_PTR<FunctionDefinition>& def);

    RR_OVIRTUAL void DispatchEvent(const RR_INTRUSIVE_PTR<MessageEntry>& m) RR_OVERRIDE;
    RR_OVIRTUAL void DispatchPipeMessage(const RR_INTRUSIVE_PTR<MessageEntry>& m) RR_OVERRIDE;
    RR_OVIRTUAL void DispatchWireMessage(const RR_INTRUSIVE_PTR<MessageEntry>& m) RR_OVERRIDE;
    RR_OVIRTUAL void RRClose() RR_OVERRIDE;
    RR_OVIRTUAL void RRInitStub() RR_OVERRIDE;
    RR_OVIRTUAL RR_SHARED_PTR<PipeClientBase> RRGetPipeClient(boost::string_ref membername) RR_OVERRIDE;
    RR_OVIRTUAL RR_SHARED_PTR<WireClientBase> RRGetWireClient(boost::string_ref membername) RR_OVERRIDE;
    RR_OVIRTUAL std::string RRType() RR_OVERRIDE;

    RR_SHARED_PTR<ServiceEntryDefinition> RR_objecttype;

    std::map<std::string, RR_SHARED_PTR<OctPipeClient> > pipes;
    std::map<std::string, RR_SHARED_PTR<OctWireClient> > wires;
    std::map<std::string, RR_SHARED_PTR<ArrayMemoryBase> > arraymemories;
    std::map<std::string, RR_SHARED_PTR<MultiDimArrayMemoryBase> > multidimarraymemories;

    int stubid;
    // Cached Octave object (RobotRaconteurObject) for this stub
    OvPtr stubptr;

    octave_value subsref(const octave_value& S);
    void subsasgn(const octave_value& S, const octave_value& value);

    // Interpreter thread: run queued events, callbacks and async results
    void OctProcessRequests();

    std::map<int32_t, boost::shared_ptr<OctEventConnection> > eventconnections;
    int32_t eventconnections_count;
    boost::recursive_mutex eventconnections_lock;
    bool EnableEvents;
    boost::recursive_mutex events_lock;
    std::deque<RR_INTRUSIVE_PTR<MessageEntry> > events;
    octave_value addlistener(const octave_value& name, const octave_value& functionhandle);
    void deletelistener(const octave_value& eventid);

    RR_OVIRTUAL RR_INTRUSIVE_PTR<MessageEntry> CallbackCall(const RR_INTRUSIVE_PTR<MessageEntry>& m) RR_OVERRIDE;
    std::deque<boost::shared_ptr<OctCallbackCall> > callback_requests;
    boost::recursive_mutex callback_lock;
    std::map<std::string, OvPtr> callbacks;

    // data/S may be undefined octave_value (is_defined() == false) when not supplied
    octave_value MemoryOp(const octave_value& member, const octave_value& command, const octave_value& S,
                          const octave_value& data);
    void LockOp(const octave_value& command);

    boost::mutex async_results_lock;
    std::queue<RR_SHARED_PTR<OctAsyncResult> > async_results;
};

extern std::map<int32_t, boost::shared_ptr<OctServiceStub> > stubs;
extern int stubcount;
extern boost::recursive_mutex stubs_lock;
boost::shared_ptr<OctServiceStub> FindStub(int32_t stubid);

// url, username, credentials may be undefined octave_value
octave_value ConnectClient(const octave_value& url, const octave_value& username, const octave_value& credentials);
octave_value OctaveObjectFromOctStub(const boost::shared_ptr<OctServiceStub>& stub);

// ---------------------------------------------------------------------------------------------
// Pipes, wires (rr_octave_pipe_wire.cc)
// ---------------------------------------------------------------------------------------------

class OctPipeEndpoint : public PipeEndpointBase
{
  public:
    uint32_t SendPacket(const RR_INTRUSIVE_PTR<MessageElement>& packet);
    RR_INTRUSIVE_PTR<MessageElement> ReceivePacket();
    RR_INTRUSIVE_PTR<MessageElement> PeekNextPacket();
    RR_INTRUSIVE_PTR<MessageElement> ReceivePacketWait(int32_t timeout);
    RR_INTRUSIVE_PTR<MessageElement> PeekNextPacketWait(int32_t timeout);
    bool TryReceivePacketWait(RR_INTRUSIVE_PTR<MessageElement>& packet, int32_t timeout, bool peek);

    OctPipeEndpoint(const RR_SHARED_PTR<PipeBase>& parent, int32_t index, uint32_t endpoint,
                    const RR_SHARED_PTR<TypeDefinition>& Type, bool unreliable, MemberDefinition_Direction direction);

    RR_SHARED_PTR<TypeDefinition> Type;

    octave_value subsref(const octave_value& S);
    void subsasgn(const octave_value& S, const octave_value& value);

    int32_t pipeendpointid;

    RR_OVIRTUAL void Close() RR_OVERRIDE;
    RR_SHARED_PTR<ServiceStub> GetStub();

  protected:
    RR_OVIRTUAL void fire_PipeEndpointClosedCallback() RR_OVERRIDE;
    RR_OVIRTUAL void fire_PacketReceivedEvent() RR_OVERRIDE;
    RR_OVIRTUAL void fire_PacketAckReceivedEvent(uint32_t packetnum) RR_OVERRIDE;
};

class OctPipeClient : public virtual PipeClientBase
{
  public:
    RR_SHARED_PTR<OctPipeEndpoint> Connect(int32_t index);
    OctPipeClient(const std::string& name, const RR_SHARED_PTR<ServiceStub>& stub,
                  const RR_SHARED_PTR<TypeDefinition>& Type, bool unreliable, MemberDefinition_Direction direction);
    RR_SHARED_PTR<TypeDefinition> Type;

  protected:
    RR_OVIRTUAL RR_SHARED_PTR<PipeEndpointBase> CreateNewPipeEndpoint(int32_t index, bool unreliable,
                                                                      MemberDefinition_Direction direction) RR_OVERRIDE;
};

extern boost::recursive_mutex pipeendpoints_lock;
extern int32_t pipeendpoints_count;
extern std::map<int32_t, boost::shared_ptr<OctPipeEndpoint> > pipeendpoints;
octave_value CreatePipeEndpointOv(int32_t id);

class OctWireConnection : public virtual WireConnectionBase
{
  public:
    RR_INTRUSIVE_PTR<MessageElement> GetInValue();
    RR_INTRUSIVE_PTR<MessageElement> GetOutValue();
    void SetOutValue(const RR_INTRUSIVE_PTR<MessageElement>& value);

    OctWireConnection(const RR_SHARED_PTR<WireBase>& parent, uint32_t endpoint,
                      const RR_SHARED_PTR<TypeDefinition>& Type, MemberDefinition_Direction direction);

    RR_OVIRTUAL void fire_WireValueChanged(const RR_INTRUSIVE_PTR<RRValue>& value, TimeSpec time) RR_OVERRIDE;
    RR_OVIRTUAL void fire_WireClosedCallback() RR_OVERRIDE;

    RR_SHARED_PTR<TypeDefinition> Type;
    int32_t wireconnectionid;
    RR_SHARED_PTR<ServiceStub> GetStub();
    RR_OVIRTUAL void Close() RR_OVERRIDE;

    octave_value subsref(const octave_value& S);
    void subsasgn(const octave_value& S, const octave_value& value);
};

class OctWireClient : public virtual WireClientBase
{
  public:
    RR_SHARED_PTR<OctWireConnection> Connect();
    OctWireClient(const std::string& name, const RR_SHARED_PTR<ServiceStub>& stub,
                  const RR_SHARED_PTR<TypeDefinition>& Type, MemberDefinition_Direction direction);
    RR_SHARED_PTR<TypeDefinition> Type;
    octave_value PeekInValue();
    octave_value PeekOutValue();
    void PokeOutValue(const octave_value& value);

  protected:
    RR_OVIRTUAL RR_SHARED_PTR<WireConnectionBase> CreateNewWireConnection(MemberDefinition_Direction direction)
        RR_OVERRIDE;
};

extern boost::recursive_mutex wireconnections_lock;
extern int32_t wireconnections_count;
extern std::map<int32_t, boost::shared_ptr<OctWireConnection> > wireconnections;
octave_value CreateWireConnectionOv(int32_t id);
octave_value TimeSpecToOv(const TimeSpec& t);

// ---------------------------------------------------------------------------------------------
// Memories (rr_octave_memory.cc)
// ---------------------------------------------------------------------------------------------

class OctArrayMemoryClientUtil
{
  public:
    static octave_value Read(const RR_SHARED_PTR<ArrayMemoryBase>& mem, uint64_t memorypos, uint64_t count);
    static void Write(const RR_SHARED_PTR<ArrayMemoryBase>& mem, uint64_t memorypos, const octave_value& buffer,
                      uint64_t bufferpos, uint64_t count);
};

class OctMultiDimArrayMemoryClientUtil
{
  public:
    static octave_value Read(const RR_SHARED_PTR<MultiDimArrayMemoryBase>& mem,
                             const std::vector<uint64_t>& memorypos, const std::vector<uint64_t>& count);
    static void Write(const RR_SHARED_PTR<MultiDimArrayMemoryBase>& mem, const std::vector<uint64_t>& memorypos,
                      const octave_value& buffer, const std::vector<uint64_t>& bufferpos,
                      const std::vector<uint64_t>& count);
};

// The void* buffer used by the RR memory client base classes points to an octave_value
class OctPodArrayMemoryClient : public virtual ArrayMemoryClientBase, public virtual ArrayMemoryBase
{
  public:
    OctPodArrayMemoryClient(const std::string& membername, const RR_SHARED_PTR<ServiceStub>& stub,
                            size_t element_size, MemberDefinition_Direction direction,
                            const RR_SHARED_PTR<TypeDefinition>& type);
    octave_value Read(uint64_t memorypos, uint64_t bufferpos, uint64_t count);
    void Write(uint64_t memorypos, const octave_value& buffer, uint64_t bufferpos, uint64_t count);
    RR_OVIRTUAL uint64_t Length() RR_OVERRIDE;
    RR_OVIRTUAL DataTypes ElementTypeID() RR_OVERRIDE;

  protected:
    RR_OVIRTUAL void UnpackReadResult(const RR_INTRUSIVE_PTR<MessageElementData>& res, void* buffer, uint64_t bufferpos,
                                      uint64_t count) RR_OVERRIDE;
    RR_OVIRTUAL RR_INTRUSIVE_PTR<MessageElementData> PackWriteRequest(const void* buffer, uint64_t bufferpos,
                                                                      uint64_t count) RR_OVERRIDE;
    RR_OVIRTUAL size_t GetBufferLength(const void* buffer) RR_OVERRIDE;

    RR_SHARED_PTR<TypeDefinition> type;
};

class OctPodMultiDimArrayMemoryClient : public virtual MultiDimArrayMemoryClientBase,
                                        public virtual MultiDimArrayMemoryBase
{
  public:
    OctPodMultiDimArrayMemoryClient(const std::string& membername, const RR_SHARED_PTR<ServiceStub>& stub,
                                    size_t element_size, MemberDefinition_Direction direction,
                                    const RR_SHARED_PTR<TypeDefinition>& type);
    octave_value Read(const std::vector<uint64_t>& memorypos, const std::vector<uint64_t>& bufferpos,
                      const std::vector<uint64_t>& count);
    void Write(const std::vector<uint64_t>& memorypos, const octave_value& buffer,
               const std::vector<uint64_t>& bufferpos, const std::vector<uint64_t>& count);
    RR_OVIRTUAL std::vector<uint64_t> Dimensions() RR_OVERRIDE;
    RR_OVIRTUAL uint64_t DimCount() RR_OVERRIDE;
    RR_OVIRTUAL DataTypes ElementTypeID() RR_OVERRIDE;

  protected:
    RR_OVIRTUAL void UnpackReadResult(const RR_INTRUSIVE_PTR<MessageElementData>& res, void* buffer,
                                      const std::vector<uint64_t>& bufferpos, const std::vector<uint64_t>& count,
                                      uint64_t elemcount) RR_OVERRIDE;
    RR_OVIRTUAL RR_INTRUSIVE_PTR<MessageElementData> PackWriteRequest(const void* buffer,
                                                                      const std::vector<uint64_t>& bufferpos,
                                                                      const std::vector<uint64_t>& count,
                                                                      uint64_t elemcount) RR_OVERRIDE;

    RR_SHARED_PTR<TypeDefinition> type;
};

class OctNamedArrayMemoryClient : public virtual ArrayMemoryClientBase, public virtual ArrayMemoryBase
{
  public:
    OctNamedArrayMemoryClient(const std::string& membername, const RR_SHARED_PTR<ServiceStub>& stub,
                              boost::tuple<DataTypes, size_t> array_info, MemberDefinition_Direction direction,
                              const RR_SHARED_PTR<TypeDefinition>& type);
    octave_value Read(uint64_t memorypos, uint64_t bufferpos, uint64_t count);
    void Write(uint64_t memorypos, const octave_value& buffer, uint64_t bufferpos, uint64_t count);
    RR_OVIRTUAL uint64_t Length() RR_OVERRIDE;
    RR_OVIRTUAL DataTypes ElementTypeID() RR_OVERRIDE;

  protected:
    RR_OVIRTUAL void UnpackReadResult(const RR_INTRUSIVE_PTR<MessageElementData>& res, void* buffer, uint64_t bufferpos,
                                      uint64_t count) RR_OVERRIDE;
    RR_OVIRTUAL RR_INTRUSIVE_PTR<MessageElementData> PackWriteRequest(const void* buffer, uint64_t bufferpos,
                                                                      uint64_t count) RR_OVERRIDE;
    RR_OVIRTUAL size_t GetBufferLength(const void* buffer) RR_OVERRIDE;

    RR_SHARED_PTR<TypeDefinition> type;
    DataTypes array_elementtype;
    size_t array_elementcount;
    std::string type_string;
};

class OctNamedMultiDimArrayMemoryClient : public virtual MultiDimArrayMemoryClientBase,
                                          public virtual MultiDimArrayMemoryBase
{
  public:
    OctNamedMultiDimArrayMemoryClient(const std::string& membername, const RR_SHARED_PTR<ServiceStub>& stub,
                                      boost::tuple<DataTypes, size_t> array_info, MemberDefinition_Direction direction,
                                      const RR_SHARED_PTR<TypeDefinition>& type);
    octave_value Read(const std::vector<uint64_t>& memorypos, const std::vector<uint64_t>& bufferpos,
                      const std::vector<uint64_t>& count);
    void Write(const std::vector<uint64_t>& memorypos, const octave_value& buffer,
               const std::vector<uint64_t>& bufferpos, const std::vector<uint64_t>& count);
    RR_OVIRTUAL std::vector<uint64_t> Dimensions() RR_OVERRIDE;
    RR_OVIRTUAL uint64_t DimCount() RR_OVERRIDE;
    RR_OVIRTUAL DataTypes ElementTypeID() RR_OVERRIDE;

  protected:
    RR_OVIRTUAL void UnpackReadResult(const RR_INTRUSIVE_PTR<MessageElementData>& res, void* buffer,
                                      const std::vector<uint64_t>& bufferpos, const std::vector<uint64_t>& count,
                                      uint64_t elemcount) RR_OVERRIDE;
    RR_OVIRTUAL RR_INTRUSIVE_PTR<MessageElementData> PackWriteRequest(const void* buffer,
                                                                      const std::vector<uint64_t>& bufferpos,
                                                                      const std::vector<uint64_t>& count,
                                                                      uint64_t elemcount) RR_OVERRIDE;

    RR_SHARED_PTR<TypeDefinition> type;
    DataTypes array_elementtype;
    size_t array_elementcount;
    std::string type_string;
};

// ---------------------------------------------------------------------------------------------
// Discovery, constants, misc node (rr_octave_node.cc)
// ---------------------------------------------------------------------------------------------

octave_value ServiceInfo2ToOv(const ServiceInfo2& info);
octave_value FindService(const octave_value& name);
octave_value FindNodeByID(const octave_value& name);
octave_value FindNodeByName(const octave_value& name);
void UpdateDetectedNodes();
octave_value GetDetectedNodes();
octave_value ServiceDefinitionConstants(const boost::shared_ptr<ServiceDefinition>& def);

extern boost::recursive_mutex rate_lock;
extern int32_t rate_count;
extern std::map<int32_t, RR_SHARED_PTR<RobotRaconteur::Rate> > rates;

extern boost::weak_ptr<TcpTransport> tcp_transport;
extern boost::weak_ptr<LocalTransport> local_transport;
extern boost::weak_ptr<HardwareTransport> usb_transport;

// ---------------------------------------------------------------------------------------------
// Server side (rr_octave_server.cc)
// ---------------------------------------------------------------------------------------------

class OctRRObject : public RRObject
{
  public:
    OvPtr ovobj;
    boost::shared_ptr<ServiceEntryDefinition> type;
    std::string strtype;
    RR_OVIRTUAL std::string RRType() RR_OVERRIDE { return strtype; }
};

class OctServiceSkel : public ServiceSkel
{
  public:
    boost::shared_ptr<OctRRObject> obj;
    boost::mutex request_lock;
    std::list<boost::tuple<RR_INTRUSIVE_PTR<MessageEntry>, boost::shared_ptr<ServerEndpoint> > > property_get_requests;
    std::list<boost::tuple<RR_INTRUSIVE_PTR<MessageEntry>, boost::shared_ptr<ServerEndpoint> > > property_set_requests;
    std::list<boost::tuple<RR_INTRUSIVE_PTR<MessageEntry>, boost::shared_ptr<ServerEndpoint> > > function_requests;

    RR_OVIRTUAL void Init(boost::string_ref s, const RR_SHARED_PTR<RRObject>& o,
                          const RR_SHARED_PTR<ServerContext>& c) RR_OVERRIDE;
    RR_OVIRTUAL RR_INTRUSIVE_PTR<MessageEntry> CallGetProperty(const RR_INTRUSIVE_PTR<MessageEntry>& m) RR_OVERRIDE;
    RR_OVIRTUAL RR_INTRUSIVE_PTR<MessageEntry> CallSetProperty(const RR_INTRUSIVE_PTR<MessageEntry>& m) RR_OVERRIDE;
    RR_OVIRTUAL RR_INTRUSIVE_PTR<MessageEntry> CallFunction(const RR_INTRUSIVE_PTR<MessageEntry>& m) RR_OVERRIDE;
    RR_OVIRTUAL void RegisterEvents(const RR_SHARED_PTR<RRObject>& obj1) RR_OVERRIDE;
    void DispatchOctEvent(const std::string& name, const octave_value& parameters);
    RR_OVIRTUAL void ReleaseCastObject() RR_OVERRIDE {}
    RR_OVIRTUAL std::string GetObjectType() RR_OVERRIDE
    {
        return GetContext()->GetServiceDef()->GetServiceName() + "." + obj->type->Name;
    }
    // Interpreter thread
    void ProcessRequests();
    RR_OVIRTUAL RR_SHARED_PTR<RRObject> GetSubObj(boost::string_ref, boost::string_ref) RR_OVERRIDE
    {
        throw InvalidArgumentException("Object not found");
    }
    int skelid;
    OctServiceSkel() { skelid = 0; }
};

extern std::map<int, boost::weak_ptr<OctServiceSkel> > skels;
extern boost::mutex skels_lock;
extern int skelscount;
extern AutoResetEvent skels_waiting;

// ---------------------------------------------------------------------------------------------
// Subscriptions (rr_octave_subscription.cc)
// ---------------------------------------------------------------------------------------------

class OctServiceInfo2Subscription : public RR_ENABLE_SHARED_FROM_THIS<OctServiceInfo2Subscription>
{
  public:
    OctServiceInfo2Subscription(const boost::shared_ptr<ServiceInfo2Subscription>& subscription);
    int servicesubscriptionid;
    octave_value subsref(const octave_value& S);
    void subsasgn(const octave_value& S, const octave_value& value);
    octave_value GetDetectedServiceInfo2();
    void Close();

  protected:
    boost::shared_ptr<ServiceInfo2Subscription> subscription;
};

class OctServiceSubscription : public RR_ENABLE_SHARED_FROM_THIS<OctServiceSubscription>
{
  public:
    OctServiceSubscription();
    void Init(const boost::shared_ptr<ServiceSubscription>& subscription);
    int servicesubscriptionid;
    octave_value subsref(const octave_value& S);
    void subsasgn(const octave_value& S, const octave_value& value);
    octave_value GetConnectedClients();
    void Close();

  protected:
    boost::shared_ptr<ServiceSubscription> subscription;
    std::vector<std::string> connect_failures;
    static void ClientConnectFailed(RR_WEAK_PTR<OctServiceSubscription> this_,
                                    const boost::shared_ptr<ServiceSubscription>& subscription,
                                    const ServiceSubscriptionClientID& id, const std::vector<std::string>& url,
                                    const RR_SHARED_PTR<RobotRaconteurException>& err);
    void ClientConnectFailed1(const boost::shared_ptr<ServiceSubscription>& subscription,
                              const ServiceSubscriptionClientID& id, const std::vector<std::string>& url,
                              const RR_SHARED_PTR<RobotRaconteurException>& err);
    boost::mutex this_lock;
};

class OctWireSubscription
{
  public:
    OctWireSubscription(const boost::shared_ptr<OctServiceSubscription>& service_subscription,
                        const boost::shared_ptr<WireSubscription<RR_INTRUSIVE_PTR<MessageElement> > >& subscription);
    int wiresubscriptionid;
    octave_value subsref(const octave_value& S);
    void subsasgn(const octave_value& S, const octave_value& value);
    boost::weak_ptr<OctServiceSubscription> service_subscription;

  protected:
    boost::shared_ptr<WireSubscription<RR_INTRUSIVE_PTR<MessageElement> > > subscription;
};

class OctPipeSubscription
{
  public:
    OctPipeSubscription(const boost::shared_ptr<OctServiceSubscription>& service_subscription,
                        const boost::shared_ptr<PipeSubscription<RR_INTRUSIVE_PTR<MessageElement> > >& subscription);
    int pipesubscriptionid;
    octave_value subsref(const octave_value& S);
    void subsasgn(const octave_value& S, const octave_value& value);
    boost::weak_ptr<OctServiceSubscription> service_subscription;

  protected:
    boost::shared_ptr<PipeSubscription<RR_INTRUSIVE_PTR<MessageElement> > > subscription;
};

class OctSubObjectSubscription : public RR_ENABLE_SHARED_FROM_THIS<OctSubObjectSubscription>
{
  public:
    OctSubObjectSubscription();
    void Init(const boost::shared_ptr<SubObjectSubscription>& subscription);
    int subobjectsubscriptionid;
    octave_value subsref(const octave_value& S);
    void subsasgn(const octave_value& S, const octave_value& value);
    void Close();

  protected:
    boost::shared_ptr<SubObjectSubscription> subscription;
    boost::mutex this_lock;
};

extern boost::recursive_mutex servicesubscriptions_lock;
extern int32_t serviceinfo2subscriptions_count;
extern std::map<int32_t, boost::shared_ptr<OctServiceInfo2Subscription> > serviceinfo2subscriptions;
extern int32_t servicesubscriptions_count;
extern std::map<int32_t, boost::shared_ptr<OctServiceSubscription> > servicesubscriptions;
extern int32_t wiresubscriptions_count;
extern std::map<int32_t, boost::shared_ptr<OctWireSubscription> > wiresubscriptions;
extern int32_t pipesubscriptions_count;
extern std::map<int32_t, boost::shared_ptr<OctPipeSubscription> > pipesubscriptions;
extern int32_t subobjectsubscriptions_count;
extern std::map<int32_t, boost::shared_ptr<OctSubObjectSubscription> > subobjectsubscriptions;

// filter / username / credentials may be undefined octave_value
octave_value SubscribeServiceInfo2(const octave_value& service_types, const octave_value& filter);
octave_value SubscribeServiceByType(const octave_value& service_types, const octave_value& filter);
octave_value SubscribeService(const octave_value& url, const octave_value& username, const octave_value& credentials);

// ---------------------------------------------------------------------------------------------
// Generators (rr_octave_generator.cc)
// ---------------------------------------------------------------------------------------------

class OctGeneratorClient : public virtual GeneratorClientBase, public RR_ENABLE_SHARED_FROM_THIS<OctGeneratorClient>
{
  public:
    OctGeneratorClient(const std::string& name, int32_t id, const RR_SHARED_PTR<ServiceStub>& stub,
                       const RR_SHARED_PTR<TypeDefinition>& return_type,
                       const RR_SHARED_PTR<TypeDefinition>& param_type);

    RR_SHARED_PTR<TypeDefinition> param_type;
    RR_SHARED_PTR<TypeDefinition> return_type;
    int32_t generatorid;

    octave_value subsref(const octave_value& S);
    void subsasgn(const octave_value& S, const octave_value& value);

    static std::string GetFunctionName(const octave_value& S);

    void EndAsyncNext(const RR_INTRUSIVE_PTR<MessageElement>&,
                      const RR_SHARED_PTR<RobotRaconteur::RobotRaconteurException>&, const OvPtr& handler,
                      const OvPtr& param);
    void EndAsyncClose(const RR_SHARED_PTR<RobotRaconteur::RobotRaconteurException>&, const OvPtr& handler,
                       const OvPtr& param);
};

octave_value CreateGeneratorClientOv(int32_t id);

extern boost::mutex generators_lock;
extern int32_t generators_count;
extern std::map<int32_t, boost::shared_ptr<OctGeneratorClient> > generators;
