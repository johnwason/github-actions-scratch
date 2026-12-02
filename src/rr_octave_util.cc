// Robot Raconteur native GNU Octave binding - interpreter utilities
//
// Ported from the Robot Raconteur MATLAB MEX binding, Copyright 2011-2020 Wason Technology, LLC,
// Apache License 2.0.

#include "rr_octave.h"

#include <octave/ov-classdef.h>
#include <octave/cdef-object.h>
#include <boost/thread.hpp>
#include <boost/foreach.hpp>

// ---------------------------------------------------------------------------------------------
// Interpreter thread tracking and deferred destruction
// ---------------------------------------------------------------------------------------------

static boost::thread::id g_interp_thread;
static bool g_interp_thread_set = false;
static octave::interpreter* g_interp = NULL;

static boost::mutex g_deferred_lock;
static std::vector<octave_value*> g_deferred;

void OvSetInterpreter(octave::interpreter* interp)
{
    g_interp = interp;
    OvSetInterpreterThread();
}

octave::interpreter* OvGetInterpreter() { return g_interp; }

void OvSetInterpreterThread()
{
    if (!g_interp_thread_set)
    {
        g_interp_thread = boost::this_thread::get_id();
        g_interp_thread_set = true;
    }
}

bool OvIsInterpreterThread() { return g_interp_thread_set && boost::this_thread::get_id() == g_interp_thread; }

namespace
{
struct OvDeferredDeleter
{
    void operator()(octave_value* p) const
    {
        if (!p)
            return;
        if (OvIsInterpreterThread())
        {
            delete p;
            return;
        }
        boost::mutex::scoped_lock lock(g_deferred_lock);
        g_deferred.push_back(p);
    }
};
} // namespace

OvPtr MakeOvPtr(const octave_value& v) { return OvPtr(new octave_value(v), OvDeferredDeleter()); }

void OvFreeDeferred()
{
    if (!OvIsInterpreterThread())
        return;
    std::vector<octave_value*> d;
    {
        boost::mutex::scoped_lock lock(g_deferred_lock);
        d.swap(g_deferred);
    }
    BOOST_FOREACH (octave_value* p, d)
    {
        delete p;
    }
}

// ---------------------------------------------------------------------------------------------
// Calling into the interpreter
// ---------------------------------------------------------------------------------------------

static void OvRecover()
{
    if (g_interp)
    {
        g_interp->recover_from_exception();
    }
}

template <typename F>
static bool OvTrapFevalT(const F& fn, const octave_value_list& args, int nargout, octave_value_list& out,
                         std::string& err_id, std::string& err_msg)
{
    if (!OvIsInterpreterThread())
    {
        err_id = "RobotRaconteur:InternalError";
        err_msg = "Octave function called from non-interpreter thread";
        return false;
    }
    try
    {
        out = octave::feval(fn, args, nargout);
        return true;
    }
    catch (const octave::execution_exception& e)
    {
        err_id = e.identifier();
        err_msg = e.message();
        OvRecover();
        if (err_msg.empty())
            err_msg = "Octave error";
        return false;
    }
    catch (const octave::interrupt_exception&)
    {
        OvRecover();
        err_id = "Octave:interrupt";
        err_msg = "Interrupted";
        return false;
    }
    catch (const std::bad_alloc&)
    {
        OvRecover();
        err_id = "Octave:bad-alloc";
        err_msg = "Out of memory";
        return false;
    }
    catch (const std::exception& e)
    {
        OvRecover();
        err_id = "RobotRaconteur:InternalError";
        err_msg = e.what();
        return false;
    }
}

bool OvTrapFeval(const octave_value& fn, const octave_value_list& args, int nargout, octave_value_list& out,
                 std::string& err_id, std::string& err_msg)
{
    return OvTrapFevalT(fn, args, nargout, out, err_id, err_msg);
}

bool OvTrapFeval(const std::string& fn, const octave_value_list& args, int nargout, octave_value_list& out,
                 std::string& err_id, std::string& err_msg)
{
    return OvTrapFevalT(fn, args, nargout, out, err_id, err_msg);
}

bool OvTrapFeval(const char* fn, const octave_value_list& args, int nargout, octave_value_list& out,
                 std::string& err_id, std::string& err_msg)
{
    return OvTrapFevalT(std::string(fn), args, nargout, out, err_id, err_msg);
}

octave_value_list OvFevalOrThrow(const std::string& fn, const octave_value_list& args, int nargout)
{
    octave_value_list out;
    std::string err_id;
    std::string err_msg;
    if (!OvTrapFeval(fn, args, nargout, out, err_id, err_msg))
    {
        throw OperationFailedException("Octave call to " + fn + " failed: " + err_msg);
    }
    return out;
}

void OvWarning(const std::string& id, const std::string& msg)
{
    if (!OvIsInterpreterThread())
        return;
    try
    {
        if (id.empty())
        {
            warning("%s", msg.c_str());
        }
        else
        {
            warning_with_id(id.c_str(), "%s", msg.c_str());
        }
    }
    catch (const octave::execution_exception&)
    {
        // warning("error", ...) turns warnings into errors. Swallow; callers expect no throw.
        OvRecover();
    }
}

// ---------------------------------------------------------------------------------------------
// Strings
// ---------------------------------------------------------------------------------------------

bool ovIsString(const octave_value& v) { return v.is_defined() && v.is_string(); }

std::string ovToString(const octave_value& v)
{
    if (!ovIsString(v))
        throw InvalidArgumentException("Expected string");
    if (v.numel() == 0)
        return "";
    if (v.rows() != 1)
        throw DataTypeException("1xN string expected");
    charNDArray c = v.char_array_value();
    return std::string(c.data(), c.numel());
}

RR_INTRUSIVE_PTR<RRArray<char> > ovToStringRRArray(const octave_value& v)
{
    if (!ovIsString(v))
        throw InvalidArgumentException("Expected string");
    if (v.numel() == 0)
        return AllocateRRArray<char>(0);
    if (v.ndims() != 2 || v.rows() != 1)
        throw DataTypeException("1xN string expected");
    // Octave char arrays hold UTF-8 bytes
    charNDArray c = v.char_array_value();
    RR_INTRUSIVE_PTR<RRArray<char> > o = AllocateRRArray<char>(c.numel());
    memcpy(o->data(), c.data(), c.numel());
    return o;
}

void ovToVectorString(const octave_value& in, std::vector<std::string>& vec, const std::string& error_message)
{
    if (!in.is_defined())
        return;

    if (ovIsString(in))
    {
        vec.push_back(ovToString(in));
        return;
    }

    if (in.iscell())
    {
        Cell c = in.cell_value();
        for (octave_idx_type i = 0; i < c.numel(); i++)
        {
            vec.push_back(ovToString(c(i)));
        }
        return;
    }

    throw DataTypeException(error_message);
}

octave_value ovFromString(const std::string& s) { return octave_value(s); }

octave_value ovCellColumnOfStrings(const std::vector<std::string>& s)
{
    Cell c(dim_vector(static_cast<octave_idx_type>(s.size()), 1));
    for (size_t i = 0; i < s.size(); i++)
    {
        c(i) = octave_value(s[i]);
    }
    return octave_value(c);
}

// ---------------------------------------------------------------------------------------------
// Scalars
// ---------------------------------------------------------------------------------------------

int32_t GetInt32Scalar(const octave_value& v)
{
    if (!v.is_defined() || !v.is_int32_type())
        throw DataTypeException("Scalar must be int32");
    if (v.numel() != 1)
        throw DataTypeException("Expected scalar");
    return v.int32_array_value()(0).value();
}

double GetDoubleScalar(const octave_value& v)
{
    if (!v.is_defined() || !v.is_double_type() || v.iscomplex())
        throw DataTypeException("Scalar must be double");
    if (v.numel() != 1)
        throw DataTypeException("Expected scalar");
    return v.array_value()(0);
}

bool GetLogicalScalar(const octave_value& v)
{
    if (!v.is_defined() || !v.islogical())
        throw DataTypeException("Scalar must be logical");
    if (v.numel() != 1)
        throw DataTypeException("Expected scalar");
    return v.bool_array_value()(0);
}

octave_value CreateInt32Scalar(int32_t v) { return octave_value(octave_int32(v)); }
octave_value CreateDoubleScalar(double v) { return octave_value(v); }
octave_value CreateLogicalScalar(bool v) { return octave_value(v); }

int32_t ovToTimeout(const octave_value& val)
{
    if (val.is_defined() && val.is_double_type() && !val.iscomplex())
    {
        if (val.numel() != 1)
            throw InvalidArgumentException("Timeout must be a scalar");
        double p1 = val.array_value()(0) * 1000;
        if (!(p1 == p1))
            throw InvalidArgumentException("Timeout must not be NaN");
        return boost::numeric_cast<int32_t>(p1);
    }
    else if (val.is_defined() && val.is_int32_type())
    {
        if (val.numel() != 1)
            throw InvalidArgumentException("Timeout must be a scalar");
        int32_t p1 = val.int32_array_value()(0).value() * 1000;
        return p1;
    }
    else
    {
        throw InvalidArgumentException("Timeout must be double or int32 scalar");
    }
}

int32_t ovToTimeoutAdjusted(const octave_value& val)
{
    if (val.is_defined() && val.is_double_type() && !val.iscomplex())
    {
        if (val.numel() != 1)
            throw InvalidArgumentException("Timeout must be a scalar");
        double p1 = val.array_value()(0);
        if (p1 < 0)
            return -1;
        if (!(p1 == p1))
            throw InvalidArgumentException("Timeout must not be NaN");
        return boost::numeric_cast<int32_t>(p1 * 1000);
    }
    else if (val.is_defined() && val.is_int32_type())
    {
        if (val.numel() != 1)
            throw InvalidArgumentException("Timeout must be a scalar");
        int32_t p1 = val.int32_array_value()(0).value();
        if (p1 < 0)
            return -1;
        return p1 * 1000;
    }
    else
    {
        throw InvalidArgumentException("Timeout must be double or int32 scalar");
    }
}

// ---------------------------------------------------------------------------------------------
// Null
// ---------------------------------------------------------------------------------------------

octave_value OvCreateMissing() { return OvCallConstructor("missing", octave_value_list()); }

bool OvIsMissing(const octave_value& v) { return v.is_defined() && v.class_name() == "missing"; }

// ---------------------------------------------------------------------------------------------
// Struct / object helpers
// ---------------------------------------------------------------------------------------------

octave_idx_type OvNumel(const octave_value& v)
{
    if (!v.is_defined())
        return 0;
    return v.numel();
}

octave_value OvGetField(const octave_value& s, octave_idx_type i, const std::string& field)
{
    if (!s.is_defined() || !s.isstruct())
        return octave_value();
    octave_map m = s.map_value();
    if (!m.isfield(field))
        return octave_value();
    if (i < 0 || i >= m.numel())
        return octave_value();
    return m.contents(field)(i);
}

bool OvHasField(const octave_value& s, const std::string& field)
{
    if (!s.is_defined() || !s.isstruct())
        return false;
    return s.map_value().isfield(field);
}

octave_value OvGetProperty(const octave_value& obj, const std::string& name)
{
    if (!obj.is_defined())
        return octave_value();
    if (obj.isstruct())
    {
        return OvGetField(obj, 0, name);
    }
    octave_value_list out;
    std::string err_id;
    std::string err_msg;
    octave_scalar_map S;
    S.assign("type", ".");
    S.assign("subs", name);
    octave_value_list args;
    args(0) = obj;
    args(1) = S;
    if (!OvTrapFeval("subsref", args, 1, out, err_id, err_msg))
        return octave_value();
    if (out.length() < 1)
        return octave_value();
    return out(0);
}

// ---------------------------------------------------------------------------------------------
// containers.Map
// ---------------------------------------------------------------------------------------------

octave_value OvCreateMap(const std::string& key_type)
{
    octave_value_list a;
    a(0) = "KeyType";
    a(1) = key_type;
    a(2) = "ValueType";
    a(3) = "any";
    return OvCallConstructor("containers.Map", a);
}

void OvMapSet(octave_value& map, const octave_value& key, const octave_value& value)
{
    octave_scalar_map S;
    S.assign("type", "()");
    S.assign("subs", Cell(key));
    octave_value_list a;
    a(0) = map;
    a(1) = S;
    a(2) = value;
    // containers.Map is a handle class; the returned value is the same handle
    octave_value_list r = OvFevalOrThrow("subsasgn", a, 1);
    if (r.length() > 0 && r(0).is_defined())
        map = r(0);
}

void OvMapKeysValues(const octave_value& map, Cell& keys, Cell& values)
{
    octave_value_list a;
    a(0) = map;
    octave_value_list k = OvFevalOrThrow("keys", a, 1);
    if (k.length() < 1 || !k(0).iscell())
        throw DataTypeException("Could not read keys in map");
    keys = k(0).cell_value();
    octave_value_list v = OvFevalOrThrow("values", a, 1);
    if (v.length() < 1 || !v(0).iscell())
        throw DataTypeException("Could not read values in map");
    values = v(0).cell_value();
    if (keys.numel() != values.numel())
        throw InternalErrorException("Internal map error");
}

// ---------------------------------------------------------------------------------------------
// Dimensions
// ---------------------------------------------------------------------------------------------

dim_vector OvMakeDims(const std::vector<size_t>& dims)
{
    if (dims.empty())
    {
        return dim_vector(0, 0);
    }
    if (dims.size() == 1)
    {
        return dim_vector(static_cast<octave_idx_type>(dims[0]), 1);
    }
    dim_vector dv;
    dv.resize(static_cast<int>(dims.size()));
    for (size_t i = 0; i < dims.size(); i++)
    {
        dv(static_cast<int>(i)) = static_cast<octave_idx_type>(dims[i]);
    }
    return dv;
}

std::vector<size_t> OvGetDims(const octave_value& v)
{
    dim_vector dv = v.dims();
    std::vector<size_t> o(dv.ndims());
    for (int i = 0; i < dv.ndims(); i++)
    {
        o[i] = static_cast<size_t>(dv(i));
    }
    return o;
}

octave_value OvCallConstructor(const std::string& classname, const octave_value_list& args)
{
    octave_value_list r = OvFevalOrThrow(classname, args, 1);
    if (r.length() < 1 || !r(0).is_defined())
        throw InternalErrorException("Could not construct " + classname);
    return r(0);
}

// ---------------------------------------------------------------------------------------------
// Misc
// ---------------------------------------------------------------------------------------------

std::string ptimeToString(const boost::posix_time::ptime& now)
{
    std::stringstream o;
    o << boost::gregorian::to_iso_string(now.date()) << "T";
    boost::posix_time::time_duration t = now.time_of_day();
    o << std::setw(2) << std::setfill('0') << t.hours() << std::setw(2) << t.minutes() << std::setw(2) << t.seconds()
      << ".";
    std::stringstream o2;
    o2 << std::setw(boost::posix_time::time_duration::num_fractional_digits()) << std::setfill('0')
       << t.fractional_seconds();
    std::string o3 = o2.str();
    while (o3.size() < 3)
        o3 += "0";
    o << o3.substr(0, 3);
    return o.str();
}

RR_INTRUSIVE_PTR<RRMap<std::string, RRValue> > ovToRRMap(const octave_value& in)
{
    boost::shared_ptr<TypeDefinition> tc = boost::make_shared<TypeDefinition>();
    tc->Type = DataTypes_varvalue_t;
    tc->ContainerType = DataTypes_ContainerTypes_map_string;

    RR_INTRUSIVE_PTR<MessageElementNestedElementList> o1 =
        PackOvToMessageElement(in, tc, RR_SHARED_PTR<ServiceStub>())->CastDataToNestedList(DataTypes_dictionary_t);

    RR_INTRUSIVE_PTR<RRMap<std::string, RRValue> > o = AllocateEmptyRRMap<std::string, RRValue>();

    std::vector<RR_INTRUSIVE_PTR<MessageElement> >& elems = o1->Elements;

    BOOST_FOREACH (RR_INTRUSIVE_PTR<MessageElement>& e, elems)
    {
        o->insert(std::make_pair((e)->ElementName.str().to_string(), RobotRaconteurNode::s()->UnpackVarType(e)));
    }

    return o;
}

bool OvSameObject(const octave_value& a, const octave_value& b)
{
    if (!a.is_defined() || !b.is_defined())
        return false;
    if (a.is_classdef_object() && b.is_classdef_object())
    {
        octave_classdef* ca = a.classdef_object_value(true);
        octave_classdef* cb = b.classdef_object_value(true);
        if (!ca || !cb)
            return false;
        return ca->get_object().is(cb->get_object());
    }
    if (a.class_name() != b.class_name())
        return false;
    octave_value_list args;
    args(0) = a;
    args(1) = b;
    octave_value_list out;
    std::string err_id;
    std::string err_msg;
    if (!OvTrapFeval("isequal", args, 1, out, err_id, err_msg) || out.length() < 1)
        return false;
    return out(0).is_true();
}
