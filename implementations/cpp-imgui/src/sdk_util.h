#pragma once
#include <opendaq/opendaq.h>
#include <string>

namespace sdk
{
inline std::string str(const daq::StringPtr& s)
{
    return s.assigned() ? s.toStdString() : std::string();
}

inline std::string errorText(const std::exception& e)
{
    const std::string what = e.what();
    return what.empty() ? std::string("Unknown error") : what;
}

// Runs one SDK call; on failure stores the message and returns false. Every caller routes the
// message to a user-visible surface.
template <typename F>
bool guard(F&& f, std::string& error)
{
    try
    {
        f();
        return true;
    }
    catch (const std::exception& e)
    {
        error = errorText(e);
    }
    return false;
}

// Collection elements as base objects; callers query each for the interface they need, since
// typed wrappers do not check their elements.
std::vector<daq::BaseObjectPtr> listItems(const daq::BaseObjectPtr& list);
std::vector<std::pair<daq::BaseObjectPtr, daq::BaseObjectPtr>> dictItems(const daq::BaseObjectPtr& dict);

template <typename T>
std::vector<typename daq::InterfaceToSmartPtr<T>::SmartPtr> elements(const daq::BaseObjectPtr& list)
{
    std::vector<typename daq::InterfaceToSmartPtr<T>::SmartPtr> out;
    for (const auto& item : listItems(list))
    {
        auto typed = item.template asPtrOrNull<T, typename daq::InterfaceToSmartPtr<T>::SmartPtr>();
        if (typed.assigned())
            out.push_back(typed);
    }
    return out;
}

struct FbType
{
    std::string id;
    std::string name;
    std::string description;
};
// Function block types sorted by human-readable name, since the SDK reports them unordered.
std::vector<FbType> functionBlockTypes(const daq::BaseObjectPtr& dict);

// Text of any SDK value, for display.
std::string toText(const daq::BaseObjectPtr& value);
std::string coreTypeName(daq::CoreType type);
std::string sampleTypeName(daq::SampleType type);
bool isNumericScalar(daq::SampleType type);
std::string unitSymbol(const daq::UnitPtr& unit);
}
