// Robot Raconteur native GNU Octave binding - data conversion
//
// Ported from the Robot Raconteur MATLAB MEX binding, Copyright 2011-2020 Wason Technology, LLC,
// Apache License 2.0.

#include "rr_octave.h"

#include <boost/algorithm/string.hpp>
#include <boost/foreach.hpp>
#include <boost/range/numeric.hpp>
#include <boost/range/algorithm.hpp>

// Octave integer wrappers and std::complex must be layout compatible with the RR element types
// so bulk copies are valid
static_assert(sizeof(octave_int8) == 1, "octave_int8 size");
static_assert(sizeof(octave_uint8) == 1, "octave_uint8 size");
static_assert(sizeof(octave_int16) == 2, "octave_int16 size");
static_assert(sizeof(octave_uint16) == 2, "octave_uint16 size");
static_assert(sizeof(octave_int32) == 4, "octave_int32 size");
static_assert(sizeof(octave_uint32) == 4, "octave_uint32 size");
static_assert(sizeof(octave_int64) == 8, "octave_int64 size");
static_assert(sizeof(octave_uint64) == 8, "octave_uint64 size");
static_assert(sizeof(Complex) == sizeof(cdouble), "Complex size");
static_assert(sizeof(FloatComplex) == sizeof(cfloat), "FloatComplex size");

// ---------------------------------------------------------------------------------------------
// Numeric arrays
// ---------------------------------------------------------------------------------------------

DataTypes ovClassToRRDataType(const octave_value& v)
{
    if (!v.is_defined())
        throw DataTypeException("Not a numeric data type");
    if (v.is_double_type())
        return DataTypes_double_t;
    if (v.is_single_type())
        return DataTypes_single_t;
    if (v.is_int8_type())
        return DataTypes_int8_t;
    if (v.is_uint8_type())
        return DataTypes_uint8_t;
    if (v.is_int16_type())
        return DataTypes_int16_t;
    if (v.is_uint16_type())
        return DataTypes_uint16_t;
    if (v.is_int32_type())
        return DataTypes_int32_t;
    if (v.is_uint32_type())
        return DataTypes_uint32_t;
    if (v.is_int64_type())
        return DataTypes_int64_t;
    if (v.is_uint64_type())
        return DataTypes_uint64_t;
    throw DataTypeException("Not a numeric data type");
}

template <typename RRT, typename OA>
static RR_INTRUSIVE_PTR<RRBaseArray> CopyOctaveArrayToRR(const OA& a)
{
    size_t n = static_cast<size_t>(a.numel());
    RR_INTRUSIVE_PTR<RRArray<RRT> > r = AllocateRRArray<RRT>(n);
    if (n > 0)
    {
        memcpy(r->data(), a.data(), n * sizeof(RRT));
    }
    return r;
}

RR_INTRUSIVE_PTR<RRBaseArray> GetRRArrayFromOv(const octave_value& v)
{
    if (!v.is_defined())
        throw DataTypeException("Invalid numeric type");
    if (v.issparse())
        throw DataTypeException("Sparse arrays are not supported");

    if (v.islogical())
    {
        boolNDArray b = v.bool_array_value();
        size_t n = static_cast<size_t>(b.numel());
        RR_INTRUSIVE_PTR<RRArray<rr_bool> > bool_array = AllocateRRArray<rr_bool>(n);
        const bool* bd = b.data();
        for (size_t i = 0; i < n; i++)
        {
            (*bool_array)[i] = bd[i] ? 1 : 0;
        }
        return bool_array;
    }

    if (v.iscomplex())
    {
        if (v.is_double_type())
            return CopyOctaveArrayToRR<cdouble>(v.complex_array_value());
        if (v.is_single_type())
            return CopyOctaveArrayToRR<cfloat>(v.float_complex_array_value());
        throw DataTypeException("Invalid complex type, must be double or single");
    }

    if (v.is_double_type())
        return CopyOctaveArrayToRR<double>(v.array_value());
    if (v.is_single_type())
        return CopyOctaveArrayToRR<float>(v.float_array_value());
    if (v.is_int8_type())
        return CopyOctaveArrayToRR<int8_t>(v.int8_array_value());
    if (v.is_uint8_type())
        return CopyOctaveArrayToRR<uint8_t>(v.uint8_array_value());
    if (v.is_int16_type())
        return CopyOctaveArrayToRR<int16_t>(v.int16_array_value());
    if (v.is_uint16_type())
        return CopyOctaveArrayToRR<uint16_t>(v.uint16_array_value());
    if (v.is_int32_type())
        return CopyOctaveArrayToRR<int32_t>(v.int32_array_value());
    if (v.is_uint32_type())
        return CopyOctaveArrayToRR<uint32_t>(v.uint32_array_value());
    if (v.is_int64_type())
        return CopyOctaveArrayToRR<int64_t>(v.int64_array_value());
    if (v.is_uint64_type())
        return CopyOctaveArrayToRR<uint64_t>(v.uint64_array_value());

    throw DataTypeException("Invalid numeric type");
}

template <typename RRT, typename OA>
static octave_value CopyRRArrayToOctave(const RR_INTRUSIVE_PTR<RRBaseArray>& array_, const dim_vector& dv)
{
    OA a(dv);
    size_t n = array_->size();
    if (n > 0)
    {
        memcpy(a.fortran_vec(), array_->void_ptr(), n * sizeof(RRT));
    }
    return octave_value(a);
}

octave_value GetOvFromRRArray(const RR_INTRUSIVE_PTR<RRBaseArray>& array_, std::vector<size_t> dims)
{
    if (!array_)
        throw DataTypeException("Null array");

    if (dims.empty())
    {
        dims.push_back(array_->size());
    }

    size_t count = 1;
    for (size_t i = 0; i < dims.size(); i++)
    {
        count *= dims[i];
    }

    if (count != array_->size())
        throw InvalidArgumentException("Dimension element count mismatch");

    dim_vector dv = OvMakeDims(dims);

    switch (array_->GetTypeID())
    {
    case DataTypes_double_t:
        return CopyRRArrayToOctave<double, NDArray>(array_, dv);
    case DataTypes_single_t:
        return CopyRRArrayToOctave<float, FloatNDArray>(array_, dv);
    case DataTypes_int8_t:
        return CopyRRArrayToOctave<int8_t, int8NDArray>(array_, dv);
    case DataTypes_uint8_t:
        return CopyRRArrayToOctave<uint8_t, uint8NDArray>(array_, dv);
    case DataTypes_int16_t:
        return CopyRRArrayToOctave<int16_t, int16NDArray>(array_, dv);
    case DataTypes_uint16_t:
        return CopyRRArrayToOctave<uint16_t, uint16NDArray>(array_, dv);
    case DataTypes_int32_t:
        return CopyRRArrayToOctave<int32_t, int32NDArray>(array_, dv);
    case DataTypes_uint32_t:
        return CopyRRArrayToOctave<uint32_t, uint32NDArray>(array_, dv);
    case DataTypes_int64_t:
        return CopyRRArrayToOctave<int64_t, int64NDArray>(array_, dv);
    case DataTypes_uint64_t:
        return CopyRRArrayToOctave<uint64_t, uint64NDArray>(array_, dv);
    case DataTypes_cdouble_t:
        return CopyRRArrayToOctave<cdouble, ComplexNDArray>(array_, dv);
    case DataTypes_csingle_t:
        return CopyRRArrayToOctave<cfloat, FloatComplexNDArray>(array_, dv);
    case DataTypes_bool_t: {
        RR_INTRUSIVE_PTR<RRArray<rr_bool> > bool_array = rr_cast<RRArray<rr_bool> >(array_);
        boolNDArray b(dv);
        bool* bd = b.fortran_vec();
        for (size_t i = 0; i < count; i++)
        {
            bd[i] = (*bool_array)[i] != 0;
        }
        return octave_value(b);
    }
    default:
        throw DataTypeException("Invalid Robot Raconteur data type");
    }
}

// Octave narrows complex arrays with zero imaginary parts to real arrays. Promote real
// double/single arrays when a complex type is expected.
static RR_INTRUSIVE_PTR<RRBaseArray> GetRRArrayFromOvAs(const octave_value& v, DataTypes expected)
{
    if (!v.iscomplex() && !v.islogical())
    {
        if (expected == DataTypes_cdouble_t && v.is_double_type())
            return CopyOctaveArrayToRR<cdouble>(v.complex_array_value());
        if (expected == DataTypes_csingle_t && v.is_single_type())
            return CopyOctaveArrayToRR<cfloat>(v.float_complex_array_value());
    }
    return GetRRArrayFromOv(v);
}

// ---------------------------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------------------------

static std::vector<size_t> ov_dims(const octave_value& v) { return OvGetDims(v); }

static octave_value ov_reshape(const octave_value& v, const std::vector<size_t>& dims)
{
    dim_vector dv = OvMakeDims(dims);
    if (dv.numel() != v.numel())
        throw DataTypeException("Dimensions mismatch");
    return v.reshape(dv);
}

static octave_value ov_field(const octave_map& m, octave_idx_type i, const std::string& name, bool& found)
{
    if (!m.isfield(name))
    {
        found = false;
        return octave_value();
    }
    found = true;
    return m.contents(name)(i);
}

static int32_t ov_map_int32_key(const octave_value& key)
{
    if (!key.is_defined() || !(key.isnumeric()) || key.iscomplex() || key.numel() != 1)
        throw DataTypeException("Key must be scaler int32");
    if (key.is_int32_type())
        return key.int32_array_value()(0).value();
    // Octave containers.Map with numeric keys may return double keys; accept integer values
    double d = key.array_value()(0);
    if (d != std::floor(d) || d < std::numeric_limits<int32_t>::min() || d > std::numeric_limits<int32_t>::max())
        throw DataTypeException("Key must be scaler int32");
    return static_cast<int32_t>(d);
}

static int32_t element_index(const RR_INTRUSIVE_PTR<MessageElement>& el, const char* err)
{
    if (el->ElementFlags & MessageElementFlags_ELEMENT_NUMBER)
    {
        return el->ElementNumber;
    }
    else if (el->ElementFlags & MessageElementFlags_ELEMENT_NAME_STR)
    {
        return boost::lexical_cast<int32_t>(el->ElementName.str());
    }
    throw DataTypeException(err);
}

// ---------------------------------------------------------------------------------------------
// Pack
// ---------------------------------------------------------------------------------------------

class FieldLevelTracker
{
  public:
    std::vector<std::string> field_name;
    std::vector<RR_SHARED_PTR<TypeDefinition> > field_type;

    void push_field_level(const std::string& new_var, const RR_SHARED_PTR<TypeDefinition>& new_type)
    {
        field_name.push_back(new_var);
        field_type.push_back(new_type);
    }

    void pop_field_level()
    {
        field_name.pop_back();
        field_type.pop_back();
    }

    boost::tuple<std::string, RR_SHARED_PTR<TypeDefinition> > get_current_field()
    {
        if (field_name.empty())
        {
            return boost::make_tuple("**internal error**", RR_SHARED_PTR<TypeDefinition>());
        }

        std::string name = boost::join(field_name, ".");
        boost::replace_all(name, ".[", "[");
        RR_SHARED_PTR<TypeDefinition> type = field_type.back();

        return boost::make_tuple(name, type);
    }

    std::string get_exception_message(const std::string& msg)
    {
        boost::tuple<std::string, RR_SHARED_PTR<TypeDefinition> > f = get_current_field();

        std::string msg2 = msg + " for field \"" + f.get<0>() + "\"";
        if (f.get<1>())
        {
            RR_SHARED_PTR<TypeDefinition> f2 = f.get<1>()->Clone();
            if (f2->Type == DataTypes_namedtype_t)
            {
                try
                {
                    f2->TypeString = f.get<1>()->ResolveNamedType()->ResolveQualifiedName();
                }
                catch (std::exception&)
                {}
            }
            std::vector<std::string> f_split;
            std::string f2_str = f2->ToString();
            boost::split(f_split, f2_str, boost::is_any_of(" \t"), boost::token_compress_on);
            msg2 += " expected Robot Raconteur type \"" + f_split.at(0) + "\"";
        }

        return msg2;
    }
};

static void check_null_allowed(const boost::shared_ptr<TypeDefinition>& tdef, const RR_SHARED_PTR<ServiceStub>& stub)
{
    if (tdef && (tdef->ContainerType == DataTypes_ContainerTypes_none))
    {
        std::vector<RR_SHARED_PTR<ServiceDefinition> > empty_defs;
        if (IsTypeNumeric(tdef->Type))
        {
            throw DataTypeException("Scalars and arrays must not be null");
        }
        if (tdef->Type == DataTypes_string_t)
        {
            throw DataTypeException("Strings must not be null");
        }

        if (tdef->Type == DataTypes_namedtype_t)
        {
            DataTypes tdef_namedtype = tdef->ResolveNamedType(empty_defs, RobotRaconteurNode::sp(), stub)->RRDataType();
            if (tdef_namedtype == DataTypes_pod_t)
            {
                throw DataTypeException("Pods must not be null");
            }
            if (tdef_namedtype == DataTypes_namedarray_t)
            {
                throw DataTypeException("NamedArrays must not be null");
            }
            if (tdef_namedtype == DataTypes_enum_t)
            {
                throw DataTypeException("Enums must not be null");
            }
        }
    }
}

class PackOvToMessageElementImpl : public FieldLevelTracker
{
  public:
    RR_INTRUSIVE_PTR<MessageElementNestedElementList> PackOvToMessageElement_pod(
        const octave_value& pm, const boost::shared_ptr<TypeDefinition>& type1, const boost::shared_ptr<ServiceStub>& obj)
    {
        if (!pm.is_defined() || !pm.isstruct())
            throw DataTypeException("Octave structure expected");

        size_t pm_numel = static_cast<size_t>(pm.numel());

        if (type1->Type != DataTypes_varvalue_t && type1->ArrayType == DataTypes_ArrayTypes_none && pm_numel != 1)
        {
            throw DataTypeException("Scalar expected");
        }
        else
        {
            int32_t c = boost::accumulate(type1->ArrayLength, 1, std::multiplies<int32_t>());
            if (!type1->ArrayLength.empty() && c != 0)
            {
                if (type1->ArrayVarLength)
                {
                    if (pm_numel > static_cast<size_t>(c))
                    {
                        throw DataTypeException("Array dimension mismatch");
                    }
                }
                else
                {
                    if (pm_numel != static_cast<size_t>(c))
                    {
                        throw DataTypeException("Array dimension mismatch");
                    }
                }
            }
        }

        std::vector<RR_SHARED_PTR<ServiceDefinition> > empty_defs;
        boost::shared_ptr<ServiceEntryDefinition> struct_def = RR_DYNAMIC_POINTER_CAST<ServiceEntryDefinition>(
            type1->ResolveNamedType(empty_defs, RobotRaconteurNode::sp(), obj));
        if (!struct_def)
            throw DataTypeException("Invalid pod data type");
        if (struct_def->EntryType != DataTypes_pod_t)
            throw DataTypeException("Invalid pod data type");
        std::string typestr2 = struct_def->ResolveQualifiedName();

        std::vector<RR_INTRUSIVE_PTR<MessageElement> > ret;

        octave_map pm_map = pm.map_value();

        RR_SHARED_PTR<TypeDefinition> type2 = type1->Clone();
        type2->RemoveArray();

        for (size_t i = 0; i < pm_numel; i++)
        {
            push_field_level("[" + boost::lexical_cast<std::string>(i) + "]", type2);
            std::vector<RR_INTRUSIVE_PTR<MessageElement> > m_struct;
            BOOST_FOREACH (const boost::shared_ptr<MemberDefinition>& m_def, struct_def->Members)
            {
                boost::shared_ptr<PropertyDefinition> p_def = boost::dynamic_pointer_cast<PropertyDefinition>(m_def);
                if (!p_def)
                    throw ServiceException("Invalid structure definition: " + typestr2);

                push_field_level(p_def->Name, p_def->Type);

                bool found = false;
                octave_value field_data = ov_field(pm_map, static_cast<octave_idx_type>(i), p_def->Name, found);

                if (!found)
                    throw DataTypeException("Structure field not found");

                RR_SHARED_PTR<TypeDefinition> p_def2_type = p_def->Type;
                RR_INTRUSIVE_PTR<MessageElement> el;
                if (p_def2_type->ArrayType == DataTypes_ArrayTypes_multidimarray)
                {
                    size_t elem_size = 1;

                    std::vector<int> dims2 = p_def2_type->ArrayLength;
                    if (p_def->Type->Type == DataTypes_namedtype_t)
                    {
                        RR_SHARED_PTR<NamedTypeDefinition> nt =
                            p_def->Type->ResolveNamedType(empty_defs, RobotRaconteurNode::sp(), obj);
                        if (nt->RRDataType() == DataTypes_namedarray_t)
                        {
                            RR_SHARED_PTR<ServiceEntryDefinition> namedarray_def = rr_cast<ServiceEntryDefinition>(nt);
                            boost::tuple<DataTypes, size_t> namedarray_info = GetNamedArrayElementTypeAndCount(
                                namedarray_def, empty_defs, RobotRaconteurNode::sp(), obj);

                            dims2.insert(dims2.begin(), (int)namedarray_info.get<1>());
                            elem_size = namedarray_info.get<1>();
                        }
                    }

                    std::vector<size_t> dims = ov_dims(field_data);
                    // Octave always reports at least 2 dimensions; allow a trailing singleton for 1-D types
                    if (dims2.size() == 1 && dims.size() == 2 && dims[1] == 1)
                        dims.resize(1);
                    if (dims.size() != dims2.size())
                        throw DataTypeException("Array dimension mismatch");
                    for (size_t j = 0; j < dims.size(); j++)
                    {
                        if (dims[j] != static_cast<size_t>(dims2[j]))
                            throw DataTypeException("Array dimension mismatch");
                    }

                    p_def2_type = RR_MAKE_SHARED<TypeDefinition>();
                    p_def->Type->CopyTo(*p_def2_type);
                    int32_t c = boost::accumulate(dims2, 1, std::multiplies<int32_t>());
                    p_def2_type->ArrayLength.clear();
                    p_def2_type->ArrayLength.push_back(boost::numeric_cast<int32_t>(c / elem_size));
                    p_def2_type->ArrayType = DataTypes_ArrayTypes_array;
                    p_def2_type->ArrayVarLength = false;

                    std::vector<size_t> flat_dims;
                    if (elem_size == 1)
                    {
                        flat_dims.push_back(c);
                    }
                    else
                    {
                        flat_dims.push_back(elem_size);
                        flat_dims.push_back(c / elem_size);
                    }
                    octave_value field_data2 = ov_reshape(field_data, flat_dims);
                    el = PackOvToMessageElement(field_data2, p_def2_type, obj, false);
                }
                else
                {
                    el = PackOvToMessageElement(field_data, p_def2_type, obj, false);
                }

                el->ElementName = p_def->Name;
                m_struct.push_back(el);

                pop_field_level();
            }

            RR_INTRUSIVE_PTR<MessageElement> el2 =
                CreateMessageElement("", CreateMessageElementNestedElementList(DataTypes_pod_t, "", m_struct));
            el2->ElementFlags &= ~MessageElementFlags_ELEMENT_NAME_STR;
            el2->ElementFlags |= MessageElementFlags_ELEMENT_NUMBER;
            el2->ElementNumber = boost::numeric_cast<int32_t>(i);

            ret.push_back(el2);
            pop_field_level();
        }

        return CreateMessageElementNestedElementList(DataTypes_pod_array_t, typestr2, ret);
    }

    RR_INTRUSIVE_PTR<MessageElement> PackOvToMessageElement(const octave_value& pm,
                                                            const boost::shared_ptr<TypeDefinition>& tdef,
                                                            const RR_SHARED_PTR<ServiceStub>& stub,
                                                            bool allow_null = true)
    {
        if (!pm.is_defined())
            throw DataTypeException("Value is undefined");

        if (OvIsMissing(pm) && allow_null)
        {
            check_null_allowed(tdef, stub);
            return CreateMessageElement(tdef->Name, RR_INTRUSIVE_PTR<MessageElementData>());
        }

        if (tdef->Type == DataTypes_varvalue_t && tdef->ContainerType == DataTypes_ContainerTypes_none)
        {
            if (pm.class_name() != "RobotRaconteurVarValue")
            {
                throw DataTypeException("varvalue types must use RobotRaconteurVarValue");
            }

            octave_value ovdata = OvGetProperty(pm, "data");
            if (!ovdata.is_defined())
            {
                throw DataTypeException("Invalid RobotRaconteurVarValue");
            }
            std::string datatype = ovToString(OvGetProperty(pm, "datatype"));

            boost::shared_ptr<TypeDefinition> tdef2 = boost::make_shared<TypeDefinition>();
            tdef2->FromString(datatype);
            tdef2->Name = tdef->Name;
            tdef2->member = tdef->member;

            return PackOvToMessageElement(ovdata, tdef2, stub);
        }

        if (tdef->ContainerType == DataTypes_ContainerTypes_map_int32 ||
            tdef->ContainerType == DataTypes_ContainerTypes_map_string)
        {
            boost::shared_ptr<TypeDefinition> tdef2 = tdef->Clone();
            tdef2->RemoveContainers();

            if (pm.class_name() != "containers.Map")
                throw DataTypeException("Expected object of containers.Map");

            Cell keys;
            Cell values;
            OvMapKeysValues(pm, keys, values);

            std::vector<RR_INTRUSIVE_PTR<MessageElement> > mapelems;

            for (octave_idx_type i = 0; i < keys.numel(); i++)
            {
                octave_value key = keys(i);
                octave_value data = values(i);

                if (ovIsString(key))
                {
                    push_field_level("[\"" + ovToString(key) + "\"]", tdef2);
                }
                else if (key.isnumeric() && key.numel() == 1)
                {
                    int32_t elemkey = ov_map_int32_key(key);
                    push_field_level("[" + boost::lexical_cast<std::string>(elemkey) + "]", tdef2);
                }
                else
                {
                    throw DataTypeException("Key must be scaler int32 or string");
                }
                RR_INTRUSIVE_PTR<MessageElement> me = PackOvToMessageElement(data, tdef2, stub);

                if (tdef->ContainerType == DataTypes_ContainerTypes_map_int32)
                {
                    int32_t elemkey = ov_map_int32_key(key);
                    me->ElementName = "";
                    me->ElementNumber = elemkey;
                    me->ElementFlags &= ~MessageElementFlags_ELEMENT_NAME_STR;
                    me->ElementFlags |= MessageElementFlags_ELEMENT_NUMBER;
                }
                else
                {
                    if (!ovIsString(key))
                        throw DataTypeException("Key must be string");
                    me->ElementName = ovToString(key);
                }

                mapelems.push_back(me);

                pop_field_level();
            }

            if (tdef->ContainerType == DataTypes_ContainerTypes_map_int32)
            {
                return CreateMessageElement(tdef->Name,
                                            CreateMessageElementNestedElementList(DataTypes_vector_t, "", mapelems));
            }
            else
            {
                return CreateMessageElement(tdef->Name,
                                            CreateMessageElementNestedElementList(DataTypes_dictionary_t, "", mapelems));
            }
        }

        if (tdef->ContainerType == DataTypes_ContainerTypes_list)
        {
            boost::shared_ptr<TypeDefinition> tdef2 = tdef->Clone();
            tdef2->RemoveContainers();

            if (!pm.iscell())
                throw DataTypeException("Argument is not a list type (must be cell vector)");
            std::vector<size_t> dims1 = ov_dims(pm);
            if (pm.numel() > 0)
            {
                for (size_t i = 1; i < dims1.size(); i++)
                {
                    if (dims1[i] != 1)
                        throw DataTypeException("List types must be single dimensional column vector");
                }
            }

            Cell c = pm.cell_value();
            size_t elementcount = pm.numel() > 0 ? dims1[0] : 0;

            std::vector<RR_INTRUSIVE_PTR<MessageElement> > mapelems;

            for (size_t i = 0; i < elementcount; i++)
            {
                push_field_level("[" + boost::lexical_cast<std::string>(i) + "]", tdef2);

                octave_value v = c(static_cast<octave_idx_type>(i));

                RR_INTRUSIVE_PTR<MessageElement> me = PackOvToMessageElement(v, tdef2, stub);
                me->ElementName = "";
                me->ElementNumber = boost::numeric_cast<int32_t>(i);
                me->ElementFlags &= ~MessageElementFlags_ELEMENT_NAME_STR;
                me->ElementFlags |= MessageElementFlags_ELEMENT_NUMBER;

                mapelems.push_back(me);

                pop_field_level();
            }

            return CreateMessageElement(tdef->Name,
                                        CreateMessageElementNestedElementList(DataTypes_list_t, "", mapelems));
        }

        if (IsTypeNumeric(tdef->Type) && tdef->ArrayType != DataTypes_ArrayTypes_multidimarray)
        {
            if (!(pm.isnumeric() || pm.islogical()))
                throw DataTypeException("Column vector expected");

            std::vector<size_t> dims = ov_dims(pm);
            if (pm.numel() > 0)
            {
                for (size_t i = 1; i < dims.size(); i++)
                {
                    if (dims[i] != 1)
                        throw DataTypeException("Column vector expected");
                }
            }

            if (tdef->ArrayType == DataTypes_ArrayTypes_none && (pm.numel() != 1))
                throw DataTypeException("Scalar number expected");

            if (tdef->ArrayType == DataTypes_ArrayTypes_array && !tdef->ArrayVarLength)
            {
                if (static_cast<size_t>(tdef->ArrayLength.at(0)) != static_cast<size_t>(pm.numel()))
                    throw DataTypeException("Column vector expected with length " +
                                            boost::lexical_cast<std::string>(tdef->ArrayLength.at(0)));
            }

            RR_INTRUSIVE_PTR<RRBaseArray> o1 = GetRRArrayFromOvAs(pm, tdef->Type);
            if (o1->GetTypeID() != tdef->Type)
                throw DataTypeException("Numeric array type mismatch");
            if ((tdef->ArrayType != DataTypes_ArrayTypes_none) && tdef->ArrayLength.at(0) != 0)
            {
                if (tdef->ArrayVarLength)
                {
                    if (o1->size() > static_cast<size_t>(tdef->ArrayLength.at(0)))
                        throw DataTypeException("Array exceeds maximum length");
                }
                else
                {
                    if (o1->size() != static_cast<size_t>(tdef->ArrayLength.at(0)))
                        throw DataTypeException("Array length mismatch");
                }
            }
            return CreateMessageElement(tdef->Name, o1);
        }

        if (IsTypeNumeric(tdef->Type) && tdef->ArrayType == DataTypes_ArrayTypes_multidimarray)
        {
            if (!(pm.isnumeric() || pm.islogical()))
                throw DataTypeException("Column vector expected");

            std::vector<size_t> dims = ov_dims(pm);

            if (!tdef->ArrayVarLength)
            {
                if (pm.iscomplex() && !(tdef->Type == DataTypes_cdouble_t || tdef->Type == DataTypes_csingle_t))
                    throw DataTypeException("Array must not be complex");
                if (tdef->ArrayLength.size() == 1 && dims.size() == 2 && dims[1] == 1)
                    dims.resize(1);
                if (dims.size() != tdef->ArrayLength.size())
                    throw DataTypeException("Array dimension mismatch");
                for (size_t i = 0; i < dims.size(); i++)
                {
                    if (dims.at(i) != static_cast<size_t>(tdef->ArrayLength.at(i)))
                        throw DataTypeException("Array dimension mismatch");
                }
            }

            std::vector<RR_INTRUSIVE_PTR<MessageElement> > multidimvec;

            multidimvec.push_back(CreateMessageElement("dims", VectorToRRArray<uint32_t>(dims)));

            RR_INTRUSIVE_PTR<RRBaseArray> array1 = GetRRArrayFromOvAs(pm, tdef->Type);

            multidimvec.push_back(CreateMessageElement("array", array1));

            if (array1->GetTypeID() != tdef->Type)
                throw DataTypeException("Array type mismatch");

            return CreateMessageElement(
                tdef->Name, CreateMessageElementNestedElementList(DataTypes_multidimarray_t, "", multidimvec));
        }

        if (tdef->Type == DataTypes_string_t)
        {
            if (!ovIsString(pm))
                throw DataTypeException("String expected");

            RR_INTRUSIVE_PTR<RRArray<char> > str = ovToStringRRArray(pm);
            return CreateMessageElement(tdef->Name, str);
        }

        if (tdef->Type == DataTypes_namedtype_t)
        {
            std::vector<RR_SHARED_PTR<ServiceDefinition> > empty_defs;
            RR_SHARED_PTR<NamedTypeDefinition> nt = tdef->ResolveNamedType(empty_defs, RobotRaconteurNode::sp(), stub);
            switch (nt->RRDataType())
            {
            case DataTypes_structure_t: {
                if (!pm.isstruct())
                    throw DataTypeException("Structure expected");
                if (pm.numel() != 1)
                    throw DataTypeException("Scalar structure expected");

                octave_map pm_map = pm.map_value();

                std::vector<RR_INTRUSIVE_PTR<MessageElement> > structvec;
                RR_SHARED_PTR<ServiceEntryDefinition> d = rr_cast<ServiceEntryDefinition>(nt);
                RR_SHARED_PTR<ServiceDefinition> def = d->ServiceDefinition_.lock();
                if (!def)
                    throw InternalErrorException("Internal type error");

                BOOST_FOREACH (boost::shared_ptr<MemberDefinition>& e, d->Members)
                {
                    boost::shared_ptr<PropertyDefinition> p = rr_cast<PropertyDefinition>(e);

                    bool found = false;
                    octave_value data = ov_field(pm_map, 0, p->Name, found);

                    if (!found)
                        throw DataTypeException("Structure field \"" + p->Name + "\" not found");

                    push_field_level(p->Name, p->Type);

                    RR_INTRUSIVE_PTR<MessageElement> mdata = PackOvToMessageElement(data, p->Type, stub);
                    mdata->ElementName = p->Name;
                    structvec.push_back(mdata);

                    pop_field_level();
                }
                return CreateMessageElement(
                    tdef->Name,
                    CreateMessageElementNestedElementList(DataTypes_structure_t, def->Name + "." + nt->Name, structvec));
            }
            case DataTypes_enum_t: {
                return CreateMessageElement(tdef->Name, ScalarToRRArray<int32_t>(GetInt32Scalar(pm)));
            }
            case DataTypes_pod_t: {
                if (tdef->ArrayType == DataTypes_ArrayTypes_multidimarray)
                {
                    std::vector<RR_INTRUSIVE_PTR<MessageElement> > map_vec;

                    if (!pm.isstruct())
                        throw DataTypeException("Invalid PodMultidimArray");

                    std::vector<size_t> dims = ov_dims(pm);

                    if (!tdef->ArrayVarLength)
                    {
                        if (tdef->ArrayLength.size() == 1 && dims.size() == 2 && dims[1] == 1)
                            dims.resize(1);
                        if (dims.size() != tdef->ArrayLength.size())
                            throw DataTypeException("Array dimension mismatch");
                        for (size_t i = 0; i < dims.size(); i++)
                        {
                            if (dims.at(i) != static_cast<size_t>(tdef->ArrayLength.at(i)))
                                throw DataTypeException("Array dimension mismatch");
                        }
                    }

                    map_vec.push_back(CreateMessageElement("dims", VectorToRRArray<uint32_t>(dims)));

                    boost::shared_ptr<TypeDefinition> array_type = boost::make_shared<TypeDefinition>();
                    tdef->CopyTo(*array_type);
                    array_type->ArrayType = DataTypes_ArrayTypes_array;
                    array_type->ArrayLength.clear();
                    array_type->ArrayVarLength = true;
                    array_type->Name = "array";

                    map_vec.push_back(
                        CreateMessageElement("array", PackOvToMessageElement_pod(pm, array_type, stub)));

                    RR_INTRUSIVE_PTR<MessageElementNestedElementList> mm = CreateMessageElementNestedElementList(
                        DataTypes_pod_multidimarray_t, tdef->ResolveNamedType()->ResolveQualifiedName(), map_vec);

                    return CreateMessageElement(tdef->Name, mm);
                }
                else
                {
                    return CreateMessageElement(tdef->Name, PackOvToMessageElement_pod(pm, tdef, stub));
                }
            }
            case DataTypes_namedarray_t: {
                RR_SHARED_PTR<ServiceEntryDefinition> namedarray_def = rr_cast<ServiceEntryDefinition>(nt);
                boost::tuple<DataTypes, size_t> namedarray_info =
                    GetNamedArrayElementTypeAndCount(namedarray_def, empty_defs, RobotRaconteurNode::sp(), stub);

                if (!pm.isnumeric() || pm.iscomplex() || namedarray_info.get<0>() != ovClassToRRDataType(pm))
                {
                    // complex namedarrays
                    if (!(pm.iscomplex() && ((namedarray_info.get<0>() == DataTypes_cdouble_t && pm.is_double_type()) ||
                                             (namedarray_info.get<0>() == DataTypes_csingle_t && pm.is_single_type()))))
                    {
                        throw DataTypeException("Invalid namedarray data type");
                    }
                }

                std::vector<size_t> dims = ov_dims(pm);
                if (dims.size() < 1)
                    throw DataTypeException("Invalid namedarray data type");
                if (pm.numel() > 0)
                {
                    if (dims.at(0) != namedarray_info.get<1>())
                        throw DataTypeException("Invalid namedarray data size");
                }

                switch (tdef->ArrayType)
                {
                case DataTypes_ArrayTypes_none: {
                    for (size_t i = 1; i < dims.size(); i++)
                    {
                        if (dims.at(i) != 1)
                            throw DataTypeException("Invalid namedarray data size");
                    }

                    std::vector<RR_INTRUSIVE_PTR<MessageElement> > o1;
                    o1.push_back(CreateMessageElement("array", GetRRArrayFromOv(pm)));
                    RR_INTRUSIVE_PTR<MessageElementNestedElementList> o2 = CreateMessageElementNestedElementList(
                        DataTypes_namedarray_array_t, tdef->ResolveNamedType()->ResolveQualifiedName(), o1);
                    return CreateMessageElement(tdef->Name, o2);
                }
                case DataTypes_ArrayTypes_array: {
                    if (dims.size() > 1)
                    {
                        if (!tdef->ArrayVarLength && static_cast<size_t>(tdef->ArrayLength.at(0)) != dims.at(1))
                            throw DataTypeException("Invalid namedarray length");
                        if (tdef->ArrayVarLength && tdef->ArrayLength.at(0) != 0 &&
                            static_cast<size_t>(tdef->ArrayLength.at(0)) < dims.at(1))
                            throw DataTypeException("Invalid namedarray length");
                    }

                    if (pm.numel() > 0)
                    {
                        for (size_t i = 2; i < dims.size(); i++)
                        {
                            if (dims.at(i) != 1)
                                throw DataTypeException("Invalid namedarray data size");
                        }
                    }

                    std::vector<RR_INTRUSIVE_PTR<MessageElement> > o1;
                    o1.push_back(CreateMessageElement("array", GetRRArrayFromOv(pm)));
                    RR_INTRUSIVE_PTR<MessageElementNestedElementList> o2 = CreateMessageElementNestedElementList(
                        DataTypes_namedarray_array_t, tdef->ResolveNamedType()->ResolveQualifiedName(), o1);
                    return CreateMessageElement(tdef->Name, o2);
                }
                case DataTypes_ArrayTypes_multidimarray: {
                    if (!tdef->ArrayVarLength)
                    {
                        std::vector<size_t> dims_c = dims;
                        if (tdef->ArrayLength.size() == 1 && dims_c.size() == 3 && dims_c[2] == 1)
                            dims_c.resize(2);
                        if (dims_c.size() != (tdef->ArrayLength.size() + 1))
                            throw DataTypeException("Invalid namedarray data size");
                        for (size_t i = 1; i < dims_c.size(); i++)
                        {
                            if (dims_c.at(i) != static_cast<size_t>(tdef->ArrayLength.at(i - 1)))
                                throw DataTypeException("Invalid namedarray data size");
                        }
                    }

                    std::vector<RR_INTRUSIVE_PTR<MessageElement> > o1;
                    o1.push_back(CreateMessageElement("array", GetRRArrayFromOv(pm)));
                    RR_INTRUSIVE_PTR<MessageElementNestedElementList> o2 = CreateMessageElementNestedElementList(
                        DataTypes_namedarray_array_t, tdef->ResolveNamedType()->ResolveQualifiedName(), o1);

                    std::vector<RR_INTRUSIVE_PTR<MessageElement> > o3;
                    RR_INTRUSIVE_PTR<RRArray<uint32_t> > rr_dims = AllocateRRArray<uint32_t>(dims.size() - 1);
                    for (size_t i = 0; i < rr_dims->size(); i++)
                    {
                        (*rr_dims)[i] = boost::numeric_cast<uint32_t>(dims.at(i + 1));
                    }
                    o3.push_back(CreateMessageElement("dims", rr_dims));
                    o3.push_back(CreateMessageElement("array", o2));
                    RR_INTRUSIVE_PTR<MessageElementNestedElementList> o4 = CreateMessageElementNestedElementList(
                        DataTypes_namedarray_multidimarray_t, tdef->ResolveNamedType()->ResolveQualifiedName(), o3);
                    return CreateMessageElement(tdef->Name, o4);
                }
                default:
                    throw DataTypeException("Invalid namedarray type");
                }
            }
            default:
                throw DataTypeException("Unknown named type id");
            }
        }

        throw DataTypeException("Unknown data type");
    }
};

RR_INTRUSIVE_PTR<MessageElement> PackOvToMessageElement(const octave_value& pm,
                                                        const boost::shared_ptr<TypeDefinition>& tdef,
                                                        const RR_SHARED_PTR<ServiceStub>& stub, bool allow_null)
{
    PackOvToMessageElementImpl p;
    if (tdef)
    {
        p.push_field_level(tdef->Name, tdef);
    }
    else
    {
        p.push_field_level("value", RR_SHARED_PTR<TypeDefinition>());
    }
    try
    {
        return p.PackOvToMessageElement(pm, tdef, stub, allow_null);
    }
    catch (DataTypeException& e)
    {
        e.Message = p.get_exception_message(e.Message);
        throw;
    }
    catch (InvalidArgumentException& e)
    {
        e.Message = p.get_exception_message(e.Message);
        throw;
    }
}

RR_INTRUSIVE_PTR<MessageElementNestedElementList> PackOvToMessageElement_pod(
    const octave_value& pm, const boost::shared_ptr<TypeDefinition>& type1, const boost::shared_ptr<ServiceStub>& obj)
{
    PackOvToMessageElementImpl p;
    if (type1)
    {
        p.push_field_level(type1->Name, type1);
    }
    else
    {
        p.push_field_level("value", RR_SHARED_PTR<TypeDefinition>());
    }
    try
    {
        return p.PackOvToMessageElement_pod(pm, type1, obj);
    }
    catch (DataTypeException& e)
    {
        e.Message = p.get_exception_message(e.Message);
        throw;
    }
    catch (InvalidArgumentException& e)
    {
        e.Message = p.get_exception_message(e.Message);
        throw;
    }
}

// ---------------------------------------------------------------------------------------------
// Unpack
// ---------------------------------------------------------------------------------------------

static octave_value make_varvalue(const octave_value& data, const std::string& datatype)
{
    octave_value_list a;
    a(0) = data;
    a(1) = octave_value(datatype);
    return OvCallConstructor("RobotRaconteurVarValue", a);
}

class UnpackMessageElementToOvImpl : public FieldLevelTracker
{
  public:
    octave_value UnpackMessageElementToOv_pod(const RR_INTRUSIVE_PTR<MessageElement>& element,
                                              const boost::shared_ptr<TypeDefinition>& type1,
                                              const boost::shared_ptr<ServiceStub>& stub)
    {
        if (!type1)
            throw DataTypeException("Invalid pod type");

        std::vector<boost::shared_ptr<ServiceDefinition> > other_defs;
        boost::shared_ptr<ServiceEntryDefinition> struct_def =
            rr_cast<ServiceEntryDefinition>(type1->ResolveNamedType(other_defs, RobotRaconteurNode::sp(), stub));
        if (!struct_def)
            throw DataTypeException("Invalid pod type");

        RR_INTRUSIVE_PTR<MessageElementNestedElementList> l = element->CastDataToNestedList(DataTypes_pod_array_t);
        if (!l)
            throw DataTypeException("Invalid pod array");

        RR_SHARED_PTR<TypeDefinition> type2;

        {
            int32_t c = boost::accumulate(type1->ArrayLength, 1, std::multiplies<int32_t>());
            if (!type1->ArrayLength.empty() && c != 0)
            {
                if (type1->ArrayVarLength)
                {
                    if (l->Elements.size() > static_cast<size_t>(c))
                    {
                        throw DataTypeException("Array dimension mismatch");
                    }
                }
                else
                {
                    if (l->Elements.size() != static_cast<size_t>(c))
                    {
                        throw DataTypeException("Array dimension mismatch");
                    }
                }
            }

            if (type1->ArrayType == DataTypes_ArrayTypes_none)
            {
                if (l->Elements.size() != 1)
                    throw DataTypeException("Expected scalar");
            }

            type2 = type1->Clone();
            type2->RemoveArray();
        }

        octave_idx_type n = static_cast<octave_idx_type>(l->Elements.size());
        dim_vector dv(n, 1);

        // One Cell per field, in member order
        std::vector<Cell> field_cells(struct_def->Members.size(), Cell(dv));

        std::vector<RR_SHARED_PTR<ServiceDefinition> > empty_defs;

        for (octave_idx_type i = 0; i < n; i++)
        {
            push_field_level("[" + boost::lexical_cast<std::string>(i) + "]", type2);

            RR_INTRUSIVE_PTR<MessageElement>& el1 = l->Elements[i];

            if (element_index(el1, "Invalid pod array") != i)
                throw DataTypeException("Invalid pod array");

            RR_INTRUSIVE_PTR<MessageElementNestedElementList> s = el1->CastDataToNestedList(DataTypes_pod_t);
            if (!s)
                throw DataTypeException("Invalid pod array");

            size_t fieldnumber = 0;
            BOOST_FOREACH (const boost::shared_ptr<MemberDefinition>& m, struct_def->Members)
            {
                boost::shared_ptr<PropertyDefinition> p = rr_cast<PropertyDefinition>(m);

                push_field_level(p->Name, p->Type);

                RR_INTRUSIVE_PTR<MessageElement> el = MessageElement::FindElement(s->Elements, p->Name);

                RR_SHARED_PTR<TypeDefinition> p1 = p->Type;
                if (p->Type->ArrayType == DataTypes_ArrayTypes_multidimarray)
                {
                    p1 = RR_MAKE_SHARED<TypeDefinition>();
                    p->Type->CopyTo(*p1);
                    int32_t c = boost::accumulate(p1->ArrayLength, 1, std::multiplies<int32_t>());
                    p1->ArrayLength.clear();
                    p1->ArrayLength.push_back(c);
                    p1->ArrayType = DataTypes_ArrayTypes_array;
                    p1->ArrayVarLength = false;
                }

                bool is_pod_field = false;
                if (p1->Type == DataTypes_namedtype_t)
                {
                    if (p1->ResolveNamedType(empty_defs, RobotRaconteurNode::sp(), stub)->RRDataType() ==
                        DataTypes_pod_t)
                    {
                        is_pod_field = true;
                    }
                }

                octave_value el1v;
                if (is_pod_field)
                {
                    el1v = UnpackMessageElementToOv_pod(el, p1, stub);
                    if (p->Type->ArrayType == DataTypes_ArrayTypes_multidimarray && !p->Type->ArrayLength.empty())
                    {
                        std::vector<size_t> mw_dims;
                        BOOST_FOREACH (int32_t d, p->Type->ArrayLength)
                            mw_dims.push_back((size_t)d);
                        el1v = ov_reshape(el1v, mw_dims);
                    }
                }
                else
                {
                    el1v = UnpackMessageElementToOv(el, p1, stub);
                    if (p->Type->ArrayType == DataTypes_ArrayTypes_multidimarray && !p->Type->ArrayLength.empty())
                    {
                        std::vector<size_t> mw_dims;
                        if (p->Type->Type == DataTypes_namedtype_t)
                        {
                            RR_SHARED_PTR<NamedTypeDefinition> nt =
                                p->Type->ResolveNamedType(empty_defs, RobotRaconteurNode::sp(), stub);
                            if (nt->RRDataType() == DataTypes_namedarray_t)
                            {
                                RR_SHARED_PTR<ServiceEntryDefinition> namedarray_def =
                                    rr_cast<ServiceEntryDefinition>(nt);
                                boost::tuple<DataTypes, size_t> namedarray_info = GetNamedArrayElementTypeAndCount(
                                    namedarray_def, empty_defs, RobotRaconteurNode::sp(), stub);
                                mw_dims.push_back(namedarray_info.get<1>());
                            }
                        }

                        BOOST_FOREACH (int32_t d, p->Type->ArrayLength)
                            mw_dims.push_back((size_t)d);
                        el1v = ov_reshape(el1v, mw_dims);
                    }
                }
                field_cells[fieldnumber](i) = el1v;
                fieldnumber++;

                pop_field_level();
            }

            pop_field_level();
        }

        octave_map a(dv);
        for (size_t j = 0; j < struct_def->Members.size(); j++)
        {
            a.assign(struct_def->Members[j]->Name, field_cells[j]);
        }

        return octave_value(a);
    }

    octave_value UnpackMessageElementToOv(const RR_INTRUSIVE_PTR<MessageElement>& m,
                                          const boost::shared_ptr<TypeDefinition>& tdef,
                                          const RR_SHARED_PTR<ServiceStub>& stub)
    {
        if (!m || m->ElementType == DataTypes_void_t)
        {
            check_null_allowed(tdef, stub);
            return OvCreateMissing();
        }

        if (!tdef)
            throw DataTypeException("Unknown data type");

        if (tdef->Type == DataTypes_varvalue_t)
        {
            if (tdef->ContainerType == DataTypes_ContainerTypes_none)
            {
                boost::shared_ptr<TypeDefinition> tdef_3t;
                switch (m->ElementType)
                {
                case DataTypes_vector_t: {
                    tdef_3t = boost::make_shared<TypeDefinition>();
                    tdef_3t->Type = DataTypes_varvalue_t;
                    tdef_3t->ContainerType = DataTypes_ContainerTypes_map_int32;
                    tdef_3t->Name = "value";
                    break;
                }
                case DataTypes_dictionary_t: {
                    tdef_3t = boost::make_shared<TypeDefinition>();
                    tdef_3t->Type = DataTypes_varvalue_t;
                    tdef_3t->ContainerType = DataTypes_ContainerTypes_map_string;
                    tdef_3t->Name = "value";
                    break;
                }
                case DataTypes_list_t: {
                    tdef_3t = boost::make_shared<TypeDefinition>();
                    tdef_3t->Type = DataTypes_varvalue_t;
                    tdef_3t->ContainerType = DataTypes_ContainerTypes_list;
                    tdef_3t->Name = "value";
                    break;
                }
                default:
                    break;
                }

                if (tdef_3t)
                {
                    octave_value vardata = UnpackMessageElementToOv(m, tdef_3t, stub);
                    return make_varvalue(vardata, tdef_3t->ToString());
                }

                boost::shared_ptr<TypeDefinition> tdef_2t = boost::make_shared<TypeDefinition>();
                if (IsTypeNumeric(m->ElementType))
                {
                    tdef_2t->ArrayType = DataTypes_ArrayTypes_array;
                    tdef_2t->ArrayVarLength = true;
                    tdef_2t->Type = m->ElementType;
                    tdef_2t->ArrayLength.push_back(0);
                }
                else if (m->ElementType == DataTypes_string_t)
                {
                    tdef_2t->Type = DataTypes_string_t;
                }
                else if (m->ElementType == DataTypes_structure_t)
                {
                    tdef_2t->Type = DataTypes_namedtype_t;
                    tdef_2t->TypeString = m->ElementTypeName.str().to_string();
                }
                else if (m->ElementType == DataTypes_pod_t)
                {
                    tdef_2t->Type = DataTypes_namedtype_t;
                    tdef_2t->TypeString = m->ElementTypeName.str().to_string();
                }
                else if (m->ElementType == DataTypes_pod_array_t)
                {
                    tdef_2t->Type = DataTypes_namedtype_t;
                    tdef_2t->TypeString = m->ElementTypeName.str().to_string();
                    tdef_2t->ArrayVarLength = true;
                    tdef_2t->ArrayLength.push_back(0);
                    tdef_2t->ArrayType = DataTypes_ArrayTypes_array;
                }
                else if (m->ElementType == DataTypes_pod_multidimarray_t)
                {
                    tdef_2t->Type = DataTypes_namedtype_t;
                    tdef_2t->TypeString = m->ElementTypeName.str().to_string();
                    tdef_2t->ArrayVarLength = true;
                    tdef_2t->ArrayType = DataTypes_ArrayTypes_multidimarray;
                }
                else if (m->ElementType == DataTypes_namedarray_array_t)
                {
                    tdef_2t->Type = DataTypes_namedtype_t;
                    tdef_2t->TypeString = m->ElementTypeName.str().to_string();
                    tdef_2t->ArrayVarLength = true;
                    tdef_2t->ArrayLength.push_back(0);
                    tdef_2t->ArrayType = DataTypes_ArrayTypes_array;
                }
                else if (m->ElementType == DataTypes_namedarray_multidimarray_t)
                {
                    tdef_2t->Type = DataTypes_namedtype_t;
                    tdef_2t->TypeString = m->ElementTypeName.str().to_string();
                    tdef_2t->ArrayVarLength = true;
                    tdef_2t->ArrayType = DataTypes_ArrayTypes_multidimarray;
                }
                else if (m->ElementType == DataTypes_multidimarray_t)
                {
                    tdef_2t->ArrayType = DataTypes_ArrayTypes_multidimarray;
                    tdef_2t->ArrayVarLength = true;
                    tdef_2t->ArrayLength.push_back(0);
                    RR_INTRUSIVE_PTR<MessageElement> arr_el =
                        MessageElement::FindElement(m->CastDataToNestedList(DataTypes_multidimarray_t)->Elements, "array");
                    tdef_2t->Type = arr_el->ElementType;
                    if (!IsTypeNumeric(tdef_2t->Type))
                        throw DataTypeException("Invalid MultiDimArray");
                }
                else
                {
                    throw DataTypeException("Invalid data type for field " + tdef->Name);
                }

                octave_value vardata = UnpackMessageElementToOv(m, tdef_2t, stub);
                return make_varvalue(vardata, tdef_2t->ToString());
            }
            else
            {
                if (m->ElementType == DataTypes_list_t)
                {
                    boost::shared_ptr<TypeDefinition> type2 = boost::make_shared<TypeDefinition>();
                    type2->Type = DataTypes_varvalue_t;
                    type2->Name = "value";

                    RR_INTRUSIVE_PTR<MessageElementNestedElementList> l = m->CastDataToNestedList(DataTypes_list_t);
                    octave_idx_type n = static_cast<octave_idx_type>(l->Elements.size());
                    Cell v(dim_vector(n, 1));

                    for (octave_idx_type i = 0; i < n; i++)
                    {
                        RR_INTRUSIVE_PTR<MessageElement>& el1 = l->Elements[i];
                        if (element_index(el1, "Invalid list") != i)
                            throw DataTypeException("Invalid list");

                        push_field_level("[" + boost::lexical_cast<std::string>(i) + "]", type2);
                        v(i) = UnpackMessageElementToOv(el1, type2, stub);
                        pop_field_level();
                    }

                    return octave_value(v);
                }

                if (m->ElementType == DataTypes_vector_t)
                {
                    boost::shared_ptr<TypeDefinition> type2 = boost::make_shared<TypeDefinition>();
                    type2->Type = DataTypes_varvalue_t;
                    type2->Name = "value";

                    RR_INTRUSIVE_PTR<MessageElementNestedElementList> l = m->CastDataToNestedList(DataTypes_vector_t);
                    octave_value o = OvCreateMap("int32");

                    for (size_t i = 0; i < l->Elements.size(); i++)
                    {
                        RR_INTRUSIVE_PTR<MessageElement>& el1 = l->Elements[i];
                        int32_t key = element_index(el1, "Invalid key type");
                        push_field_level("[" + boost::lexical_cast<std::string>(key) + "]", type2);
                        octave_value data = UnpackMessageElementToOv(el1, type2, stub);
                        OvMapSet(o, CreateInt32Scalar(key), data);
                        pop_field_level();
                    }

                    return o;
                }

                if (m->ElementType == DataTypes_dictionary_t)
                {
                    boost::shared_ptr<TypeDefinition> type2 = boost::make_shared<TypeDefinition>();
                    type2->Type = DataTypes_varvalue_t;
                    type2->Name = "value";

                    RR_INTRUSIVE_PTR<MessageElementNestedElementList> l =
                        m->CastDataToNestedList(DataTypes_dictionary_t);
                    octave_value o = OvCreateMap("char");

                    for (size_t i = 0; i < l->Elements.size(); i++)
                    {
                        RR_INTRUSIVE_PTR<MessageElement>& el1 = l->Elements[i];
                        std::string key1 = el1->ElementName.str().to_string();
                        push_field_level("[\"" + key1 + "\"]", type2);
                        octave_value data = UnpackMessageElementToOv(el1, type2, stub);
                        OvMapSet(o, octave_value(key1), data);
                        pop_field_level();
                    }

                    return o;
                }
            }

            throw DataTypeException("Invalid message collection type");
        }

        if (tdef->ContainerType == DataTypes_ContainerTypes_map_int32 ||
            tdef->ContainerType == DataTypes_ContainerTypes_map_string)
        {
            boost::shared_ptr<TypeDefinition> tdef2 = tdef->Clone();
            tdef2->RemoveContainers();

            if (tdef->ContainerType == DataTypes_ContainerTypes_map_int32)
            {
                std::vector<RR_INTRUSIVE_PTR<MessageElement> > elems =
                    m->CastDataToNestedList(DataTypes_vector_t)->Elements;

                octave_value o = OvCreateMap("int32");

                BOOST_FOREACH (RR_INTRUSIVE_PTR<MessageElement>& e, elems)
                {
                    int32_t key = element_index(e, "Invalid key type");
                    push_field_level("[" + boost::lexical_cast<std::string>(key) + "]", tdef2);
                    octave_value data = UnpackMessageElementToOv(e, tdef2, stub);
                    OvMapSet(o, CreateInt32Scalar(key), data);
                    pop_field_level();
                }

                return o;
            }

            if (tdef->ContainerType == DataTypes_ContainerTypes_map_string)
            {
                std::vector<RR_INTRUSIVE_PTR<MessageElement> > elems =
                    m->CastDataToNestedList(DataTypes_dictionary_t)->Elements;

                octave_value o = OvCreateMap("char");

                BOOST_FOREACH (RR_INTRUSIVE_PTR<MessageElement>& e, elems)
                {
                    std::string key1 = e->ElementName.str().to_string();
                    push_field_level("[\"" + key1 + "\"]", tdef2);
                    octave_value data = UnpackMessageElementToOv(e, tdef2, stub);
                    OvMapSet(o, octave_value(key1), data);
                    pop_field_level();
                }
                return o;
            }

            throw DataTypeException("Unknown map key type");
        }

        if (tdef->ContainerType == DataTypes_ContainerTypes_list)
        {
            boost::shared_ptr<TypeDefinition> tdef2 = tdef->Clone();
            tdef2->RemoveContainers();

            std::vector<RR_INTRUSIVE_PTR<MessageElement> > elems = m->CastDataToNestedList(DataTypes_list_t)->Elements;

            octave_idx_type n = static_cast<octave_idx_type>(elems.size());
            Cell v(dim_vector(n, 1));

            for (octave_idx_type count = 0; count < n; count++)
            {
                RR_INTRUSIVE_PTR<MessageElement>& e = elems[count];
                int32_t c = element_index(e, "Invalid list type");
                if (count != c)
                    throw DataTypeException("Error in list format");

                push_field_level("[" + boost::lexical_cast<std::string>(c) + "]", tdef2);
                v(count) = UnpackMessageElementToOv(e, tdef2, stub);
                pop_field_level();
            }

            return octave_value(v);
        }

        if (IsTypeNumeric(tdef->Type))
        {
            if (tdef->ArrayType != DataTypes_ArrayTypes_multidimarray)
            {
                RR_INTRUSIVE_PTR<RRBaseArray> data = m->CastData<RRBaseArray>();
                if (!data)
                    throw DataTypeException("Expected numeric array");
                if ((tdef->ArrayType != DataTypes_ArrayTypes_none) && tdef->ArrayLength.at(0) != 0)
                {
                    if (tdef->ArrayVarLength)
                    {
                        if (data->size() > static_cast<size_t>(tdef->ArrayLength.at(0)))
                            throw DataTypeException("Array exceeds maximum length");
                    }
                    else
                    {
                        if (data->size() != static_cast<size_t>(tdef->ArrayLength.at(0)))
                            throw DataTypeException("Array length mismatch");
                    }
                }
                if (tdef->ArrayType == DataTypes_ArrayTypes_none)
                {
                    if (data->size() != 1)
                        throw DataTypeException("Expected scalar");
                }
                return GetOvFromRRArray(data);
            }
            else
            {
                RR_INTRUSIVE_PTR<MessageElementNestedElementList> a =
                    m->CastDataToNestedList(DataTypes_multidimarray_t);
                std::vector<size_t> dims = RRArrayToVector<size_t>(
                    MessageElement::FindElement(a->Elements, "dims")->CastData<RRArray<uint32_t> >());
                RR_INTRUSIVE_PTR<RRBaseArray> array =
                    MessageElement::FindElement(a->Elements, "array")->CastData<RRBaseArray>();
                if (!array)
                    throw DataTypeException("Invalid MultiDimArray");

                if (!tdef->ArrayVarLength)
                {
                    if (dims.size() != tdef->ArrayLength.size())
                        throw DataTypeException("Array dimension mismatch");
                    for (size_t i = 0; i < dims.size(); i++)
                    {
                        if (dims.at(i) != static_cast<size_t>(tdef->ArrayLength.at(i)))
                            throw DataTypeException("Array dimension mismatch");
                    }
                }

                return GetOvFromRRArray(array, dims);
            }
        }

        if (tdef->Type == DataTypes_string_t)
        {
            RR_INTRUSIVE_PTR<RRArray<char> > m_str = m->CastData<RRArray<char> >();
            if (!m_str)
                throw DataTypeException("Expected string");
            charNDArray c(dim_vector(1, static_cast<octave_idx_type>(m_str->size())));
            if (m_str->size() > 0)
                memcpy(c.fortran_vec(), m_str->data(), m_str->size());
            return octave_value(c, '\'');
        }

        if (tdef->Type == DataTypes_namedtype_t)
        {
            std::vector<RR_SHARED_PTR<ServiceDefinition> > empty_defs;
            RR_SHARED_PTR<NamedTypeDefinition> nt = tdef->ResolveNamedType(empty_defs, RobotRaconteurNode::sp(), stub);
            switch (nt->RRDataType())
            {
            case DataTypes_structure_t: {
                RR_INTRUSIVE_PTR<MessageElementNestedElementList> mstruct =
                    m->CastDataToNestedList(DataTypes_structure_t);
                std::vector<RR_INTRUSIVE_PTR<MessageElement> >& melements = mstruct->Elements;

                boost::shared_ptr<ServiceEntryDefinition> d = rr_cast<ServiceEntryDefinition>(nt);

                octave_scalar_map o;

                BOOST_FOREACH (boost::shared_ptr<MemberDefinition>& e, d->Members)
                {
                    boost::shared_ptr<PropertyDefinition> p = rr_cast<PropertyDefinition>(e);

                    push_field_level(p->Name, p->Type);
                    RR_INTRUSIVE_PTR<MessageElement> elem = MessageElement::FindElement(melements, e->Name);
                    o.assign(p->Name, UnpackMessageElementToOv(elem, p->Type, stub));
                    pop_field_level();
                }

                return octave_value(o);
            }
            case DataTypes_enum_t: {
                RR_SHARED_PTR<TypeDefinition> enum_type = RR_MAKE_SHARED<TypeDefinition>();
                enum_type->Type = DataTypes_int32_t;
                enum_type->Name = "value";
                return UnpackMessageElementToOv(m, enum_type, stub);
            }
            case DataTypes_pod_t: {
                switch (tdef->ArrayType)
                {
                case DataTypes_ArrayTypes_none:
                case DataTypes_ArrayTypes_array: {
                    return UnpackMessageElementToOv_pod(m, tdef, stub);
                }
                case DataTypes_ArrayTypes_multidimarray: {
                    RR_INTRUSIVE_PTR<MessageElementNestedElementList> mm =
                        m->CastDataToNestedList(DataTypes_pod_multidimarray_t);
                    if (!mm)
                        throw DataTypeException("Invalid pod array");

                    std::vector<size_t> dims = RRArrayToVector<size_t>(
                        MessageElement::FindElement(mm->Elements, "dims")->CastData<RRArray<uint32_t> >());

                    RR_INTRUSIVE_PTR<MessageElement> array = MessageElement::FindElement(mm->Elements, "array");
                    if (!array)
                        throw DataTypeException("Invalid PodMultiDimArray");
                    boost::shared_ptr<TypeDefinition> type2 = boost::make_shared<TypeDefinition>();
                    tdef->CopyTo(*type2);
                    type2->ArrayType = DataTypes_ArrayTypes_array;
                    type2->ArrayVarLength = true;
                    type2->ArrayLength.clear();

                    octave_value pod_array = UnpackMessageElementToOv_pod(array, type2, stub);
                    return ov_reshape(pod_array, dims);
                }
                default:
                    throw DataTypeException("Invalid pod type");
                }
            }
            case DataTypes_namedarray_t: {
                RR_INTRUSIVE_PTR<RRBaseArray> namedarray_array;
                RR_SHARED_PTR<ServiceEntryDefinition> namedarray_def = rr_cast<ServiceEntryDefinition>(nt);
                boost::tuple<DataTypes, size_t> namedarray_info =
                    GetNamedArrayElementTypeAndCount(namedarray_def, empty_defs, RobotRaconteurNode::sp(), stub);

                std::vector<size_t> dims;
                dims.push_back(namedarray_info.get<1>());

                switch (tdef->ArrayType)
                {
                case DataTypes_ArrayTypes_none:
                case DataTypes_ArrayTypes_array: {
                    RR_INTRUSIVE_PTR<MessageElementNestedElementList> mm =
                        m->CastDataToNestedList(DataTypes_namedarray_array_t);
                    if (!mm)
                        throw DataTypeException("Invalid namedarray");

                    namedarray_array = MessageElement::FindElement(mm->Elements, "array")->CastData<RRBaseArray>();
                    if (!namedarray_array)
                        throw DataTypeException("Invalid namedarray");
                    if (namedarray_array->GetTypeID() != namedarray_info.get<0>())
                        throw DataTypeException("Invalid namedarray type");
                    if (namedarray_array->size() % namedarray_info.get<1>() != 0)
                        throw DataTypeException("Invalid namedarray length");
                    size_t array_len = namedarray_array->size() / namedarray_info.get<1>();
                    if ((tdef->ArrayType != DataTypes_ArrayTypes_none) && tdef->ArrayLength.at(0) != 0)
                    {
                        if (tdef->ArrayVarLength)
                        {
                            if (array_len > static_cast<size_t>(tdef->ArrayLength.at(0)))
                                throw DataTypeException("namedarray exceeds maximum length");
                        }
                        else
                        {
                            if (array_len != static_cast<size_t>(tdef->ArrayLength.at(0)))
                                throw DataTypeException("namedarray length mismatch");
                        }
                    }
                    if (tdef->ArrayType == DataTypes_ArrayTypes_none)
                    {
                        if (array_len != 1)
                            throw DataTypeException("Expected scalar");
                    }
                    dims.push_back(array_len);
                    return GetOvFromRRArray(namedarray_array, dims);
                }
                case DataTypes_ArrayTypes_multidimarray: {
                    RR_INTRUSIVE_PTR<MessageElementNestedElementList> mm1 =
                        m->CastDataToNestedList(DataTypes_namedarray_multidimarray_t);
                    if (!mm1)
                        throw DataTypeException("Invalid namedarray");

                    std::vector<size_t> dims1 = RRArrayToVector<size_t>(
                        MessageElement::FindElement(mm1->Elements, "dims")->CastData<RRArray<uint32_t> >());
                    if (!tdef->ArrayVarLength)
                    {
                        if (dims1.size() != tdef->ArrayLength.size())
                            throw DataTypeException("namedarray dimension mismatch");
                        for (size_t i = 0; i < dims1.size(); i++)
                        {
                            if (dims1.at(i) != static_cast<size_t>(tdef->ArrayLength.at(i)))
                                throw DataTypeException("namedarray dimension mismatch");
                        }
                    }

                    size_t expected_n_elems = boost::numeric_cast<size_t>(
                        boost::accumulate(dims1, (size_t)1, std::multiplies<size_t>()) * namedarray_info.get<1>());

                    RR_INTRUSIVE_PTR<MessageElementNestedElementList> mm =
                        MessageElement::FindElement(mm1->Elements, "array")
                            ->CastDataToNestedList(DataTypes_namedarray_array_t);
                    if (!mm)
                        throw DataTypeException("Invalid namedarray");

                    namedarray_array = MessageElement::FindElement(mm->Elements, "array")->CastData<RRBaseArray>();
                    if (!namedarray_array)
                        throw DataTypeException("Invalid namedarray");
                    if (namedarray_array->GetTypeID() != namedarray_info.get<0>())
                        throw DataTypeException("Invalid namedarray type");
                    if (namedarray_array->size() != expected_n_elems)
                        throw DataTypeException("namedarray dimension mismatch");

                    boost::range::copy(dims1, std::back_inserter(dims));
                    return GetOvFromRRArray(namedarray_array, dims);
                }
                default:
                    throw DataTypeException("Invalid namedarray type");
                }
            }
            default:
                throw DataTypeException("Unknown named type id");
            }
        }

        throw DataTypeException("Unknown data type");
    }
};

octave_value UnpackMessageElementToOv_pod(const RR_INTRUSIVE_PTR<MessageElement>& element,
                                          const boost::shared_ptr<TypeDefinition>& type1,
                                          const boost::shared_ptr<ServiceStub>& stub)
{
    UnpackMessageElementToOvImpl u;
    if (type1)
    {
        u.push_field_level(type1->Name, type1);
    }
    else
    {
        u.push_field_level("value", RR_SHARED_PTR<TypeDefinition>());
    }
    try
    {
        return u.UnpackMessageElementToOv_pod(element, type1, stub);
    }
    catch (DataTypeException& e)
    {
        e.Message = u.get_exception_message(e.Message);
        throw;
    }
    catch (InvalidArgumentException& e)
    {
        e.Message = u.get_exception_message(e.Message);
        throw;
    }
}

octave_value UnpackMessageElementToOv(const RR_INTRUSIVE_PTR<MessageElement>& m,
                                      const boost::shared_ptr<TypeDefinition>& tdef,
                                      const RR_SHARED_PTR<ServiceStub>& stub)
{
    UnpackMessageElementToOvImpl u;
    if (tdef)
    {
        u.push_field_level(tdef->Name, tdef);
    }
    else
    {
        u.push_field_level("value", RR_SHARED_PTR<TypeDefinition>());
    }
    try
    {
        return u.UnpackMessageElementToOv(m, tdef, stub);
    }
    catch (DataTypeException& e)
    {
        e.Message = u.get_exception_message(e.Message);
        throw;
    }
    catch (InvalidArgumentException& e)
    {
        e.Message = u.get_exception_message(e.Message);
        throw;
    }
}

// ---------------------------------------------------------------------------------------------
// Empty values
// ---------------------------------------------------------------------------------------------

std::vector<size_t> CreateEmptyValue_default_array_dims(const boost::shared_ptr<TypeDefinition>& type1)
{
    std::vector<size_t> dims;
    switch (type1->ArrayType)
    {
    case DataTypes_ArrayTypes_none: {
        dims.push_back(1);
        return dims;
    }
    case DataTypes_ArrayTypes_array: {
        if (!type1->ArrayLength.empty() && !type1->ArrayVarLength)
        {
            dims.push_back(type1->ArrayLength[0]);
        }
        else
        {
            dims.push_back(0);
        }
        return dims;
    }
    case DataTypes_ArrayTypes_multidimarray: {
        if (!type1->ArrayVarLength)
        {
            BOOST_FOREACH (int32_t d, type1->ArrayLength)
                dims.push_back(static_cast<size_t>(d));
        }
        else
        {
            dims.push_back(0);
        }
        return dims;
    }
    default:
        throw InvalidArgumentException("Invalid array type");
    }
}

static octave_value CreateZeroNumeric(DataTypes t, const dim_vector& dv)
{
    switch (t)
    {
    case DataTypes_double_t:
        return octave_value(NDArray(dv, 0.0));
    case DataTypes_single_t:
        return octave_value(FloatNDArray(dv, 0.0f));
    case DataTypes_int8_t:
        return octave_value(int8NDArray(dv, octave_int8(0)));
    case DataTypes_uint8_t:
        return octave_value(uint8NDArray(dv, octave_uint8(0)));
    case DataTypes_int16_t:
        return octave_value(int16NDArray(dv, octave_int16(0)));
    case DataTypes_uint16_t:
        return octave_value(uint16NDArray(dv, octave_uint16(0)));
    case DataTypes_int32_t:
        return octave_value(int32NDArray(dv, octave_int32(0)));
    case DataTypes_uint32_t:
        return octave_value(uint32NDArray(dv, octave_uint32(0)));
    case DataTypes_int64_t:
        return octave_value(int64NDArray(dv, octave_int64(0)));
    case DataTypes_uint64_t:
        return octave_value(uint64NDArray(dv, octave_uint64(0)));
    case DataTypes_cdouble_t:
        return octave_value(ComplexNDArray(dv, Complex(0, 0)));
    case DataTypes_csingle_t:
        return octave_value(FloatComplexNDArray(dv, FloatComplex(0, 0)));
    case DataTypes_bool_t:
        return octave_value(boolNDArray(dv, false));
    default:
        throw DataTypeException("Not a numeric data type");
    }
}

static octave_value CreateEmptyValue_pod(const boost::shared_ptr<TypeDefinition>& type1,
                                         const boost::shared_ptr<ServiceStub>& obj)
{
    std::vector<RR_SHARED_PTR<ServiceDefinition> > empty_defs;
    RR_SHARED_PTR<NamedTypeDefinition> nt = type1->ResolveNamedType(empty_defs, RobotRaconteurNode::sp(), obj);

    if (nt->RRDataType() != DataTypes_pod_t)
    {
        throw DataTypeException("Invalid pod type");
    }

    boost::shared_ptr<ServiceEntryDefinition> d = rr_cast<ServiceEntryDefinition>(nt);

    std::vector<size_t> dims = CreateEmptyValue_default_array_dims(type1);
    dim_vector dv = OvMakeDims(dims);

    octave_map o(dv);
    for (size_t i = 0; i < d->Members.size(); i++)
    {
        boost::shared_ptr<PropertyDefinition> p = rr_cast<PropertyDefinition>(d->Members[i]);
        Cell c(dv);
        for (octave_idx_type j = 0; j < c.numel(); j++)
        {
            c(j) = CreateEmptyValue(p->Type, obj);
        }
        o.assign(p->Name, c);
    }

    return octave_value(o);
}

octave_value CreateEmptyValue(const boost::shared_ptr<TypeDefinition>& type1, const boost::shared_ptr<ServiceStub>& obj)
{
    if (type1->ContainerType != DataTypes_ContainerTypes_none || type1->Type == DataTypes_varvalue_t)
    {
        return OvCreateMissing();
    }

    if (IsTypeNumeric(type1->Type))
    {
        std::vector<size_t> dims = CreateEmptyValue_default_array_dims(type1);
        return CreateZeroNumeric(type1->Type, OvMakeDims(dims));
    }

    if (type1->Type == DataTypes_string_t)
    {
        return octave_value("");
    }

    if (type1->Type == DataTypes_enum_t)
    {
        return CreateInt32Scalar(0);
    }

    if (type1->Type == DataTypes_namedtype_t)
    {
        std::vector<RR_SHARED_PTR<ServiceDefinition> > empty_defs;
        RR_SHARED_PTR<NamedTypeDefinition> nt = type1->ResolveNamedType(empty_defs, RobotRaconteurNode::sp(), obj);
        switch (nt->RRDataType())
        {
        case DataTypes_structure_t: {
            return OvCreateMissing();
        }

        case DataTypes_namedarray_t: {
            RR_SHARED_PTR<ServiceEntryDefinition> namedarray_def = rr_cast<ServiceEntryDefinition>(nt);
            boost::tuple<DataTypes, size_t> namedarray_info =
                GetNamedArrayElementTypeAndCount(namedarray_def, empty_defs, RobotRaconteurNode::sp(), obj);

            std::vector<size_t> dims = CreateEmptyValue_default_array_dims(type1);
            dims.insert(dims.begin(), namedarray_info.get<1>());
            return CreateZeroNumeric(namedarray_info.get<0>(), OvMakeDims(dims));
        }

        case DataTypes_pod_t: {
            return CreateEmptyValue_pod(type1, obj);
        }

        case DataTypes_enum_t: {
            return CreateInt32Scalar(0);
        }

        default:
            throw DataTypeException("Invalid type");
        }
    }

    throw DataTypeException("Invalid type");
}

octave_value CreateEmptyStructure(const boost::shared_ptr<TypeDefinition>& type1,
                                  const boost::shared_ptr<ServiceStub>& obj)
{
    std::vector<RR_SHARED_PTR<ServiceDefinition> > empty_defs;
    RR_SHARED_PTR<NamedTypeDefinition> nt = type1->ResolveNamedType(empty_defs, RobotRaconteurNode::sp(), obj);

    if (nt->RRDataType() != DataTypes_structure_t)
    {
        throw DataTypeException("Invalid structure type");
    }

    boost::shared_ptr<ServiceEntryDefinition> d = rr_cast<ServiceEntryDefinition>(nt);

    octave_scalar_map o;
    for (size_t i = 0; i < d->Members.size(); i++)
    {
        boost::shared_ptr<PropertyDefinition> p = rr_cast<PropertyDefinition>(d->Members[i]);
        o.assign(p->Name, CreateEmptyValue(p->Type, obj));
    }

    return octave_value(o);
}

octave_value CreateEmptyStructure(const std::string& type_str, const boost::shared_ptr<ServiceStub>& obj)
{
    boost::shared_ptr<TypeDefinition> type1 = boost::make_shared<TypeDefinition>();
    type1->FromString(type_str);
    std::vector<RR_SHARED_PTR<ServiceDefinition> > empty_defs;
    boost::shared_ptr<NamedTypeDefinition> nt = type1->ResolveNamedType(empty_defs, RobotRaconteurNode::sp(), obj);
    if (nt->RRDataType() != DataTypes_structure_t)
    {
        throw DataTypeException("Invalid structure type");
    }
    return CreateEmptyStructure(type1, obj);
}
