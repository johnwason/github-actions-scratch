// Robot Raconteur native GNU Octave binding - memory clients
//
// Ported from the Robot Raconteur MATLAB MEX binding, Copyright 2011-2020 Wason Technology, LLC,
// Apache License 2.0.
//
// All functions in this file run on the interpreter thread (called from OctServiceStub::MemoryOp).
// The RR memory client base classes call UnpackReadResult/PackWriteRequest/GetBufferLength
// synchronously from ReadBase/WriteBase on the calling thread. The opaque void* buffers used by the
// pod and namedarray clients are C++ staging buffers (not octave_values), as in the MATLAB binding.

#include "rr_octave.h"

#include <boost/foreach.hpp>
#include <boost/range/numeric.hpp>
#include <boost/range/algorithm.hpp>

// ---------------------------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------------------------

// Check that buffer is an Octave array matching the RR element type exactly
static bool ov_matches_rr_type(const octave_value& b, DataTypes t)
{
    if (!b.is_defined())
        return false;
    switch (t)
    {
    case DataTypes_bool_t:
        return b.islogical();
    case DataTypes_cdouble_t:
        return b.is_double_type() && b.iscomplex();
    case DataTypes_csingle_t:
        return b.is_single_type() && b.iscomplex();
    default:
        break;
    }
    if (!b.isnumeric() || b.iscomplex() || b.islogical())
        return false;
    try
    {
        return ovClassToRRDataType(b) == t;
    }
    catch (std::exception&)
    {
        return false;
    }
}

static std::string mem_type_mismatch_message(DataTypes t)
{
    switch (t)
    {
    case DataTypes_bool_t:
        return "Memory data type mismatch, expecting logical";
    case DataTypes_cdouble_t:
        return "Memory data type mismatch, expecting complex double";
    case DataTypes_csingle_t:
        return "Memory data type mismatch, expecting complex single";
    default:
        return "Memory data type mismatch, expecting " + GetRRDataTypeString(t);
    }
}

// ---------------------------------------------------------------------------------------------
// OctArrayMemoryClientUtil
// ---------------------------------------------------------------------------------------------

template <typename T>
static bool OctArrayMemoryClientUtil_TryRead(const RR_SHARED_PTR<ArrayMemoryBase>& mem, uint64_t memorypos,
                                             uint64_t count, octave_value& out)
{
    RR_SHARED_PTR<ArrayMemory<T> > var = boost::dynamic_pointer_cast<ArrayMemory<T> >(mem);
    if (!var)
        return false;
    size_t count1 = boost::numeric_cast<size_t>(count);
    RR_INTRUSIVE_PTR<RRArray<T> > dat = AllocateRRArray<T>(count1);
    var->Read(memorypos, dat, 0, count);
    std::vector<size_t> dims(1, count1);
    out = GetOvFromRRArray(dat, dims);
    return true;
}

octave_value OctArrayMemoryClientUtil::Read(const RR_SHARED_PTR<ArrayMemoryBase>& mem, uint64_t memorypos,
                                            uint64_t count)
{
    octave_value o;
    if (OctArrayMemoryClientUtil_TryRead<int8_t>(mem, memorypos, count, o) ||
        OctArrayMemoryClientUtil_TryRead<uint8_t>(mem, memorypos, count, o) ||
        OctArrayMemoryClientUtil_TryRead<int16_t>(mem, memorypos, count, o) ||
        OctArrayMemoryClientUtil_TryRead<uint16_t>(mem, memorypos, count, o) ||
        OctArrayMemoryClientUtil_TryRead<int32_t>(mem, memorypos, count, o) ||
        OctArrayMemoryClientUtil_TryRead<uint32_t>(mem, memorypos, count, o) ||
        OctArrayMemoryClientUtil_TryRead<int64_t>(mem, memorypos, count, o) ||
        OctArrayMemoryClientUtil_TryRead<uint64_t>(mem, memorypos, count, o) ||
        OctArrayMemoryClientUtil_TryRead<double>(mem, memorypos, count, o) ||
        OctArrayMemoryClientUtil_TryRead<float>(mem, memorypos, count, o) ||
        OctArrayMemoryClientUtil_TryRead<rr_bool>(mem, memorypos, count, o) ||
        OctArrayMemoryClientUtil_TryRead<cdouble>(mem, memorypos, count, o) ||
        OctArrayMemoryClientUtil_TryRead<cfloat>(mem, memorypos, count, o))
    {
        return o;
    }

    throw InvalidArgumentException("Invalid memory data type");
}

template <typename T>
static bool OctArrayMemoryClientUtil_TryWrite(const RR_SHARED_PTR<ArrayMemoryBase>& mem, uint64_t memorypos,
                                              const octave_value& buffer, uint64_t bufferpos, uint64_t count)
{
    RR_SHARED_PTR<ArrayMemory<T> > var = boost::dynamic_pointer_cast<ArrayMemory<T> >(mem);
    if (!var)
        return false;
    DataTypes t = RRPrimUtil<T>::GetTypeID();
    if (!ov_matches_rr_type(buffer, t))
        throw InvalidArgumentException(mem_type_mismatch_message(t));
    RR_INTRUSIVE_PTR<RRArray<T> > dat = rr_cast<RRArray<T> >(GetRRArrayFromOv(buffer));
    var->Write(memorypos, dat, bufferpos, count);
    return true;
}

void OctArrayMemoryClientUtil::Write(const RR_SHARED_PTR<ArrayMemoryBase>& mem, uint64_t memorypos,
                                     const octave_value& buffer, uint64_t bufferpos, uint64_t count)
{
    if (!buffer.is_defined())
        throw InvalidArgumentException("Data for memory write must not be null");
    std::vector<size_t> dims = OvGetDims(buffer);
    if (dims.size() < 1)
        throw InvalidArgumentException("Invalid memory write dimensions");
    if (dims[0] != count)
        throw InvalidArgumentException("Subscripted assignment dimension mismatch.");
    for (size_t i = 1; i < dims.size(); i++)
        if (dims[i] != 1)
            throw InvalidArgumentException("Subscripted assignment dimension mismatch.");

    if (OctArrayMemoryClientUtil_TryWrite<int8_t>(mem, memorypos, buffer, bufferpos, count) ||
        OctArrayMemoryClientUtil_TryWrite<uint8_t>(mem, memorypos, buffer, bufferpos, count) ||
        OctArrayMemoryClientUtil_TryWrite<int16_t>(mem, memorypos, buffer, bufferpos, count) ||
        OctArrayMemoryClientUtil_TryWrite<uint16_t>(mem, memorypos, buffer, bufferpos, count) ||
        OctArrayMemoryClientUtil_TryWrite<int32_t>(mem, memorypos, buffer, bufferpos, count) ||
        OctArrayMemoryClientUtil_TryWrite<uint32_t>(mem, memorypos, buffer, bufferpos, count) ||
        OctArrayMemoryClientUtil_TryWrite<int64_t>(mem, memorypos, buffer, bufferpos, count) ||
        OctArrayMemoryClientUtil_TryWrite<uint64_t>(mem, memorypos, buffer, bufferpos, count) ||
        OctArrayMemoryClientUtil_TryWrite<double>(mem, memorypos, buffer, bufferpos, count) ||
        OctArrayMemoryClientUtil_TryWrite<float>(mem, memorypos, buffer, bufferpos, count) ||
        OctArrayMemoryClientUtil_TryWrite<rr_bool>(mem, memorypos, buffer, bufferpos, count) ||
        OctArrayMemoryClientUtil_TryWrite<cdouble>(mem, memorypos, buffer, bufferpos, count) ||
        OctArrayMemoryClientUtil_TryWrite<cfloat>(mem, memorypos, buffer, bufferpos, count))
    {
        return;
    }

    throw InvalidArgumentException("Invalid memory data type");
}

// ---------------------------------------------------------------------------------------------
// OctMultiDimArrayMemoryClientUtil
// ---------------------------------------------------------------------------------------------

template <typename T>
static bool OctMultiDimArrayMemoryClientUtil_TryRead(const RR_SHARED_PTR<MultiDimArrayMemoryBase>& mem,
                                                     const std::vector<uint64_t>& memorypos,
                                                     const std::vector<uint64_t>& count, size_t elems,
                                                     const std::vector<size_t>& dims, octave_value& out)
{
    RR_SHARED_PTR<MultiDimArrayMemory<T> > var = boost::dynamic_pointer_cast<MultiDimArrayMemory<T> >(mem);
    if (!var)
        return false;
    std::vector<uint64_t> bufferpos(count.size());
    std::fill(bufferpos.begin(), bufferpos.end(), 0);
    RR_INTRUSIVE_PTR<RRArray<T> > realdat = AllocateRRArray<T>(elems);
    RR_INTRUSIVE_PTR<RRMultiDimArray<T> > dat = AllocateRRMultiDimArray<T>(VectorToRRArray<uint32_t>(count), realdat);
    var->Read(memorypos, dat, bufferpos, count);
    out = GetOvFromRRArray(realdat, dims);
    return true;
}

octave_value OctMultiDimArrayMemoryClientUtil::Read(const RR_SHARED_PTR<MultiDimArrayMemoryBase>& mem,
                                                    const std::vector<uint64_t>& memorypos,
                                                    const std::vector<uint64_t>& count)
{
    size_t elems = 1;
    BOOST_FOREACH (const uint64_t& e, count)
    {
        elems *= boost::numeric_cast<size_t>(e);
    }

    std::vector<size_t> dims(count.size());
    for (size_t i = 0; i < count.size(); i++)
    {
        dims[i] = boost::numeric_cast<size_t>(count[i]);
    }

    octave_value o;
    if (OctMultiDimArrayMemoryClientUtil_TryRead<int8_t>(mem, memorypos, count, elems, dims, o) ||
        OctMultiDimArrayMemoryClientUtil_TryRead<uint8_t>(mem, memorypos, count, elems, dims, o) ||
        OctMultiDimArrayMemoryClientUtil_TryRead<int16_t>(mem, memorypos, count, elems, dims, o) ||
        OctMultiDimArrayMemoryClientUtil_TryRead<uint16_t>(mem, memorypos, count, elems, dims, o) ||
        OctMultiDimArrayMemoryClientUtil_TryRead<int32_t>(mem, memorypos, count, elems, dims, o) ||
        OctMultiDimArrayMemoryClientUtil_TryRead<uint32_t>(mem, memorypos, count, elems, dims, o) ||
        OctMultiDimArrayMemoryClientUtil_TryRead<int64_t>(mem, memorypos, count, elems, dims, o) ||
        OctMultiDimArrayMemoryClientUtil_TryRead<uint64_t>(mem, memorypos, count, elems, dims, o) ||
        OctMultiDimArrayMemoryClientUtil_TryRead<double>(mem, memorypos, count, elems, dims, o) ||
        OctMultiDimArrayMemoryClientUtil_TryRead<float>(mem, memorypos, count, elems, dims, o) ||
        OctMultiDimArrayMemoryClientUtil_TryRead<rr_bool>(mem, memorypos, count, elems, dims, o) ||
        OctMultiDimArrayMemoryClientUtil_TryRead<cdouble>(mem, memorypos, count, elems, dims, o) ||
        OctMultiDimArrayMemoryClientUtil_TryRead<cfloat>(mem, memorypos, count, elems, dims, o))
    {
        return o;
    }

    throw InvalidArgumentException("Invalid memory data type");
}

template <typename T>
static bool OctMultiDimArrayMemoryClientUtil_TryWrite(const RR_SHARED_PTR<MultiDimArrayMemoryBase>& mem,
                                                      const std::vector<uint64_t>& memorypos,
                                                      const octave_value& buffer,
                                                      const RR_INTRUSIVE_PTR<RRArray<uint32_t> >& arrdims,
                                                      const std::vector<uint64_t>& bufferpos,
                                                      const std::vector<uint64_t>& count)
{
    RR_SHARED_PTR<MultiDimArrayMemory<T> > var = boost::dynamic_pointer_cast<MultiDimArrayMemory<T> >(mem);
    if (!var)
        return false;
    DataTypes t = RRPrimUtil<T>::GetTypeID();
    if (!ov_matches_rr_type(buffer, t))
        throw InvalidArgumentException(mem_type_mismatch_message(t));
    RR_INTRUSIVE_PTR<RRMultiDimArray<T> > buffer2 =
        AllocateRRMultiDimArray<T>(arrdims, rr_cast<RRArray<T> >(GetRRArrayFromOv(buffer)));
    var->Write(memorypos, buffer2, bufferpos, count);
    return true;
}

void OctMultiDimArrayMemoryClientUtil::Write(const RR_SHARED_PTR<MultiDimArrayMemoryBase>& mem,
                                             const std::vector<uint64_t>& memorypos, const octave_value& buffer,
                                             const std::vector<uint64_t>& bufferpos,
                                             const std::vector<uint64_t>& count)
{
    if (!buffer.is_defined())
        throw InvalidArgumentException("Data for memory write must not be null");

    std::vector<size_t> dims = OvGetDims(buffer);
    size_t ndims = dims.size();
    RR_INTRUSIVE_PTR<RRArray<uint32_t> > arrdims = AllocateRRArray<uint32_t>(count.size());
    for (size_t i = 0; i < count.size(); i++)
    {
        if (i < ndims)
        {
            arrdims->data()[i] = boost::numeric_cast<uint32_t>(dims[i]);
        }
        else
        {
            if (count[i] != 1)
                throw InvalidArgumentException("Index out of range.");
            arrdims->data()[i] = 1;
        }
    }

    if (OctMultiDimArrayMemoryClientUtil_TryWrite<int8_t>(mem, memorypos, buffer, arrdims, bufferpos, count) ||
        OctMultiDimArrayMemoryClientUtil_TryWrite<uint8_t>(mem, memorypos, buffer, arrdims, bufferpos, count) ||
        OctMultiDimArrayMemoryClientUtil_TryWrite<int16_t>(mem, memorypos, buffer, arrdims, bufferpos, count) ||
        OctMultiDimArrayMemoryClientUtil_TryWrite<uint16_t>(mem, memorypos, buffer, arrdims, bufferpos, count) ||
        OctMultiDimArrayMemoryClientUtil_TryWrite<int32_t>(mem, memorypos, buffer, arrdims, bufferpos, count) ||
        OctMultiDimArrayMemoryClientUtil_TryWrite<uint32_t>(mem, memorypos, buffer, arrdims, bufferpos, count) ||
        OctMultiDimArrayMemoryClientUtil_TryWrite<int64_t>(mem, memorypos, buffer, arrdims, bufferpos, count) ||
        OctMultiDimArrayMemoryClientUtil_TryWrite<uint64_t>(mem, memorypos, buffer, arrdims, bufferpos, count) ||
        OctMultiDimArrayMemoryClientUtil_TryWrite<double>(mem, memorypos, buffer, arrdims, bufferpos, count) ||
        OctMultiDimArrayMemoryClientUtil_TryWrite<float>(mem, memorypos, buffer, arrdims, bufferpos, count) ||
        OctMultiDimArrayMemoryClientUtil_TryWrite<rr_bool>(mem, memorypos, buffer, arrdims, bufferpos, count) ||
        OctMultiDimArrayMemoryClientUtil_TryWrite<cdouble>(mem, memorypos, buffer, arrdims, bufferpos, count) ||
        OctMultiDimArrayMemoryClientUtil_TryWrite<cfloat>(mem, memorypos, buffer, arrdims, bufferpos, count))
    {
        return;
    }

    throw InvalidArgumentException("Invalid memory data type");
}

// ---------------------------------------------------------------------------------------------
// OctPodArrayMemoryClient
// ---------------------------------------------------------------------------------------------

OctPodArrayMemoryClient::OctPodArrayMemoryClient(const std::string& membername, const RR_SHARED_PTR<ServiceStub>& stub,
                                                 size_t element_size, MemberDefinition_Direction direction,
                                                 const RR_SHARED_PTR<TypeDefinition>& type)
    : ArrayMemoryClientBase(membername, stub, DataTypes_pod_t, element_size, direction)
{
    this->type = type;
}

octave_value OctPodArrayMemoryClient::Read(uint64_t memorypos, uint64_t bufferpos, uint64_t count)
{
    std::vector<RR_INTRUSIVE_PTR<MessageElement> > buffer(boost::numeric_cast<size_t>(count));
    ReadBase(memorypos, &buffer, bufferpos, count);
    RR_INTRUSIVE_PTR<MessageElementNestedElementList> o1 =
        CreateMessageElementNestedElementList(DataTypes_pod_array_t, type->TypeString, buffer);
    RR_INTRUSIVE_PTR<MessageElement> o = CreateMessageElement("value", o1);
    o->ElementTypeName = o1->TypeName;
    o->DataCount = o1->Elements.size();

    return UnpackMessageElementToOv_pod(o, type, this->GetStub());
}

void OctPodArrayMemoryClient::Write(uint64_t memorypos, const octave_value& buffer, uint64_t bufferpos,
                                    uint64_t count)
{
    if (!buffer.is_defined())
        throw NullValueException("Buffer must not be null");
    RR_INTRUSIVE_PTR<MessageElementNestedElementList> o1 = PackOvToMessageElement_pod(buffer, type, GetStub());
    WriteBase(memorypos, &o1->Elements, bufferpos, count);
}

uint64_t OctPodArrayMemoryClient::Length() { return ArrayMemoryClientBase::Length(); }

void OctPodArrayMemoryClient::UnpackReadResult(const RR_INTRUSIVE_PTR<MessageElementData>& res, void* buffer,
                                               uint64_t bufferpos, uint64_t count)
{
    RR_INTRUSIVE_PTR<MessageElementNestedElementList> res2 = rr_cast<MessageElementNestedElementList>(res);

    if (res2->Elements.size() != count)
    {
        throw InvalidOperationException("Invalid memory read return");
    }

    std::vector<RR_INTRUSIVE_PTR<MessageElement> >* buffer2 =
        static_cast<std::vector<RR_INTRUSIVE_PTR<MessageElement> >*>(buffer);
    for (size_t i = 0; i < count; i++)
    {
        buffer2->at(i + bufferpos) = res2->Elements.at(i);
    }
}

RR_INTRUSIVE_PTR<MessageElementData> OctPodArrayMemoryClient::PackWriteRequest(const void* buffer, uint64_t bufferpos,
                                                                               uint64_t count)
{
    const std::vector<RR_INTRUSIVE_PTR<MessageElement> >& buffer2 =
        *static_cast<const std::vector<RR_INTRUSIVE_PTR<MessageElement> >*>(buffer);
    std::vector<RR_INTRUSIVE_PTR<MessageElement> > o(boost::numeric_cast<size_t>(count));

    for (size_t i = 0; i < count; i++)
    {
        o.at(i) = buffer2.at(bufferpos + i);
    }

    std::vector<boost::shared_ptr<ServiceDefinition> > other_defs;
    return CreateMessageElementNestedElementList(
        DataTypes_pod_array_t,
        type->ResolveNamedType(other_defs, RobotRaconteurNode::sp(), GetStub())->ResolveQualifiedName(), o);
}

size_t OctPodArrayMemoryClient::GetBufferLength(const void* buffer)
{
    const std::vector<RR_INTRUSIVE_PTR<MessageElement> >& buffer2 =
        *static_cast<const std::vector<RR_INTRUSIVE_PTR<MessageElement> >*>(buffer);
    return buffer2.size();
}

DataTypes OctPodArrayMemoryClient::ElementTypeID() { return DataTypes_pod_t; }

// ---------------------------------------------------------------------------------------------
// OctPodMultiDimArrayMemoryClient
// ---------------------------------------------------------------------------------------------

OctPodMultiDimArrayMemoryClient::OctPodMultiDimArrayMemoryClient(const std::string& membername,
                                                                 const RR_SHARED_PTR<ServiceStub>& stub,
                                                                 size_t element_size,
                                                                 MemberDefinition_Direction direction,
                                                                 const RR_SHARED_PTR<TypeDefinition>& type)
    : MultiDimArrayMemoryClientBase(membername, stub, DataTypes_pod_t, element_size, direction)
{
    this->type = type;
}

struct OctPodMultiDimArrayMemoryClient_buffer
{
    std::vector<uint32_t> dims;
    std::vector<RR_INTRUSIVE_PTR<MessageElement> > buffer;
};

// Copy pod elements between the full buffer (a) and a transfer block (b), renumbering the
// elements when they move to a different index (pod arrays require element number == index)
static void OctPodMultiDimArrayMemoryClient_CopyElements(const std::vector<RR_INTRUSIVE_PTR<MessageElement> >& src,
                                                         std::vector<RR_INTRUSIVE_PTR<MessageElement> >& dest,
                                                         const std::vector<uint32_t>& buffer_dims,
                                                         const std::vector<uint64_t>& bufferpos,
                                                         const std::vector<uint64_t>& count, bool buffer_to_block)
{
    std::vector<uint32_t> zero_dims(count.size());
    std::vector<uint32_t> bufferpos1 = detail::ConvertVectorType<uint32_t>(bufferpos);
    std::vector<uint32_t> count1 = detail::ConvertVectorType<uint32_t>(count);

    // NOLINTNEXTLINE(readability-suspicious-call-argument)
    RR_SHARED_PTR<detail::MultiDimArray_CalculateCopyIndicesIter> iter =
        // NOLINTNEXTLINE(readability-suspicious-call-argument)
        detail::MultiDimArray_CalculateCopyIndicesBeginIter(buffer_dims, bufferpos1, count1, zero_dims, count1);

    uint32_t len = 0;
    uint32_t indexa = 0;
    uint32_t indexb = 0;

    while (iter->Next(indexa, indexb, len))
    {
        for (uint32_t j = 0; j < len; j++)
        {
            uint32_t src_i = buffer_to_block ? (indexa + j) : (indexb + j);
            uint32_t dest_i = buffer_to_block ? (indexb + j) : (indexa + j);
            RR_INTRUSIVE_PTR<MessageElement> el = src.at(src_i);
            if (src_i != dest_i)
            {
                el = ShallowCopyMessageElement(el);
                MessageElement_SetElementNumber(el, boost::numeric_cast<int32_t>(dest_i));
            }
            dest.at(dest_i) = el;
        }
    }
}

octave_value OctPodMultiDimArrayMemoryClient::Read(const std::vector<uint64_t>& memorypos,
                                                   const std::vector<uint64_t>& bufferpos,
                                                   const std::vector<uint64_t>& count)
{
    uint64_t elemcount = boost::accumulate(count, static_cast<uint64_t>(1), std::multiplies<uint64_t>());

    OctPodMultiDimArrayMemoryClient_buffer buffer;
    buffer.dims = detail::ConvertVectorType<uint32_t>(count);
    buffer.buffer.resize(boost::numeric_cast<size_t>(elemcount));

    ReadBase(memorypos, &buffer, bufferpos, count);

    std::vector<size_t> ov_dims = detail::ConvertVectorType<size_t>(count);

    RR_INTRUSIVE_PTR<MessageElement> m = CreateMessageElement(
        "array", CreateMessageElementNestedElementList(DataTypes_pod_array_t, type->TypeString, buffer.buffer));

    octave_value ov_buffer = UnpackMessageElementToOv_pod(m, type, GetStub());

    dim_vector dv = OvMakeDims(ov_dims);
    if (dv.numel() != ov_buffer.numel())
    {
        throw DataTypeException("Dimensions mismatch for pod multidimarray");
    }

    return ov_buffer.reshape(dv);
}

void OctPodMultiDimArrayMemoryClient::Write(const std::vector<uint64_t>& memorypos, const octave_value& buffer,
                                            const std::vector<uint64_t>& bufferpos,
                                            const std::vector<uint64_t>& count)
{
    if (!buffer.is_defined())
        throw NullValueException("Buffer must not be null");
    RR_INTRUSIVE_PTR<MessageElementNestedElementList> buffer2 = PackOvToMessageElement_pod(buffer, type, GetStub());
    OctPodMultiDimArrayMemoryClient_buffer buffer3;
    buffer3.dims = detail::ConvertVectorType<uint32_t>(count);
    buffer3.buffer = buffer2->Elements;
    WriteBase(memorypos, &buffer3, bufferpos, count);
}

std::vector<uint64_t> OctPodMultiDimArrayMemoryClient::Dimensions()
{
    return MultiDimArrayMemoryClientBase::Dimensions();
}

uint64_t OctPodMultiDimArrayMemoryClient::DimCount() { return MultiDimArrayMemoryClientBase::DimCount(); }

DataTypes OctPodMultiDimArrayMemoryClient::ElementTypeID() { return DataTypes_pod_t; }

void OctPodMultiDimArrayMemoryClient::UnpackReadResult(const RR_INTRUSIVE_PTR<MessageElementData>& res, void* buffer,
                                                       const std::vector<uint64_t>& bufferpos,
                                                       const std::vector<uint64_t>& count, uint64_t elemcount)
{
    RR_INTRUSIVE_PTR<MessageElementNestedElementList> res2 = rr_cast<MessageElementNestedElementList>(res);
    std::vector<uint64_t> dims =
        RRArrayToVector<uint64_t>(MessageElement::FindElement(res2->Elements, "dims")->CastData<RRArray<uint32_t> >());

    RR_INTRUSIVE_PTR<MessageElementNestedElementList> array =
        MessageElement::FindElement(res2->Elements, "array")->CastDataToNestedList(DataTypes_pod_array_t);

    if (!array || array->Elements.size() != elemcount)
    {
        throw InvalidOperationException("Invalid memory read return");
    }

    if (!boost::range::equal(count, dims))
    {
        throw InvalidOperationException("Invalid memory read return");
    }

    if (count.empty())
        throw InvalidOperationException("Invalid read operation");

    OctPodMultiDimArrayMemoryClient_buffer* buffer2 = static_cast<OctPodMultiDimArrayMemoryClient_buffer*>(buffer);

    OctPodMultiDimArrayMemoryClient_CopyElements(array->Elements, buffer2->buffer, buffer2->dims, bufferpos, count,
                                                 false);
}

RR_INTRUSIVE_PTR<MessageElementData> OctPodMultiDimArrayMemoryClient::PackWriteRequest(
    const void* buffer, const std::vector<uint64_t>& bufferpos, const std::vector<uint64_t>& count, uint64_t elemcount)
{
    const OctPodMultiDimArrayMemoryClient_buffer* buffer2 =
        static_cast<const OctPodMultiDimArrayMemoryClient_buffer*>(buffer);

    std::vector<RR_INTRUSIVE_PTR<MessageElement> > buffer3(boost::numeric_cast<size_t>(elemcount));
    OctPodMultiDimArrayMemoryClient_CopyElements(buffer2->buffer, buffer3, buffer2->dims, bufferpos, count, true);

    std::vector<boost::shared_ptr<ServiceDefinition> > other_defs;
    std::string qualified_name =
        type->ResolveNamedType(other_defs, RobotRaconteurNode::sp(), GetStub())->ResolveQualifiedName();
    RR_INTRUSIVE_PTR<MessageElementNestedElementList> buffer4 =
        CreateMessageElementNestedElementList(DataTypes_pod_array_t, qualified_name, buffer3);
    std::vector<RR_INTRUSIVE_PTR<MessageElement> > buffer5;
    buffer5.push_back(CreateMessageElement("dims", VectorToRRArray<uint32_t>(count)));
    buffer5.push_back(CreateMessageElement("array", buffer4));
    return CreateMessageElementNestedElementList(DataTypes_pod_multidimarray_t, qualified_name, buffer5);
}

// ---------------------------------------------------------------------------------------------
// OctNamedArrayMemoryClient
// ---------------------------------------------------------------------------------------------

OctNamedArrayMemoryClient::OctNamedArrayMemoryClient(const std::string& membername,
                                                     const RR_SHARED_PTR<ServiceStub>& stub,
                                                     boost::tuple<DataTypes, size_t> array_info,
                                                     MemberDefinition_Direction direction,
                                                     const RR_SHARED_PTR<TypeDefinition>& type)
    : ArrayMemoryClientBase(membername, stub, DataTypes_namedarray_t,
                            RRArrayElementSize(array_info.get<0>()) * array_info.get<1>(), direction)
{
    array_elementtype = DataTypes_void_t;
    array_elementcount = 0;
    this->type = type;
    boost::tie(this->array_elementtype, this->array_elementcount) = array_info;
    type_string = type->ResolveNamedType()->ResolveQualifiedName();
}

octave_value OctNamedArrayMemoryClient::Read(uint64_t memorypos, uint64_t bufferpos, uint64_t count)
{
    RR_INTRUSIVE_PTR<RRBaseArray> buffer =
        AllocateRRArrayByType(array_elementtype, boost::numeric_cast<size_t>(count * array_elementcount));
    ReadBase(memorypos, &buffer, bufferpos, count);
    std::vector<RR_INTRUSIVE_PTR<MessageElement> > o2;
    o2.push_back(CreateMessageElement("array", buffer));
    RR_INTRUSIVE_PTR<MessageElementNestedElementList> o1 =
        CreateMessageElementNestedElementList(DataTypes_namedarray_array_t, type->TypeString, o2);
    RR_INTRUSIVE_PTR<MessageElement> o = CreateMessageElement("value", o1);
    o->ElementTypeName = o1->TypeName;
    o->DataCount = o1->Elements.size();

    return UnpackMessageElementToOv(o, type, this->GetStub());
}

void OctNamedArrayMemoryClient::Write(uint64_t memorypos, const octave_value& buffer, uint64_t bufferpos,
                                      uint64_t count)
{
    if (!buffer.is_defined())
        throw NullValueException("Buffer must not be null");
    if (static_cast<size_t>(buffer.rows()) != array_elementcount)
        throw InvalidArgumentException("Invalid shape for namedarray memory");
    if (buffer.ndims() != 2)
        throw InvalidArgumentException("Invalid shape for namedarray memory");
    RR_INTRUSIVE_PTR<RRBaseArray> buffer1 = GetRRArrayFromOv(buffer);
    if (buffer1->GetTypeID() != array_elementtype)
        throw InvalidArgumentException("Memory data type mismatch, expecting " +
                                       GetRRDataTypeString(array_elementtype));
    WriteBase(memorypos, &buffer1, bufferpos, count);
}

uint64_t OctNamedArrayMemoryClient::Length() { return ArrayMemoryClientBase::Length(); }

void OctNamedArrayMemoryClient::UnpackReadResult(const RR_INTRUSIVE_PTR<MessageElementData>& res, void* buffer,
                                                 uint64_t bufferpos, uint64_t count)
{
    RR_INTRUSIVE_PTR<MessageElementNestedElementList> res2 = rr_cast<MessageElementNestedElementList>(res);
    if (res2->TypeName != type_string)
        throw DataTypeException("Data type mismatch");
    RR_INTRUSIVE_PTR<RRBaseArray> res3 = MessageElement::FindElement(res2->Elements, "array")->CastData<RRBaseArray>();
    if (!res3)
        throw DataTypeException("Data type mismatch");
    if (res3->size() != count * array_elementcount)
        throw InvalidOperationException("Invalid memory read return");
    if (res3->GetTypeID() != array_elementtype)
        throw InvalidOperationException("Invalid memory read return");

    RR_INTRUSIVE_PTR<RRBaseArray>* buffer2 = static_cast<RR_INTRUSIVE_PTR<RRBaseArray>*>(buffer);
    memcpy(((uint8_t*)(*buffer2)->void_ptr()) + (bufferpos * element_size), res3->void_ptr(), count * element_size);
}

RR_INTRUSIVE_PTR<MessageElementData> OctNamedArrayMemoryClient::PackWriteRequest(const void* buffer, uint64_t bufferpos,
                                                                                 uint64_t count)
{
    RR_INTRUSIVE_PTR<RRBaseArray> buffer2 = *static_cast<const RR_INTRUSIVE_PTR<RRBaseArray>*>(buffer);
    RR_INTRUSIVE_PTR<RRBaseArray> o1 =
        AllocateRRArrayByType(array_elementtype, boost::numeric_cast<size_t>(count * array_elementcount));

    memcpy(o1->void_ptr(), ((uint8_t*)(buffer2)->void_ptr()) + (bufferpos * element_size), count * element_size);

    std::vector<RR_INTRUSIVE_PTR<MessageElement> > o2;
    o2.push_back(CreateMessageElement("array", o1));

    return CreateMessageElementNestedElementList(DataTypes_namedarray_array_t, type_string, o2);
}

size_t OctNamedArrayMemoryClient::GetBufferLength(const void* buffer)
{
    // The buffer passed to WriteBase is an RR_INTRUSIVE_PTR<RRBaseArray> holding
    // array_elementcount elements per namedarray element
    const RR_INTRUSIVE_PTR<RRBaseArray>& buffer2 = *static_cast<const RR_INTRUSIVE_PTR<RRBaseArray>*>(buffer);
    if (!buffer2 || array_elementcount == 0)
        return 0;
    return buffer2->size() / array_elementcount;
}

DataTypes OctNamedArrayMemoryClient::ElementTypeID() { return DataTypes_namedarray_t; }

// ---------------------------------------------------------------------------------------------
// OctNamedMultiDimArrayMemoryClient
// ---------------------------------------------------------------------------------------------

struct OctNamedMultiDimArrayMemoryClient_buffer
{
    std::vector<uint32_t> dims;
    RR_INTRUSIVE_PTR<RRBaseArray> buffer;
};

OctNamedMultiDimArrayMemoryClient::OctNamedMultiDimArrayMemoryClient(const std::string& membername,
                                                                     const RR_SHARED_PTR<ServiceStub>& stub,
                                                                     boost::tuple<DataTypes, size_t> array_info,
                                                                     MemberDefinition_Direction direction,
                                                                     const RR_SHARED_PTR<TypeDefinition>& type)
    : MultiDimArrayMemoryClientBase(membername, stub, DataTypes_namedarray_t,
                                    RRArrayElementSize(array_info.get<0>()) * array_info.get<1>(), direction)
{
    array_elementtype = DataTypes_void_t;
    array_elementcount = 0;
    this->type = type;
    boost::tie(this->array_elementtype, this->array_elementcount) = array_info;
    type_string = type->ResolveNamedType()->ResolveQualifiedName();
}

octave_value OctNamedMultiDimArrayMemoryClient::Read(const std::vector<uint64_t>& memorypos,
                                                     const std::vector<uint64_t>& bufferpos,
                                                     const std::vector<uint64_t>& count)
{
    uint64_t elemcount =
        boost::accumulate(count, static_cast<uint64_t>(1), std::multiplies<uint64_t>()) * array_elementcount;

    OctNamedMultiDimArrayMemoryClient_buffer buffer;
    buffer.dims = detail::ConvertVectorType<uint32_t>(count);
    buffer.buffer = AllocateRRArrayByType(array_elementtype, boost::numeric_cast<size_t>(elemcount));

    ReadBase(memorypos, &buffer, bufferpos, count);

    std::vector<size_t> ov_dims = detail::ConvertVectorType<size_t>(count);
    ov_dims.insert(ov_dims.begin(), array_elementcount);
    return GetOvFromRRArray(buffer.buffer, ov_dims);
}

void OctNamedMultiDimArrayMemoryClient::Write(const std::vector<uint64_t>& memorypos, const octave_value& buffer,
                                              const std::vector<uint64_t>& bufferpos,
                                              const std::vector<uint64_t>& count)
{
    if (!buffer.is_defined())
        throw NullValueException("Buffer must not be null");
    if (static_cast<size_t>(buffer.rows()) != array_elementcount)
        throw InvalidArgumentException("Invalid namedarray shape");
    std::vector<size_t> ov_dims = OvGetDims(buffer);
    if (ov_dims.size() > (count.size() + 1))
        throw InvalidArgumentException("Invalid namedarray assignment dimensions");
    for (size_t i = 0; i < count.size(); i++)
    {
        if (i + 1 < ov_dims.size())
        {
            if (ov_dims[i + 1] != (count.at(i)))
                throw InvalidArgumentException("Invalid namedarray assignment dimensions");
        }
        else
        {
            if (count.at(i) != 1)
                throw InvalidArgumentException("Invalid namedarray assignment dimensions");
        }
    }

    RR_INTRUSIVE_PTR<RRBaseArray> buffer2 = GetRRArrayFromOv(buffer);
    if (buffer2->GetTypeID() != array_elementtype)
        throw InvalidArgumentException("Memory data type mismatch, expecting " +
                                       GetRRDataTypeString(array_elementtype));
    OctNamedMultiDimArrayMemoryClient_buffer buffer3;
    buffer3.dims = detail::ConvertVectorType<uint32_t>(count);
    buffer3.buffer = buffer2;

    WriteBase(memorypos, &buffer3, bufferpos, count);
}

std::vector<uint64_t> OctNamedMultiDimArrayMemoryClient::Dimensions()
{
    return MultiDimArrayMemoryClientBase::Dimensions();
}

uint64_t OctNamedMultiDimArrayMemoryClient::DimCount() { return MultiDimArrayMemoryClientBase::DimCount(); }

DataTypes OctNamedMultiDimArrayMemoryClient::ElementTypeID() { return DataTypes_namedarray_t; }

void OctNamedMultiDimArrayMemoryClient::UnpackReadResult(const RR_INTRUSIVE_PTR<MessageElementData>& res, void* buffer,
                                                         const std::vector<uint64_t>& bufferpos,
                                                         const std::vector<uint64_t>& count, uint64_t elemcount)
{
    RR_UNUSED(elemcount);
    RR_INTRUSIVE_PTR<MessageElementNestedElementList> res2 = rr_cast<MessageElementNestedElementList>(res);
    std::vector<uint64_t> dims =
        RRArrayToVector<uint64_t>(MessageElement::FindElement(res2->Elements, "dims")->CastData<RRArray<uint32_t> >());

    RR_INTRUSIVE_PTR<MessageElementNestedElementList> array =
        MessageElement::FindElement(res2->Elements, "array")->CastDataToNestedList(DataTypes_namedarray_array_t);

    if (!array || array->Elements.size() != 1)
    {
        throw InvalidOperationException("Invalid memory read return");
    }

    if (!boost::range::equal(count, dims))
    {
        throw InvalidOperationException("Invalid memory read return");
    }

    if (count.empty())
        throw InvalidOperationException("Invalid read operation");

    if (array->TypeName != type_string)
        throw InvalidOperationException("Invalid memory read return");

    RR_INTRUSIVE_PTR<RRBaseArray> rr_array =
        MessageElement::FindElement(array->Elements, "array")->CastData<RRBaseArray>();

    if (!rr_array)
        throw InvalidOperationException("Invalid memory read return");
    if (rr_array->GetTypeID() != array_elementtype)
        throw InvalidOperationException("Invalid memory read return");
    uint64_t count_elems = boost::accumulate(count, static_cast<uint64_t>(1), std::multiplies<uint64_t>());
    if (rr_array->size() != count_elems * array_elementcount)
        throw InvalidOperationException("Invalid memory read return");

    OctNamedMultiDimArrayMemoryClient_buffer* buffer3 = static_cast<OctNamedMultiDimArrayMemoryClient_buffer*>(buffer);
    std::vector<uint32_t>& mema_dims = buffer3->dims;

    std::vector<uint32_t> zero_dims(count.size());
    std::vector<uint32_t> bufferpos1 = detail::ConvertVectorType<uint32_t>(bufferpos);
    std::vector<uint32_t> count1 = detail::ConvertVectorType<uint32_t>(count);

    // NOLINTNEXTLINE(readability-suspicious-call-argument)
    RR_SHARED_PTR<detail::MultiDimArray_CalculateCopyIndicesIter> iter =
        // NOLINTNEXTLINE(readability-suspicious-call-argument)
        detail::MultiDimArray_CalculateCopyIndicesBeginIter(mema_dims, bufferpos1, count1, zero_dims, count1);

    uint32_t len = 0;
    uint32_t indexa = 0;
    uint32_t indexb = 0;

    while (iter->Next(indexa, indexb, len))
    {
        memcpy((((uint8_t*)buffer3->buffer->void_ptr()) + indexa * element_size),
               (((uint8_t*)rr_array->void_ptr()) + indexb * element_size), len * element_size);
    }
}

RR_INTRUSIVE_PTR<MessageElementData> OctNamedMultiDimArrayMemoryClient::PackWriteRequest(
    const void* buffer, const std::vector<uint64_t>& bufferpos, const std::vector<uint64_t>& count, uint64_t elemcount)
{
    const OctNamedMultiDimArrayMemoryClient_buffer* buffer1 =
        static_cast<const OctNamedMultiDimArrayMemoryClient_buffer*>(buffer);
    RR_INTRUSIVE_PTR<RRBaseArray> buffer2 = buffer1->buffer;

    RR_INTRUSIVE_PTR<RRBaseArray> buffer3 =
        AllocateRRArrayByType(array_elementtype, boost::numeric_cast<size_t>(elemcount * array_elementcount));

    const std::vector<uint32_t>& mema_dims = buffer1->dims;
    std::vector<uint32_t> zero_dims(count.size());
    std::vector<uint32_t> bufferpos1 = detail::ConvertVectorType<uint32_t>(bufferpos);
    std::vector<uint32_t> count1 = detail::ConvertVectorType<uint32_t>(count);

    // NOLINTNEXTLINE(readability-suspicious-call-argument)
    RR_SHARED_PTR<detail::MultiDimArray_CalculateCopyIndicesIter> iter =
        // NOLINTNEXTLINE(readability-suspicious-call-argument)
        detail::MultiDimArray_CalculateCopyIndicesBeginIter(mema_dims, bufferpos1, count1, zero_dims, count1);

    uint32_t len = 0;
    uint32_t indexa = 0;
    uint32_t indexb = 0;

    while (iter->Next(indexa, indexb, len))
    {
        memcpy((((uint8_t*)buffer3->void_ptr()) + indexb * element_size),
               (((uint8_t*)buffer2->void_ptr()) + indexa * element_size), len * element_size);
    }

    std::vector<RR_INTRUSIVE_PTR<MessageElement> > buffer4;
    buffer4.push_back(CreateMessageElement("array", buffer3));
    RR_INTRUSIVE_PTR<MessageElementNestedElementList> buffer5 =
        CreateMessageElementNestedElementList(DataTypes_namedarray_array_t, type_string, buffer4);
    std::vector<RR_INTRUSIVE_PTR<MessageElement> > buffer6;
    buffer6.push_back(CreateMessageElement("dims", VectorToRRArray<uint32_t>(count)));
    buffer6.push_back(CreateMessageElement("array", buffer5));
    return CreateMessageElementNestedElementList(DataTypes_namedarray_multidimarray_t, type_string, buffer6);
}
