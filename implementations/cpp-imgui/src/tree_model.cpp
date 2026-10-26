#include "tree_model.h"
#include "format.h"
#include <algorithm>
#include <functional>
#include <map>
#include <set>

namespace
{
constexpr char kSegmentSep = '\x1f';
constexpr char kTypeSep = '\x1e';
constexpr char kOrdinalSep = '\x1d';

class Walker
{
public:
    TreeModel model;

    explicit Walker(const TreeModel* previous)
        : previous_(previous)
    {
    }

    void walkRoot(const DeviceRoot& root)
    {
        rootConn_ = root.connStr;
        rootState_ = root.state;
        failedReads_ = 0;
        const size_t nodes = model.nodes.size(), roots = model.roots.size(), signals = model.valueSignals.size();
        walkDevice(root.device, -1);
        if (rootState_ == DevState::Reconnecting && failedReads_ > 0 && previousRoot(root.connStr) >= 0)
        {
            model.roots.resize(roots);
            model.valueSignals.resize(signals);
            reusePrevious(root.connStr, nodes);
        }
    }

    void finish()
    {
        std::map<std::string, int> counts;
        for (const auto& s : model.valueSignals)
            ++counts[s.label];
        for (auto& s : model.valueSignals)
        {
            if (counts[s.label] > 1)
            {
                const Node& n = model.nodes[static_cast<size_t>(s.node)];
                const Node* dev = model.at(n.device);
                s.label = (dev ? dev->name : n.connStr) + " / " + s.label;
            }
        }
    }

private:
    const TreeModel* previous_ = nullptr;
    int failedReads_ = 0;
    std::string rootConn_;
    DevState rootState_ = DevState::Connected;
    int rootDevice_ = -1;
    std::map<int, std::map<std::string, int>> segmentCounts_;
    std::set<std::string> listedSignals_;

    // A device that is reconnecting already shows that state on its glyph and dims its subtree;
    // reads that fail while the link is down are reported by that glyph, not as separate errors.
    template <typename F>
    void read(F&& f, const char* what)
    {
        std::string error;
        if (sdk::guard(std::forward<F>(f), error))
            return;
        ++failedReads_;
        if (rootState_ == DevState::Connected)
            model.readErrors.push_back(std::string(what) + ": " + error);
    }

    int previousRoot(const std::string& connStr) const
    {
        if (!previous_)
            return -1;
        for (int r : previous_->roots)
            if (previous_->nodes[static_cast<size_t>(r)].connStr == connStr)
                return r;
        return -1;
    }

    // Replaces the partial walk of a reconnecting device with what the previous refresh read.
    void reusePrevious(const std::string& connStr, size_t firstNode)
    {
        model.nodes.resize(firstNode);
        const int oldRoot = previousRoot(connStr);
        std::map<int, int> remap;
        std::function<int(int, int)> copy = [&](int oldIndex, int parent) {
            Node n = previous_->nodes[static_cast<size_t>(oldIndex)];
            const std::vector<int> oldChildren = n.children;
            const std::vector<int> oldInstances = n.instances;
            n.children.clear();
            n.instances.clear();
            n.parent = parent;
            const int index = static_cast<int>(model.nodes.size());
            model.nodes.push_back(std::move(n));
            remap[oldIndex] = index;
            for (int c : oldChildren)
            {
                const int nc = copy(c, index);
                model.nodes[static_cast<size_t>(index)].children.push_back(nc);
            }
            for (int i : oldInstances)
            {
                const int ni = copy(i, index);
                model.nodes[static_cast<size_t>(index)].instances.push_back(ni);
            }
            return index;
        };
        const int root = copy(oldRoot, -1);
        model.roots.push_back(root);
        for (size_t i = firstNode; i < model.nodes.size(); ++i)
        {
            Node& n = model.nodes[i];
            auto it = remap.find(n.device);
            n.device = it != remap.end() ? it->second : root;
            if (n.type == NodeType::Device)
                n.deviceState = rootState_;
        }
        for (const auto& vs : previous_->valueSignals)
            if (auto it = remap.find(vs.node); it != remap.end())
                model.valueSignals.push_back({it->second, vs.label, vs.globalId});
    }

    int add(Node node, int parent, bool asChild)
    {
        node.parent = parent;
        node.connStr = rootConn_;
        if (parent < 0)
            node.pathKey = rootConn_;
        else
        {
            std::string segment = std::string(nodeTypeTag(node.type)) + kTypeSep + node.name;
            const int seen = segmentCounts_[parent][segment]++;
            if (seen > 0)
                segment += kOrdinalSep + std::to_string(seen + 1);
            node.pathKey = model.nodes[static_cast<size_t>(parent)].pathKey + kSegmentSep + segment;
        }
        const int index = static_cast<int>(model.nodes.size());
        node.device = node.type == NodeType::Device && parent < 0 ? index : rootDevice_;
        model.nodes.push_back(std::move(node));
        if (parent < 0)
            model.roots.push_back(index);
        else if (asChild)
            model.nodes[static_cast<size_t>(parent)].children.push_back(index);
        return index;
    }

    void readCommon(Node& n, const daq::ComponentPtr& c)
    {
        n.component = c;
        read([&] { n.name = sdk::str(c.getName()); }, "Name");
        read([&] { n.globalId = sdk::str(c.getGlobalId()); }, "Global id");
        read([&] { n.active = c.getActive(); }, "Active");
        read([&] { n.visible = c.getVisible(); }, "Visible");
    }

    void readStatusDot(Node& n)
    {
        Dot dot = n.active ? Dot::Green : Dot::Grey;
        std::string tip = n.active ? "Active" : "Inactive";
        read(
            [&] {
                const auto container = n.component.getStatusContainer();
                if (!container.assigned())
                    return;
                const auto statuses = sdk::dictItems(container.getStatuses());
                std::string errTip, warnTip, all;
                for (const auto& [key, value] : statuses)
                {
                    const std::string name = sdk::toText(key);
                    const std::string val = sdk::toText(value);
                    std::string message;
                    read([&] { message = sdk::str(container.getStatusMessage(key.asPtr<daq::IString>())); }, "Status message");
                    const std::string line = name + ": " + val + (message.empty() ? "" : " — " + message);
                    if (val == "Error" && errTip.empty())
                        errTip = line;
                    else if (val == "Warning" && warnTip.empty())
                        warnTip = line;
                    all += "\n" + line;
                }
                tip += all;
                if (!errTip.empty())
                {
                    dot = Dot::Red;
                    tip = errTip;
                }
                else if (!warnTip.empty())
                {
                    dot = Dot::Orange;
                    tip = warnTip;
                }
            },
            "Statuses");
        n.dot = dot;
        n.dotTooltip = tip;
    }

    static void readDescriptor(Node& n, const daq::SignalPtr& signal, std::vector<std::string>& errors)
    {
        auto guarded = [&](auto&& f, const char* what) {
            std::string error;
            if (!sdk::guard(f, error))
                errors.push_back(std::string(what) + ": " + error);
        };
        DescriptorInfo& d = n.descriptor;
        daq::DataDescriptorPtr desc;
        guarded([&] { desc = signal.getDescriptor(); }, "Descriptor");
        if (!desc.assigned())
            return;
        d.present = true;
        guarded(
            [&] {
                d.sampleType = desc.getSampleType();
                const auto dims = desc.getDimensions();
                d.dimensions = dims.assigned() ? dims.getCount() : 0;
                d.unit = sdk::unitSymbol(desc.getUnit());
                const auto range = desc.getValueRange();
                if (range.assigned())
                {
                    d.hasRange = true;
                    d.rangeLow = static_cast<double>(range.getLowValue());
                    d.rangeHigh = static_cast<double>(range.getHighValue());
                }
                n.isDomain = desc.getTickResolution().assigned();
                if (d.dimensions == 1)
                {
                    const auto dim = sdk::listItems(dims).at(0).asPtr<daq::IDimension>();
                    d.dimensionName = sdk::str(dim.getName());
                    d.dimensionUnit = sdk::unitSymbol(dim.getUnit());
                    for (const auto& label : sdk::listItems(dim.getLabels()))
                        {
                            const auto ct = label.getCoreType();
                            d.dimensionValues.push_back(ct == daq::ctInt || ct == daq::ctFloat ? static_cast<double>(label)
                                                                                               : static_cast<double>(d.dimensionValues.size()));
                            d.dimensionLabels.push_back(sdk::toText(label));
                        }
                }
            },
            "Descriptor");
        guarded(
            [&] {
                const auto domain = signal.getDomainSignal();
                if (!domain.assigned())
                    return;
                const auto dd = domain.getDescriptor();
                if (!dd.assigned())
                    return;
                d.hasDomain = true;
                const auto res = dd.getTickResolution();
                if (res.assigned() && res.getDenominator() != 0)
                    d.tickResolution = static_cast<double>(res.getNumerator()) / static_cast<double>(res.getDenominator());
                const std::string origin = sdk::str(dd.getOrigin());
                d.origin = origin.empty() ? 0.0 : fmt_util::parseOrigin(origin).value_or(0.0);
            },
            "Domain descriptor");
    }

    int addSignal(const daq::SignalPtr& signal, int parent, const std::string& owner, bool lifted)
    {
        Node n;
        n.type = NodeType::Signal;
        readCommon(n, signal);
        std::vector<std::string> descriptorErrors;
        readDescriptor(n, signal, descriptorErrors);
        failedReads_ += static_cast<int>(descriptorErrors.size());
        if (rootState_ == DevState::Connected)
            model.readErrors.insert(model.readErrors.end(), descriptorErrors.begin(), descriptorErrors.end());
        if (n.isDomain)
            return -1;
        readStatusDot(n);
        const int index = add(std::move(n), parent, true);
        const Node& added = model.nodes[static_cast<size_t>(index)];
        const std::string id = signalKey(added);
        if (!lifted && listedSignals_.insert(id).second)
            model.valueSignals.push_back({index, owner + " / " + added.name, added.globalId});
        return index;
    }

    void addSignals(const daq::BaseObjectPtr& list, int parent, const std::string& owner, bool lifted)
    {
        for (const auto& s : sdk::elements<daq::ISignal>(list))
            addSignal(s, parent, owner, lifted);
    }

    void liftInstanceSignals(int host, int instance)
    {
        const Node inst = model.nodes[static_cast<size_t>(instance)];
        for (int c : inst.children)
        {
            const Node& child = model.nodes[static_cast<size_t>(c)];
            if (child.type == NodeType::Signal)
            {
                Node copy = child;
                copy.children.clear();
                add(std::move(copy), host, true);
            }
        }
        for (int nested : inst.instances)
            liftInstanceSignals(host, nested);
    }

    int walkFunctionBlock(const daq::FunctionBlockPtr& fb, int parent, bool asChild, bool asInstance)
    {
        Node n;
        const bool isChannel = fb.asPtrOrNull<daq::IChannel>().assigned();
        n.type = isChannel ? NodeType::Channel : NodeType::FunctionBlock;
        n.isInstance = asInstance;
        readCommon(n, fb);
        readStatusDot(n);
        const std::string owner = n.name;
        const int index = add(std::move(n), parent, asChild);

        daq::BaseObjectPtr ports;
        read([&] { ports = fb.getInputPorts(); }, "Input ports");
        for (const auto& port : sdk::elements<daq::IInputPort>(ports))
        {
            Node p;
            p.type = NodeType::InputPort;
            readCommon(p, port);
            readStatusDot(p);
            read([&] { p.requiresSignal = port.getRequiresSignal(); }, "Requires signal");
            read(
                [&] {
                    const auto s = port.getSignal();
                    p.portConnected = s.assigned();
                    if (s.assigned())
                        p.portSignalId = sdk::str(s.getGlobalId());
                },
                "Connected signal");
            add(std::move(p), index, true);
        }

        daq::BaseObjectPtr children;
        read([&] { children = fb.getFunctionBlocks(); }, "Function blocks");
        if (isChannel)
        {
            for (const auto& child : sdk::elements<daq::IFunctionBlock>(children))
                walkFunctionBlock(child, index, true, false);
        }
        else
        {
            std::vector<sdk::FbType> typeList;
            read([&] { typeList = sdk::functionBlockTypes(fb.getAvailableFunctionBlockTypes()); }, "Function block types");
            std::vector<int> instances;
            for (const auto& child : sdk::elements<daq::IFunctionBlock>(children))
                instances.push_back(walkFunctionBlock(child, index, false, true));
            Node& self = model.nodes[static_cast<size_t>(index)];
            self.fbTypes = std::move(typeList);
            self.instances = instances;
            self.isHost = !self.fbTypes.empty() || !instances.empty();
        }

        daq::BaseObjectPtr signals;
        read([&] { signals = fb.getSignals(); }, "Signals");
        addSignals(signals, index, owner, false);
        for (int inst : std::vector<int>(model.nodes[static_cast<size_t>(index)].instances))
            liftInstanceSignals(index, inst);
        return index;
    }

    void walkDevice(const daq::DevicePtr& device, int parent)
    {
        Node n;
        n.type = NodeType::Device;
        readCommon(n, device);
        n.deviceState = rootState_;
        const std::string owner = n.name;
        const int index = add(std::move(n), parent, true);
        if (parent < 0)
        {
            rootDevice_ = index;
            model.nodes[static_cast<size_t>(index)].device = index;
        }

        daq::BaseObjectPtr channels, fbs, devices, signals;
        read([&] { channels = device.getChannels(); }, "Channels");
        read([&] { fbs = device.getFunctionBlocks(); }, "Function blocks");
        read([&] { devices = device.getDevices(); }, "Sub-devices");
        const auto channelList = sdk::elements<daq::IChannel>(channels);
        const auto fbList = sdk::elements<daq::IFunctionBlock>(fbs);
        if (!channelList.empty())
        {
            Node folder;
            folder.type = NodeType::Folder;
            folder.name = "Channels";
            const int f = add(std::move(folder), index, true);
            for (const auto& ch : channelList)
                walkFunctionBlock(ch, f, true, false);
        }
        if (!fbList.empty())
        {
            Node folder;
            folder.type = NodeType::Folder;
            folder.name = "Function blocks";
            const int f = add(std::move(folder), index, true);
            for (const auto& fb : fbList)
                walkFunctionBlock(fb, f, true, false);
        }
        for (const auto& sub : sdk::elements<daq::IDevice>(devices))
            walkDevice(sub, index);
        if (channelList.empty())
        {
            read([&] { signals = device.getSignals(); }, "Signals");
            const auto list = sdk::elements<daq::ISignal>(signals);
            if (!list.empty())
            {
                Node folder;
                folder.type = NodeType::Folder;
                folder.name = "Signals";
                const int f = add(std::move(folder), index, true);
                for (const auto& s : list)
                    addSignal(s, f, owner, false);
                if (model.nodes[static_cast<size_t>(f)].children.empty())
                    model.nodes[static_cast<size_t>(index)].children.pop_back();
            }
        }
    }
};
}

const char* nodeTypeTag(NodeType type)
{
    switch (type)
    {
        case NodeType::Device: return "device";
        case NodeType::Folder: return "folder";
        case NodeType::Channel: return "channel";
        case NodeType::FunctionBlock: return "functionBlock";
        case NodeType::InputPort: return "inputPort";
        case NodeType::Signal: return "signal";
    }
    return "node";
}

std::string signalKey(const Node& n)
{
    if (!n.globalId.empty())
        return n.globalId;
    char buf[32];
    std::snprintf(buf, sizeof buf, "@%p", static_cast<void*>(n.component.getObject()));
    return buf;
}

TreeModel buildTreeModel(const std::vector<DeviceRoot>& devices, const TreeModel* previous)
{
    Walker w(previous);
    for (const auto& d : devices)
        w.walkRoot(d);
    w.finish();
    return std::move(w.model);
}

std::vector<int> preorder(const TreeModel& model)
{
    std::vector<int> out;
    std::function<void(int)> visit = [&](int i) {
        out.push_back(i);
        for (int c : model.nodes[static_cast<size_t>(i)].children)
            visit(c);
    };
    for (int r : model.roots)
        visit(r);
    return out;
}
