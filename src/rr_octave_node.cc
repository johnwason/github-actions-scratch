// Robot Raconteur native GNU Octave binding - discovery, constants, node globals
//
// Ported from the Robot Raconteur MATLAB MEX binding, Copyright 2011-2020 Wason Technology, LLC,
// Apache License 2.0.

#include "rr_octave.h"

#include <boost/algorithm/string.hpp>
#include <boost/foreach.hpp>
#include <boost/range/algorithm.hpp>

// ---------------------------------------------------------------------------------------------
// Globals
// ---------------------------------------------------------------------------------------------

boost::recursive_mutex rate_lock;
int32_t rate_count = 0;
std::map<int32_t, RR_SHARED_PTR<RobotRaconteur::Rate> > rates;

boost::weak_ptr<TcpTransport> tcp_transport;
boost::weak_ptr<LocalTransport> local_transport;
boost::weak_ptr<HardwareTransport> usb_transport;

// ---------------------------------------------------------------------------------------------
// Discovery
// ---------------------------------------------------------------------------------------------

static Cell StringVectorToCellColumn(const std::vector<std::string>& v)
{
    Cell c(dim_vector(static_cast<octave_idx_type>(v.size()), 1));
    for (size_t j = 0; j < v.size(); j++)
    {
        c(static_cast<octave_idx_type>(j)) = octave_value(v[j]);
    }
    return c;
}

octave_value ServiceInfo2ToOv(const ServiceInfo2& info)
{
    octave_scalar_map serviceinfo;
    serviceinfo.assign("Name", octave_value(info.Name));
    serviceinfo.assign("RootObjectType", octave_value(info.RootObjectType));
    serviceinfo.assign("RootObjectImplements", octave_value(StringVectorToCellColumn(info.RootObjectImplements)));
    serviceinfo.assign("ConnectionURL", octave_value(StringVectorToCellColumn(info.ConnectionURL)));

    RR_INTRUSIVE_PTR<RRMap<std::string, RRValue> > Attributes = AllocateEmptyRRMap<std::string, RRValue>();
    Attributes->GetStorageContainer() = info.Attributes;
    RR_INTRUSIVE_PTR<MessageElement> mattributes =
        CreateMessageElement("value", RobotRaconteurNode::s()->PackMapType<std::string, RRValue>(Attributes));

    boost::shared_ptr<TypeDefinition> tdef = boost::make_shared<TypeDefinition>();
    tdef->ContainerType = DataTypes_ContainerTypes_map_string;
    tdef->Type = DataTypes_varvalue_t;

    serviceinfo.assign("Attributes", UnpackMessageElementToOv(mattributes, tdef, RR_SHARED_PTR<ServiceStub>()));

    serviceinfo.assign("NodeID", octave_value(info.NodeID.ToString()));
    serviceinfo.assign("NodeName", octave_value(info.NodeName));

    return octave_value(serviceinfo);
}

octave_value FindService(const octave_value& name)
{
    std::string sname = ovToString(name);
    std::vector<std::string> schemes;
    schemes.push_back("rr+tcp");
    schemes.push_back("rrs+tcp");
    schemes.push_back("rr+local");
    schemes.push_back("rr+usb");
    schemes.push_back("rr+pci");

    std::vector<ServiceInfo2> results = RobotRaconteurNode::s()->FindServiceByType(sname, schemes);
    Cell out(dim_vector(static_cast<octave_idx_type>(results.size()), 1));

    for (size_t i = 0; i < results.size(); i++)
    {
        out(static_cast<octave_idx_type>(i)) = ServiceInfo2ToOv(results[i]);
    }

    return octave_value(out);
}

static octave_value NodeInfo2VectorToOv(const std::vector<NodeInfo2>& results)
{
    Cell out(dim_vector(static_cast<octave_idx_type>(results.size()), 1));

    for (size_t i = 0; i < results.size(); i++)
    {
        octave_scalar_map serviceinfo;
        serviceinfo.assign("NodeID", octave_value(results[i].NodeID.ToString()));
        serviceinfo.assign("NodeName", octave_value(results[i].NodeName));
        serviceinfo.assign("ConnectionURL", octave_value(StringVectorToCellColumn(results[i].ConnectionURL)));
        out(static_cast<octave_idx_type>(i)) = octave_value(serviceinfo);
    }

    return octave_value(out);
}

octave_value FindNodeByID(const octave_value& name)
{
    std::string sname = ovToString(name);
    std::vector<std::string> schemes;
    schemes.push_back("rr+tcp");
    schemes.push_back("rrs+tcp");
    schemes.push_back("rr+local");
    schemes.push_back("rr+usb");
    schemes.push_back("rr+pci");

    std::vector<NodeInfo2> results = RobotRaconteurNode::s()->FindNodeByID(NodeID(sname), schemes);
    return NodeInfo2VectorToOv(results);
}

octave_value FindNodeByName(const octave_value& name)
{
    std::string sname = ovToString(name);
    std::vector<std::string> schemes;
    schemes.push_back("rr+tcp");
    schemes.push_back("rrs+tcp");
    schemes.push_back("rr+local");
    schemes.push_back("rr+usb");
    schemes.push_back("rr+pci");
    schemes.push_back("rr+bluetooth");

    std::vector<NodeInfo2> results = RobotRaconteurNode::s()->FindNodeByName(sname, schemes);
    return NodeInfo2VectorToOv(results);
}

void UpdateDetectedNodes()
{
    std::vector<std::string> schemes;
    schemes.push_back("rr+tcp");
    schemes.push_back("rrs+tcp");
    schemes.push_back("rr+local");
    schemes.push_back("rr+usb");
    schemes.push_back("rr+pci");
    schemes.push_back("rr+bluetooth");
    RobotRaconteurNode::s()->UpdateDetectedNodes(schemes);
}

octave_value GetDetectedNodes()
{
    std::vector<NodeDiscoveryInfo> o1 = RobotRaconteurNode::s()->GetDetectedNodes();
    Cell o(dim_vector(static_cast<octave_idx_type>(o1.size()), 1));
    for (size_t j = 0; j < o1.size(); j++)
    {
        o(static_cast<octave_idx_type>(j)) = octave_value(o1.at(j).NodeID.ToString());
    }
    return octave_value(o);
}

// ---------------------------------------------------------------------------------------------
// Constants
// ---------------------------------------------------------------------------------------------

namespace
{
struct constant_type
{
    std::string name;
    octave_value data;
};

struct obj_constant_type
{
    std::string name;
    std::vector<constant_type> data;
};
} // namespace

static octave_value eval_constant_expression(const std::string& command)
{
    octave_value_list out;
    std::string err_id;
    std::string err_msg;
    octave_value_list args;
    args(0) = octave_value(command);
    if (!OvTrapFeval("eval", args, 1, out, err_id, err_msg))
    {
        throw InvalidArgumentException("Invalid constant type");
    }
    if (out.length() < 1 || !out(0).is_defined())
    {
        throw InvalidArgumentException("Invalid constant type");
    }
    return out(0);
}

static constant_type convert_constant(const RR_SHARED_PTR<ConstantDefinition>& c1,
                                      std::vector<RR_SHARED_PTR<ConstantDefinition> >& constants)
{
    RR_SHARED_PTR<TypeDefinition> def = c1->Type;

    constant_type c;
    c.name = c1->Name;

    if (def->Type == DataTypes_string_t)
    {
        // Octave char arrays hold UTF-8 bytes
        std::string data_utf8 = c1->ValueToString();
        charNDArray ch(dim_vector(1, static_cast<octave_idx_type>(data_utf8.size())));
        if (!data_utf8.empty())
            memcpy(ch.fortran_vec(), data_utf8.data(), data_utf8.size());
        c.data = octave_value(ch, '\'');
        return c;
    }

    if (def->Type >= DataTypes_double_t && def->Type <= DataTypes_uint64_t)
    {
        if (def->ArrayType != DataTypes_ArrayTypes_multidimarray)
        {
            // The value is evaluated as Octave code below. Only allow numeric literals.
            if (!c1->VerifyValue())
                throw InvalidArgumentException("Invalid constant value");
            boost::shared_ptr<TypeDefinition> def2 = def->Clone();
            def2->Name = "";
            def2->RemoveContainers();
            def2->RemoveArray();

            if (def->ArrayType == DataTypes_ArrayTypes_array)
            {
                std::string command =
                    def2->ToString() + "([" + boost::trim_copy_if(c1->Value, boost::is_any_of("{}")) + "])'";
                c.data = eval_constant_expression(command);
                return c;
            }
            else
            {
                std::string command = def2->ToString() + "(" + c1->Value + ")";
                c.data = eval_constant_expression(command);
                return c;
            }
        }
    }

    if (def->Type == DataTypes_structure_t)
    {
        std::vector<ConstantDefinition_StructField> fields;
        fields = c1->ValueToStructFields();

        octave_scalar_map o;

        BOOST_FOREACH (ConstantDefinition_StructField& e, fields)
        {
            // Fields without a matching constant are left empty, as in the MATLAB binding
            octave_value field_value = Matrix();
            BOOST_FOREACH (RR_SHARED_PTR<ConstantDefinition>& e2, constants)
            {
                if (e2->Name == e.ConstantRefName)
                {
                    constant_type o1 = convert_constant(e2, constants);
                    field_value = o1.data;
                    break;
                }
            }
            o.assign(e.Name, field_value);
        }

        c.data = octave_value(o);
        return c;
    }

    throw InvalidArgumentException("Invalid constant type");
}

octave_value ServiceDefinitionConstants(const boost::shared_ptr<ServiceDefinition>& def)
{
    std::vector<constant_type> base_consts;
    std::vector<obj_constant_type> obj_consts;

    BOOST_FOREACH (std::string& e, def->Options)
    {
        if (boost::starts_with(e, "constant"))
        {
            try
            {
                RR_SHARED_PTR<ConstantDefinition> c = RR_MAKE_SHARED<ConstantDefinition>(def);
                c->FromString(e);

                std::vector<RR_SHARED_PTR<ConstantDefinition> > c2;
                constant_type c1 = convert_constant(c, c2);
                base_consts.push_back(c1);
            }
            catch (...)
            {
                OvWarning("", "Error converting constant");
            }
        }
    }

    BOOST_FOREACH (const RR_SHARED_PTR<ConstantDefinition>& c, def->Constants)
    {
        try
        {
            constant_type c1 = convert_constant(c, def->Constants);
            base_consts.push_back(c1);
        }
        catch (...)
        {
            OvWarning("", "Error converting constant");
        }
    }

    std::vector<boost::shared_ptr<ServiceEntryDefinition> > entries;
    boost::copy(def->NamedArrays, std::back_inserter(entries));
    boost::copy(def->Pods, std::back_inserter(entries));
    boost::copy(def->Structures, std::back_inserter(entries));
    boost::copy(def->Objects, std::back_inserter(entries));
    BOOST_FOREACH (boost::shared_ptr<ServiceEntryDefinition>& ee, entries)
    {
        obj_constant_type c2;
        c2.name = (ee)->Name;
        BOOST_FOREACH (std::string& e, (ee)->Options)
        {
            if (boost::starts_with(e, "constant"))
            {
                try
                {
                    RR_SHARED_PTR<ConstantDefinition> c = RR_MAKE_SHARED<ConstantDefinition>(ee);
                    c->FromString(e);

                    std::vector<RR_SHARED_PTR<ConstantDefinition> > c3;
                    constant_type c1 = convert_constant(c, c3);

                    c2.data.push_back(c1);
                }
                catch (...)
                {
                    OvWarning("", "Error converting constant");
                }
            }
        }

        BOOST_FOREACH (const RR_SHARED_PTR<ConstantDefinition>& c, (ee)->Constants)
        {
            try
            {
                constant_type c1 = convert_constant(c, (ee)->Constants);
                c2.data.push_back(c1);
            }
            catch (...)
            {
                OvWarning("", "Error converting constant");
            }
        }

        if (!c2.data.empty())
        {
            obj_consts.push_back(c2);
        }
    }

    BOOST_FOREACH (boost::shared_ptr<EnumDefinition>& ee, def->Enums)
    {
        obj_constant_type c2;
        c2.name = (ee)->Name;
        BOOST_FOREACH (EnumDefinitionValue& e, (ee)->Values)
        {
            constant_type c1;
            c1.name = e.Name;
            c1.data = CreateInt32Scalar(e.Value);
            c2.data.push_back(c1);
        }

        if (!c2.data.empty())
        {
            obj_consts.push_back(c2);
        }
    }

    octave_scalar_map o;

    BOOST_FOREACH (constant_type& e, base_consts)
    {
        o.assign(e.name, e.data);
    }

    BOOST_FOREACH (obj_constant_type& e, obj_consts)
    {
        octave_scalar_map f;
        BOOST_FOREACH (constant_type& ee, e.data)
        {
            f.assign(ee.name, ee.data);
        }
        o.assign(e.name, octave_value(f));
    }

    return octave_value(o);
}
