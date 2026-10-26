#include "sdk_util.h"
#include "format.h"
#include <algorithm>

namespace sdk
{
std::vector<daq::BaseObjectPtr> listItems(const daq::BaseObjectPtr& list)
{
    std::vector<daq::BaseObjectPtr> out;
    if (!list.assigned())
        return out;
    const auto typed = list.asPtrOrNull<daq::IList>();
    if (!typed.assigned())
        return out;
    const daq::SizeT count = typed.getCount();
    for (daq::SizeT i = 0; i < count; ++i)
        out.push_back(typed.getItemAt(i));
    return out;
}

std::vector<std::pair<daq::BaseObjectPtr, daq::BaseObjectPtr>> dictItems(const daq::BaseObjectPtr& dict)
{
    std::vector<std::pair<daq::BaseObjectPtr, daq::BaseObjectPtr>> out;
    if (!dict.assigned())
        return out;
    const auto typed = dict.asPtrOrNull<daq::IDict>();
    if (!typed.assigned())
        return out;
    const auto keys = listItems(typed.getKeyList());
    const auto values = listItems(typed.getValueList());
    for (size_t i = 0; i < keys.size() && i < values.size(); ++i)
        out.emplace_back(keys[i], values[i]);
    return out;
}

std::string toText(const daq::BaseObjectPtr& value)
{
    if (!value.assigned())
        return std::string();
    try
    {
        switch (value.getCoreType())
        {
            case daq::ctBool: return static_cast<bool>(value) ? "True" : "False";
            case daq::ctInt: return std::to_string(static_cast<int64_t>(value));
            case daq::ctFloat: return fmt_util::sig(static_cast<double>(value));
            case daq::ctString: return value.asPtr<daq::IString>().toStdString();
            case daq::ctRatio:
            {
                auto r = value.asPtrOrNull<daq::IRatio>();
                if (r.assigned())
                    return std::to_string(r.getNumerator()) + "/" + std::to_string(r.getDenominator());
                break;
            }
            case daq::ctComplexNumber:
            {
                auto c = value.asPtrOrNull<daq::IComplexNumber>();
                if (c.assigned())
                    return fmt_util::sig(c.getReal()) + " + " + fmt_util::sig(c.getImaginary()) + " i";
                break;
            }
            case daq::ctEnumeration:
            {
                auto e = value.asPtrOrNull<daq::IEnumeration>();
                if (e.assigned())
                    return e.getValue().toStdString();
                break;
            }
            default: break;
        }
        return daq::StringPtr(value.toString()).toStdString();
    }
    catch (const std::exception& e)
    {
        return std::string("<") + errorText(e) + ">";
    }
}

std::string coreTypeName(daq::CoreType type)
{
    switch (type)
    {
        case daq::ctBool: return "Bool";
        case daq::ctInt: return "Int";
        case daq::ctFloat: return "Float";
        case daq::ctString: return "String";
        case daq::ctList: return "List";
        case daq::ctDict: return "Dict";
        case daq::ctRatio: return "Ratio";
        case daq::ctProc: return "Procedure";
        case daq::ctObject: return "Object";
        case daq::ctBinaryData: return "Binary";
        case daq::ctFunc: return "Function";
        case daq::ctComplexNumber: return "Complex number";
        case daq::ctStruct: return "Struct";
        case daq::ctEnumeration: return "Enumeration";
        default: return "Undefined";
    }
}

std::string sampleTypeName(daq::SampleType type)
{
    switch (type)
    {
        case daq::SampleType::Float32: return "Float32";
        case daq::SampleType::Float64: return "Float64";
        case daq::SampleType::UInt8: return "UInt8";
        case daq::SampleType::Int8: return "Int8";
        case daq::SampleType::UInt16: return "UInt16";
        case daq::SampleType::Int16: return "Int16";
        case daq::SampleType::UInt32: return "UInt32";
        case daq::SampleType::Int32: return "Int32";
        case daq::SampleType::UInt64: return "UInt64";
        case daq::SampleType::Int64: return "Int64";
        case daq::SampleType::RangeInt64: return "RangeInt64";
        case daq::SampleType::ComplexFloat32: return "ComplexFloat32";
        case daq::SampleType::ComplexFloat64: return "ComplexFloat64";
        case daq::SampleType::Binary: return "Binary";
        case daq::SampleType::String: return "String";
        case daq::SampleType::Struct: return "Struct";
        case daq::SampleType::Null: return "Null";
        default: return "Undefined";
    }
}

bool isNumericScalar(daq::SampleType type)
{
    switch (type)
    {
        case daq::SampleType::Float32:
        case daq::SampleType::Float64:
        case daq::SampleType::UInt8:
        case daq::SampleType::Int8:
        case daq::SampleType::UInt16:
        case daq::SampleType::Int16:
        case daq::SampleType::UInt32:
        case daq::SampleType::Int32:
        case daq::SampleType::UInt64:
        case daq::SampleType::Int64: return true;
        default: return false;
    }
}

std::string unitSymbol(const daq::UnitPtr& unit)
{
    return unit.assigned() ? str(unit.getSymbol()) : std::string();
}
}

namespace sdk
{
std::vector<FbType> functionBlockTypes(const daq::BaseObjectPtr& dict)
{
    std::vector<FbType> out;
    for (const auto& [key, value] : dictItems(dict))
    {
        FbType t;
        t.id = toText(key);
        t.name = t.id;
        if (auto type = value.asPtrOrNull<daq::IFunctionBlockType>(); type.assigned())
        {
            t.name = str(type.getName());
            t.description = str(type.getDescription());
            if (t.name.empty())
                t.name = t.id;
        }
        out.push_back(std::move(t));
    }
    std::sort(out.begin(), out.end(), [](const FbType& a, const FbType& b) {
        return a.name != b.name ? a.name < b.name : a.id < b.id;
    });
    return out;
}
}
