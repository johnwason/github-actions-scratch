// Robot Raconteur native GNU Octave binding - generator clients
//
// Ported from the Robot Raconteur MATLAB MEX binding, Copyright 2011-2020 Wason Technology, LLC,
// Apache License 2.0.

#include "rr_octave.h"

#include <boost/bind/bind.hpp>

boost::mutex generators_lock;
int32_t generators_count = 0;
std::map<int32_t, boost::shared_ptr<OctGeneratorClient> > generators;

octave_value CreateGeneratorClientOv(int32_t id)
{
    octave_value_list a;
    a(0) = CreateInt32Scalar(RR_OCT_GENERATOR_CLIENT);
    a(1) = CreateInt32Scalar(id);
    return OvCallConstructor("RobotRaconteurGenerator", a);
}

namespace
{
octave_value empty_0x1() { return octave_value(Matrix(0, 1)); }

Cell gen_args(const octave_value& S)
{
    octave_value a = OvGetField(S, 1, "subs");
    if (!a.is_defined() || !a.iscell())
        throw InvalidArgumentException("RobotRaconteur object expects cell arguments");
    return a.cell_value();
}
} // namespace

OctGeneratorClient::OctGeneratorClient(const std::string& name, int32_t id, const RR_SHARED_PTR<ServiceStub>& stub,
                                       const RR_SHARED_PTR<TypeDefinition>& return_type,
                                       const RR_SHARED_PTR<TypeDefinition>& param_type)
    : GeneratorClientBase(name, id, stub)
{
    this->return_type = return_type;
    this->param_type = param_type;
    generatorid = 0;
}

std::string OctGeneratorClient::GetFunctionName(const octave_value& S)
{
    if (!S.is_defined() || !S.isstruct())
        throw InvalidArgumentException("RobotRaconteurOct error");

    int c1 = (int)OvNumel(S);

    if (c1 == 0)
        throw InvalidArgumentException("RobotRaconteur object expects 'dot' notation");

    std::string type = ovToString(OvGetField(S, 0, "type"));
    if (type != ".")
        throw InvalidArgumentException("RobotRaconteur object expects 'dot' notation");

    return ovToString(OvGetField(S, 0, "subs"));
}

octave_value OctGeneratorClient::subsref(const octave_value& S)
{
    if (!S.is_defined() || !S.isstruct())
        throw InvalidArgumentException("RobotRaconteurOct error");

    int c1 = (int)OvNumel(S);

    if (c1 == 0)
        throw InvalidArgumentException("RobotRaconteur object expects 'dot' notation");

    std::string type = ovToString(OvGetField(S, 0, "type"));
    if (type != ".")
        throw InvalidArgumentException("RobotRaconteur object expects 'dot' notation");

    if (!ovIsString(OvGetField(S, 0, "subs")))
        throw InvalidArgumentException("RobotRaconteur object expects 'dot' notation");

    std::string membername = ovToString(OvGetField(S, 0, "subs"));

    if (c1 != 2)
        throw InvalidArgumentException("GeneratorClient expects a function request");

    std::string type2 = ovToString(OvGetField(S, 1, "type"));
    if (type2 != "()")
        throw InvalidArgumentException("GeneratorClient expects a function request");

    Cell cell_args = gen_args(S);

    if (membername == "Next")
    {
        RR_INTRUSIVE_PTR<MessageElement> param;
        if (cell_args.numel() == 0)
        {
            if (param_type)
                throw InvalidArgumentException("GeneratorClient Next expects a parameter");
        }
        else if (cell_args.numel() == 1)
        {
            if (!param_type)
                throw InvalidArgumentException("GeneratorClient Next does not expect a parameter");
            param = PackOvToMessageElement(cell_args(0), param_type, GetStub());
        }
        else
        {
            throw InvalidArgumentException("GeneratorClient Next expects zero or one arguments");
        }
        try
        {
            RR_INTRUSIVE_PTR<MessageElement> res = NextBase(param);
            if (this->return_type)
            {
                return UnpackMessageElementToOv(res, return_type, GetStub());
            }
            else
            {
                return empty_0x1();
            }
        }
        catch (std::exception&)
        {
            boost::mutex::scoped_lock lock(generators_lock);
            generators.erase(generatorid);
            throw;
        }
    }

    if (membername == "TryNext")
    {
        RR_INTRUSIVE_PTR<MessageElement> param;
        if (cell_args.numel() == 0)
        {
            if (param_type)
                throw InvalidArgumentException("GeneratorClient TryNext expects a parameter");
        }
        else if (cell_args.numel() == 1)
        {
            if (!param_type)
                throw InvalidArgumentException("GeneratorClient TryNext does not expect a parameter");
            param = PackOvToMessageElement(cell_args(0), param_type, GetStub());
        }
        else
        {
            throw InvalidArgumentException("GeneratorClient TryNext expects zero or one arguments");
        }
        try
        {
            RR_INTRUSIVE_PTR<MessageElement> res = NextBase(param);
            octave_value ret;
            if (this->return_type)
            {
                ret = UnpackMessageElementToOv(res, return_type, GetStub());
            }
            else
            {
                ret = empty_0x1();
            }

            // Return cell array with "true" and ret
            Cell ret2(1, 2);
            ret2(0) = CreateLogicalScalar(true);
            ret2(1) = ret;
            return octave_value(ret2);
        }
        catch (StopIterationException&)
        {
            Cell ret2(1, 2);
            ret2(0) = CreateLogicalScalar(false);
            ret2(1) = empty_0x1();
            return octave_value(ret2);
        }
        catch (std::exception&)
        {
            boost::mutex::scoped_lock lock(generators_lock);
            generators.erase(generatorid);
            throw;
        }
    }

    if (membername == "Abort")
    {
        {
            boost::mutex::scoped_lock lock(generators_lock);
            generators.erase(generatorid);
        }

        if (cell_args.numel() != 0)
        {
            throw InvalidArgumentException("GeneratorClient Abort does not expect a parameter");
        }

        Abort();
        return empty_0x1();
    }

    if (membername == "Close")
    {
        {
            boost::mutex::scoped_lock lock(generators_lock);
            generators.erase(generatorid);
        }

        if (cell_args.numel() != 0)
        {
            throw InvalidArgumentException("GeneratorClient Close does not expect a parameter");
        }

        Close();
        return empty_0x1();
    }

    if (membername == "async_Next")
    {
        int c2 = (int)cell_args.numel();
        RR_INTRUSIVE_PTR<MessageElement> param;

        int pcount = 0;

        if (param_type)
        {
            if (c2 != 3 && c2 != 4)
                throw InvalidArgumentException("GeneratorClient AsyncNext expects parameter plus 2 or 3 arguments");
            param = PackOvToMessageElement(cell_args(0), param_type, GetStub());
            pcount = 1;
        }
        else
        {
            if (c2 != 2 && c2 != 3)
                throw InvalidArgumentException("GeneratorClient AsyncNext expects 2 or 3 arguments");
            pcount = 0;
        }

        OvPtr handler = MakeOvPtr(cell_args(pcount));
        OvPtr async_param = MakeOvPtr(cell_args(pcount + 1));

        int32_t timeout = RR_TIMEOUT_INFINITE;
        if (c2 == pcount + 3)
        {
            timeout = ovToTimeoutAdjusted(cell_args(pcount + 2));
        }

        try
        {
            AsyncNextBase(param,
                          boost::bind(&OctGeneratorClient::EndAsyncNext, shared_from_this(), RR_BOOST_PLACEHOLDERS(_1),
                                      RR_BOOST_PLACEHOLDERS(_2), handler, async_param),
                          timeout);
            return empty_0x1();
        }
        catch (std::exception&)
        {
            boost::mutex::scoped_lock lock(generators_lock);
            generators.erase(generatorid);
            throw;
        }
    }

    if (membername == "async_Close" || membername == "async_Abort")
    {
        int c2 = (int)cell_args.numel();

        if (c2 != 2 && c2 != 3)
            throw InvalidArgumentException("GeneratorClient " + membername + " expects 2 or 3 arguments");

        OvPtr handler = MakeOvPtr(cell_args(0));
        OvPtr async_param = MakeOvPtr(cell_args(1));

        int32_t timeout = RR_TIMEOUT_INFINITE;
        if (c2 == 3)
        {
            timeout = ovToTimeoutAdjusted(cell_args(2));
        }

        try
        {
            if (membername == "async_Close")
            {
                AsyncClose(boost::bind(&OctGeneratorClient::EndAsyncClose, shared_from_this(),
                                       RR_BOOST_PLACEHOLDERS(_1), handler, async_param),
                           timeout);
            }
            else
            {
                AsyncAbort(boost::bind(&OctGeneratorClient::EndAsyncClose, shared_from_this(),
                                       RR_BOOST_PLACEHOLDERS(_1), handler, async_param),
                           timeout);
            }
            return empty_0x1();
        }
        catch (std::exception&)
        {
            boost::mutex::scoped_lock lock(generators_lock);
            generators.erase(generatorid);
            throw;
        }
    }

    if (membername == "NextAll")
    {
        RR_INTRUSIVE_PTR<MessageElement> param;
        if (cell_args.numel() != 0)
        {
            throw InvalidArgumentException("GeneratorClient NextAll expects a parameter");
        }
        if (param_type)
        {
            throw InvalidArgumentException("GeneratorClient NextAll invalid generator, expects parameter");
        }

        try
        {
            std::vector<RR_INTRUSIVE_PTR<MessageElement> > res;
            try
            {
                while (true)
                {
                    res.push_back(NextBase(param));
                }
            }
            catch (StopIterationException&)
            {}

            Cell ov_ret(dim_vector(static_cast<octave_idx_type>(res.size()), 1));
            for (size_t i = 0; i < res.size(); i++)
            {
                if (return_type)
                {
                    ov_ret(static_cast<octave_idx_type>(i)) = UnpackMessageElementToOv(res.at(i), return_type, GetStub());
                }
                else
                {
                    ov_ret(static_cast<octave_idx_type>(i)) = empty_0x1();
                }
            }

            return octave_value(ov_ret);
        }
        catch (std::exception&)
        {
            boost::mutex::scoped_lock lock(generators_lock);
            generators.erase(generatorid);
            throw;
        }
    }

    throw InvalidArgumentException("Invalid function for generator client");
}

void OctGeneratorClient::subsasgn(const octave_value& S, const octave_value& value)
{
    RR_UNUSED(S);
    RR_UNUSED(value);
    throw InvalidArgumentException("Invalid for generator client");
}

// EndAsync* run on Robot Raconteur worker threads. They only queue the result on the stub; the
// handler is invoked by OctServiceStub::OctProcessRequests on the interpreter thread.

void OctGeneratorClient::EndAsyncNext(const RR_INTRUSIVE_PTR<MessageElement>& res,
                                      const RR_SHARED_PTR<RobotRaconteur::RobotRaconteurException>& err,
                                      const OvPtr& handler, const OvPtr& param)
{
    RR_SHARED_PTR<OctAsyncResult> ares;
    if (err)
    {
        ares = RR_MAKE_SHARED<OctAsyncResult>(handler, param, err);
        {
            boost::mutex::scoped_lock lock(generators_lock);
            generators.erase(generatorid);
        }
    }
    else
    {
        ares = RR_MAKE_SHARED<OctAsyncResult>(handler, param, RR_SHARED_PTR<RobotRaconteurException>());
    }

    if (return_type)
    {
        ares->return_type = return_type;
        if (!ares->error)
        {
            ares->return_value = res;
        }
    }

    RR_SHARED_PTR<OctServiceStub> stub;
    try
    {
        stub = RR_DYNAMIC_POINTER_CAST<OctServiceStub>(GetStub());
    }
    catch (std::exception&)
    {
        // Stub released; drop the result (OvPtr destruction is deferred to the interpreter thread)
        return;
    }
    if (!stub)
        return;
    boost::mutex::scoped_lock lock(stub->async_results_lock);
    stub->async_results.push(ares);
}

void OctGeneratorClient::EndAsyncClose(const RR_SHARED_PTR<RobotRaconteur::RobotRaconteurException>& err,
                                       const OvPtr& handler, const OvPtr& param)
{
    RR_SHARED_PTR<OctAsyncResult> ares;
    if (err)
    {
        ares = RR_MAKE_SHARED<OctAsyncResult>(handler, param, err);
        {
            boost::mutex::scoped_lock lock(generators_lock);
            generators.erase(generatorid);
        }
    }
    else
    {
        ares = RR_MAKE_SHARED<OctAsyncResult>(handler, param, RR_SHARED_PTR<RobotRaconteurException>());
    }

    RR_SHARED_PTR<OctServiceStub> stub;
    try
    {
        stub = RR_DYNAMIC_POINTER_CAST<OctServiceStub>(GetStub());
    }
    catch (std::exception&)
    {
        return;
    }
    if (!stub)
        return;
    boost::mutex::scoped_lock lock(stub->async_results_lock);
    stub->async_results.push(ares);
}
