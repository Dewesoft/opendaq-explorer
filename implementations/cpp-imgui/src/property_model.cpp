#include "property_model.h"
#include "format.h"
#include <algorithm>
#include <cmath>

namespace
{
class SnapshotBuilder
{
public:
    std::vector<std::string> errors;

    std::vector<PropRow> rows(const daq::PropertyObjectPtr& object, const std::string& prefix)
    {
        std::vector<PropRow> out;
        std::vector<daq::PropertyPtr> props;
        read([&] { props = sdk::elements<daq::IProperty>(object.getVisibleProperties()); }, "Visible properties");
        if (props.empty())
            read(
                [&] {
                    for (const auto& p : sdk::elements<daq::IProperty>(object.getAllProperties()))
                        if (p.getVisible())
                            props.push_back(p);
                },
                "All properties");
        for (const auto& p : props)
            out.push_back(row(object, p, prefix));
        return out;
    }

private:
    template <typename F>
    void read(F&& f, const std::string& what)
    {
        std::string error;
        if (!sdk::guard(std::forward<F>(f), error))
            errors.push_back(what + ": " + error);
    }

    PropRow row(const daq::PropertyObjectPtr& owner, const daq::PropertyPtr& p, const std::string& prefix)
    {
        PropRow r;
        r.owner = owner;
        read([&] { r.name = sdk::str(p.getName()); }, "Property name");
        r.path = prefix.empty() ? r.name : prefix + "." + r.name;
        const std::string where = "Property " + r.path;
        read([&] { r.type = p.getValueType(); }, where + " type");
        read([&] { r.readOnly = p.getReadOnly(); }, where + " read-only flag");
        read([&] { r.value = owner.getPropertyValue(r.name); }, where + " value");
        read([&] { r.unit = sdk::unitSymbol(p.getUnit()); }, where + " unit");
        read(
            [&] {
                const auto mn = p.getMinValue();
                if (mn.assigned())
                    r.min = mn.getFloatValue();
                const auto mx = p.getMaxValue();
                if (mx.assigned())
                    r.max = mx.getFloatValue();
            },
            where + " limits");
        read([&] { r.defaultText = sdk::toText(p.getDefaultValue()); }, where + " default");
        read(
            [&] {
                for (const auto& s : sdk::listItems(p.getSuggestedValues()))
                {
                    r.suggested.push_back(s);
                    r.suggestedText.push_back(sdk::toText(s));
                }
            },
            where + " suggested values");
        read([&] { readSelection(r, p.getSelectionValues()); }, where + " selection values");
        read(
            [&] {
                const auto ref = p.getReferencedProperty();
                if (ref.assigned())
                    r.referenced = sdk::str(ref.getName());
            },
            where + " referenced property");
        read(
            [&] {
                const auto c = p.getCoercer();
                if (c.assigned())
                    r.coercer = sdk::str(c.getEval());
                const auto v = p.getValidator();
                if (v.assigned())
                    r.validator = sdk::str(v.getEval());
            },
            where + " coercer and validator");
        read([&] { r.description = sdk::str(p.getDescription()); }, where + " description");

        switch (r.type)
        {
            case daq::ctProc:
            case daq::ctFunc: read([&] { readCallable(r, p); }, where + " callable info"); break;
            case daq::ctObject:
            {
                const auto nested = r.value.assigned() ? r.value.asPtrOrNull<daq::IPropertyObject>() : daq::PropertyObjectPtr();
                if (nested.assigned())
                    r.children = rows(nested, r.path);
                break;
            }
            case daq::ctStruct: read([&] { readStruct(r); }, where + " struct fields"); break;
            case daq::ctEnumeration: read([&] { readEnum(r); }, where + " enumeration type"); break;
            case daq::ctList:
                read([&] { r.itemType = p.getItemType(); }, where + " item type");
                r.scalarList = r.itemType == daq::ctBool || r.itemType == daq::ctInt || r.itemType == daq::ctFloat ||
                               r.itemType == daq::ctString;
                r.itemCount = sdk::listItems(r.value).size();
                break;
            case daq::ctDict: r.itemCount = sdk::dictItems(r.value).size(); break;
            case daq::ctRatio:
                if (auto ratio = r.value.assigned() ? r.value.asPtrOrNull<daq::IRatio>() : daq::RatioPtr(); ratio.assigned())
                {
                    r.ratioNum = ratio.getNumerator();
                    r.ratioDen = ratio.getDenominator();
                }
                break;
            case daq::ctComplexNumber:
                if (auto c = r.value.assigned() ? r.value.asPtrOrNull<daq::IComplexNumber>() : daq::ComplexNumberPtr(); c.assigned())
                {
                    r.complexRe = c.getReal();
                    r.complexIm = c.getImaginary();
                }
                break;
            default: break;
        }

        if (r.type == daq::ctList)
            r.text = listText(r.value);
        else if (r.isSelection)
            r.text = r.selectedIndex >= 0 ? r.selection[static_cast<size_t>(r.selectedIndex)].label : sdk::toText(r.value);
        else if (r.type == daq::ctFloat && r.value.assigned())
            r.text = fmt_util::sig(static_cast<double>(r.value));
        else if (!r.isCallable() && r.type != daq::ctObject)
            r.text = sdk::toText(r.value);
        return r;
    }

    static void readSelection(PropRow& r, const daq::BaseObjectPtr& values)
    {
        if (!values.assigned())
            return;
        const std::string current = sdk::toText(r.value);
        if (values.asPtrOrNull<daq::IDict>().assigned())
        {
            r.isSelection = true;
            r.selectionIsDict = true;
            for (const auto& [k, v] : sdk::dictItems(values))
            {
                if (sdk::toText(k) == current)
                    r.selectedIndex = static_cast<int>(r.selection.size());
                r.selection.push_back({k, sdk::toText(v)});
            }
        }
        else if (values.asPtrOrNull<daq::IList>().assigned())
        {
            r.isSelection = true;
            const auto items = sdk::listItems(values);
            for (size_t i = 0; i < items.size(); ++i)
            {
                daq::BaseObjectPtr key = r.type == daq::ctInt ? daq::BaseObjectPtr(daq::Integer(static_cast<daq::Int>(i))) : items[i];
                if (r.type == daq::ctInt ? current == std::to_string(i) : sdk::toText(items[i]) == current)
                    r.selectedIndex = static_cast<int>(i);
                r.selection.push_back({key, sdk::toText(items[i])});
            }
        }
    }

    static void readCallable(PropRow& r, const daq::PropertyPtr& p)
    {
        const auto info = p.getCallableInfo();
        if (!info.assigned())
            return;
        const auto items = sdk::listItems(info.getArguments());
        for (size_t i = 0; i < items.size(); ++i)
        {
            ArgSpec a;
            if (auto ai = items[i].asPtrOrNull<daq::IArgumentInfo>(); ai.assigned())
            {
                a.name = sdk::str(ai.getName());
                a.type = ai.getType();
                if (a.type == daq::ctList || a.type == daq::ctDict)
                    a.itemType = ai.getItemType();
            }
            else if (auto st = items[i].asPtrOrNull<daq::IStruct>(); st.assigned() && st.hasField("Name") && st.hasField("Type"))
            {
                a.name = sdk::toText(st.get("Name"));
                const auto type = st.get("Type");
                if (type.assigned() && type.getCoreType() == daq::ctInt)
                    a.type = static_cast<daq::CoreType>(static_cast<int64_t>(type));
                else if (type.assigned() && type.getCoreType() == daq::ctEnumeration)
                    a.type = static_cast<daq::CoreType>(type.asPtr<daq::IEnumeration>().getIntValue());
                else
                {
                    r.argsValid = false;
                    r.argsProblem = "Argument " + std::to_string(i + 1) + " declares a type that cannot be read.";
                }
                if (st.hasField("ItemType"))
                {
                    const auto it = st.get("ItemType");
                    if (it.assigned() && it.getCoreType() == daq::ctInt)
                        a.itemType = static_cast<daq::CoreType>(static_cast<int64_t>(it));
                }
            }
            else
            {
                r.argsValid = false;
                r.argsProblem = "Argument " + std::to_string(i + 1) + " is not an argument description.";
            }
            r.args.push_back(a);
        }
    }

    static void readStruct(PropRow& r)
    {
        const auto st = r.value.assigned() ? r.value.asPtrOrNull<daq::IStruct>() : daq::StructPtr();
        if (!st.assigned())
            return;
        const auto type = st.getStructType();
        if (type.assigned())
            r.structName = sdk::str(type.getName());
        const auto names = sdk::listItems(st.getFieldNames());
        const auto values = sdk::listItems(st.getFieldValues());
        for (size_t i = 0; i < names.size(); ++i)
        {
            StructField f;
            f.name = sdk::toText(names[i]);
            if (i < values.size())
            {
                f.value = values[i];
                f.type = f.value.assigned() ? f.value.getCoreType() : daq::ctUndefined;
                f.text = f.type == daq::ctFloat ? fmt_util::sig(static_cast<double>(f.value)) : sdk::toText(f.value);
            }
            r.fields.push_back(std::move(f));
        }
    }

    static void readEnum(PropRow& r)
    {
        const auto e = r.value.assigned() ? r.value.asPtrOrNull<daq::IEnumeration>() : daq::EnumerationPtr();
        if (!e.assigned())
            return;
        const auto type = e.getEnumerationType();
        r.enumTypeName = sdk::str(type.getName());
        for (const auto& n : sdk::listItems(type.getEnumeratorNames()))
            r.enumNames.push_back(sdk::toText(n));
    }
};

std::string typeName(daq::CoreType t)
{
    return sdk::coreTypeName(t);
}
}

PropSnapshot buildSnapshot(const daq::PropertyObjectPtr& object)
{
    SnapshotBuilder b;
    PropSnapshot s;
    if (object.assigned())
        s.rows = b.rows(object, "");
    s.errors = std::move(b.errors);
    return s;
}

const PropRow* findRow(const std::vector<PropRow>& rows, const std::string& path)
{
    for (const auto& r : rows)
    {
        if (r.path == path)
            return &r;
        if (path.compare(0, r.path.size() + 1, r.path + ".") == 0)
            if (const PropRow* found = findRow(r.children, path))
                return found;
    }
    return nullptr;
}

std::string listText(const daq::BaseObjectPtr& list)
{
    std::string out;
    for (const auto& item : sdk::listItems(list))
    {
        if (!out.empty())
            out += ", ";
        out += item.assigned() && item.getCoreType() == daq::ctFloat ? fmt_util::plain(static_cast<double>(item)) : sdk::toText(item);
    }
    return out;
}

Parsed parseTyped(daq::CoreType type, daq::CoreType itemType, const std::string& text)
{
    Parsed p;
    switch (type)
    {
        case daq::ctBool:
        {
            const std::string t = fmt_util::trim(text);
            if (t == "true" || t == "True" || t == "1")
                p.value = daq::Boolean(true);
            else if (t == "false" || t == "False" || t == "0")
                p.value = daq::Boolean(false);
            else
            {
                p.message = "\"" + t + "\" is not a Bool; enter true or false.";
                return p;
            }
            break;
        }
        case daq::ctInt:
        {
            auto v = fmt_util::parseInt(text);
            if (!v)
            {
                p.message = "\"" + fmt_util::trim(text) + "\" is not an integer.";
                return p;
            }
            p.value = daq::Integer(*v);
            break;
        }
        case daq::ctFloat:
        {
            auto v = fmt_util::parseDouble(text);
            if (!v)
            {
                p.message = "\"" + fmt_util::trim(text) + "\" is not a number.";
                return p;
            }
            p.value = daq::Floating(*v);
            break;
        }
        case daq::ctString: p.value = daq::String(text); break;
        case daq::ctList:
        {
            auto list = daq::List<daq::IBaseObject>();
            const std::string t = fmt_util::trim(text);
            if (!t.empty())
            {
                const auto parts = fmt_util::split(t, ',');
                for (size_t i = 0; i < parts.size(); ++i)
                {
                    Parsed e = parseTyped(itemType == daq::ctUndefined ? daq::ctString : itemType, daq::ctUndefined,
                                          itemType == daq::ctString ? fmt_util::trim(parts[i]) : parts[i]);
                    if (!e.ok)
                    {
                        p.message = "Element " + std::to_string(i + 1) + ": " + e.message;
                        return p;
                    }
                    list.pushBack(e.value);
                }
            }
            p.value = list;
            break;
        }
        case daq::ctRatio:
        {
            const auto parts = fmt_util::split(text, '/');
            auto n = parts.size() == 2 ? fmt_util::parseInt(parts[0]) : std::nullopt;
            auto d = parts.size() == 2 ? fmt_util::parseInt(parts[1]) : std::nullopt;
            if (!n || !d)
            {
                p.message = "A ratio needs two integers.";
                return p;
            }
            if (*d == 0)
            {
                p.message = "The denominator cannot be zero.";
                return p;
            }
            p.value = daq::Ratio(*n, *d);
            break;
        }
        case daq::ctComplexNumber:
        {
            const auto parts = fmt_util::split(text, '+');
            auto re = parts.size() == 2 ? fmt_util::parseDouble(parts[0]) : std::nullopt;
            auto im = parts.size() == 2 ? fmt_util::parseDouble(parts[1]) : std::nullopt;
            if (!re || !im)
            {
                p.message = "A complex number needs two numbers.";
                return p;
            }
            p.value = daq::ComplexNumber(*re, *im);
            break;
        }
        default: p.message = "Values of type " + typeName(type) + " cannot be entered."; return p;
    }
    p.ok = true;
    return p;
}

Parsed parseRowText(const PropRow& row, const std::string& text)
{
    Parsed p = parseTyped(row.type, row.itemType, text);
    if (!p.ok || (row.type != daq::ctInt && row.type != daq::ctFloat))
        return p;
    double v = row.type == daq::ctInt ? static_cast<double>(static_cast<int64_t>(p.value)) : static_cast<double>(p.value);
    if (row.min && v < *row.min)
    {
        v = *row.min;
        p.clamped = true;
        p.message = "Clamped to the minimum, " + fmt_util::sig(v) + (row.unit.empty() ? "" : " " + row.unit) + ".";
    }
    else if (row.max && v > *row.max)
    {
        v = *row.max;
        p.clamped = true;
        p.message = "Clamped to the maximum, " + fmt_util::sig(v) + (row.unit.empty() ? "" : " " + row.unit) + ".";
    }
    if (p.clamped)
        p.value = row.type == daq::ctInt ? daq::BaseObjectPtr(daq::Integer(static_cast<daq::Int>(std::llround(v))))
                                         : daq::BaseObjectPtr(daq::Floating(v));
    return p;
}

Parsed structWithField(const PropRow& row, size_t field, const std::string& text)
{
    Parsed p;
    if (field >= row.fields.size())
        return p;
    const StructField& f = row.fields[field];
    Parsed v = parseTyped(f.type, daq::ctUndefined, text);
    if (!v.ok)
        return v;
    const auto st = row.value.asPtrOrNull<daq::IStruct>();
    if (!st.assigned())
    {
        p.message = "The value is not a struct.";
        return p;
    }
    auto builder = daq::StructBuilder(st);
    builder.set(f.name, v.value);
    p.value = builder.build();
    p.ok = true;
    return p;
}

bool sameValue(const PropRow& row, const daq::BaseObjectPtr& value)
{
    if (!row.value.assigned() || !value.assigned())
        return false;
    if (row.type == daq::ctFloat)
        return static_cast<double>(row.value) == static_cast<double>(value);
    if (row.type == daq::ctList)
        return listText(row.value) == listText(value);
    return sdk::toText(row.value) == sdk::toText(value);
}

ValueNode buildValueTree(const daq::BaseObjectPtr& value, const std::string& label)
{
    ValueNode n;
    n.label = label;
    if (!value.assigned())
    {
        n.value = "(none)";
        return n;
    }
    const auto ct = value.getCoreType();
    if (ct == daq::ctList)
    {
        n.container = true;
        const auto items = sdk::listItems(value);
        n.value = std::to_string(items.size()) + " items";
        for (size_t i = 0; i < items.size(); ++i)
            n.children.push_back(buildValueTree(items[i], "[" + std::to_string(i) + "]"));
    }
    else if (ct == daq::ctDict)
    {
        n.container = true;
        const auto items = sdk::dictItems(value);
        n.value = std::to_string(items.size()) + " items";
        for (const auto& [k, v] : items)
            n.children.push_back(buildValueTree(v, sdk::toText(k)));
    }
    else if (ct == daq::ctStruct && value.asPtrOrNull<daq::IStruct>().assigned())
    {
        n.container = true;
        const auto st = value.asPtr<daq::IStruct>();
        const auto names = sdk::listItems(st.getFieldNames());
        const auto values = sdk::listItems(st.getFieldValues());
        n.value = std::to_string(names.size()) + " fields";
        for (size_t i = 0; i < names.size() && i < values.size(); ++i)
            n.children.push_back(buildValueTree(values[i], sdk::toText(names[i])));
    }
    else
        n.value = ct == daq::ctFloat ? fmt_util::sig(static_cast<double>(value)) : sdk::toText(value);
    return n;
}
