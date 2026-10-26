#pragma once
#include "sdk_util.h"
#include <optional>
#include <string>
#include <vector>

struct ArgSpec
{
    std::string name;
    daq::CoreType type = daq::ctUndefined;
    daq::CoreType itemType = daq::ctUndefined;
};

struct SelectionEntry
{
    daq::BaseObjectPtr key;
    std::string label;
};

struct StructField
{
    std::string name;
    daq::CoreType type = daq::ctUndefined;
    daq::BaseObjectPtr value;
    std::string text;
};

// One property of the selected component, read in one pass; the editor draws only from these.
struct PropRow
{
    std::string path;
    std::string name;
    daq::CoreType type = daq::ctUndefined;
    bool readOnly = false;
    daq::BaseObjectPtr value;
    std::string text;
    std::string unit;
    std::optional<double> min;
    std::optional<double> max;
    std::string defaultText;
    std::vector<daq::BaseObjectPtr> suggested;
    std::vector<std::string> suggestedText;
    bool isSelection = false;
    bool selectionIsDict = false;
    std::vector<SelectionEntry> selection;
    int selectedIndex = -1;
    std::string referenced;
    std::string coercer;
    std::string validator;
    std::string description;
    daq::CoreType itemType = daq::ctUndefined;
    size_t itemCount = 0;
    bool scalarList = false;
    std::vector<ArgSpec> args;
    bool argsValid = true;
    std::string argsProblem;
    std::vector<StructField> fields;
    std::string structName;
    std::vector<std::string> enumNames;
    std::string enumTypeName;
    long long ratioNum = 0;
    long long ratioDen = 1;
    double complexRe = 0.0;
    double complexIm = 0.0;
    std::vector<PropRow> children;
    daq::PropertyObjectPtr owner;

    bool isCallable() const
    {
        return type == daq::ctProc || type == daq::ctFunc;
    }
    bool isGroup() const
    {
        return type == daq::ctObject || type == daq::ctStruct;
    }
};

struct PropSnapshot
{
    std::vector<PropRow> rows;
    std::vector<std::string> errors;
};

PropSnapshot buildSnapshot(const daq::PropertyObjectPtr& object);
const PropRow* findRow(const std::vector<PropRow>& rows, const std::string& path);

struct Parsed
{
    bool ok = false;
    daq::BaseObjectPtr value;
    std::string message;
    bool clamped = false;
};

// Parses field text by the row's value type, clamping numbers to min and max.
Parsed parseRowText(const PropRow& row, const std::string& text);
Parsed parseTyped(daq::CoreType type, daq::CoreType itemType, const std::string& text);
// The whole struct with one field replaced.
Parsed structWithField(const PropRow& row, size_t field, const std::string& text);
bool sameValue(const PropRow& row, const daq::BaseObjectPtr& value);
std::string listText(const daq::BaseObjectPtr& list);

struct ValueNode
{
    std::string label;
    std::string value;
    bool container = false;
    std::vector<ValueNode> children;
};
ValueNode buildValueTree(const daq::BaseObjectPtr& value, const std::string& label);
