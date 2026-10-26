#pragma once
#include "sdk_util.h"
#include "streaming.h"
#include <string>
#include <vector>

enum class NodeType
{
    Device,
    Folder,
    Channel,
    FunctionBlock,
    InputPort,
    Signal
};

enum class DevState
{
    Disconnected,
    Connecting,
    Connected,
    Reconnecting,
    Unreachable,
    Disconnecting
};

enum class Dot
{
    Green,
    Grey,
    Orange,
    Red
};

const char* nodeTypeTag(NodeType type);

struct Node
{
    NodeType type = NodeType::Folder;
    std::string name;
    std::string globalId;
    std::string connStr;
    daq::ComponentPtr component;
    int parent = -1;
    std::vector<int> children;
    std::string pathKey;
    int device = -1;

    Dot dot = Dot::Green;
    std::string dotTooltip;
    bool active = true;
    bool visible = true;
    DevState deviceState = DevState::Connected;

    bool isHost = false;
    bool isInstance = false;
    std::vector<int> instances;
    std::vector<sdk::FbType> fbTypes;

    bool requiresSignal = false;
    bool portConnected = false;
    std::string portSignalId;

    bool isDomain = false;
    DescriptorInfo descriptor;
};

struct DeviceRoot
{
    std::string connStr;
    daq::DevicePtr device;
    DevState state = DevState::Connected;
};

struct ValueSignalRef
{
    int node = -1;
    std::string label;
    std::string globalId;
};

struct TreeModel
{
    std::vector<Node> nodes;
    std::vector<int> roots;
    std::vector<ValueSignalRef> valueSignals;
    std::vector<std::string> readErrors;

    const Node* at(int index) const
    {
        return index >= 0 && index < static_cast<int>(nodes.size()) ? &nodes[static_cast<size_t>(index)] : nullptr;
    }
};

// Walks every connected device once and builds the plain model both trees draw from.
// For a Reconnecting device whose reads fail, the previous model's subtree for it is kept.
TreeModel buildTreeModel(const std::vector<DeviceRoot>& devices, const TreeModel* previous);

std::string signalKey(const Node& n);

// Identity matching: first node in tree order with the stored global id; only when the id is
// empty or unmatched, the first node with the bare name and, when stored, the owning device.
struct MatchResult
{
    int node = -1;
    bool byId = false;
};
template <typename Pred>
MatchResult matchIdentity(const TreeModel& model, const std::string& gid, const std::string& name,
                          const std::string& connStr, Pred eligible);

std::vector<int> preorder(const TreeModel& model);

template <typename Pred>
MatchResult matchIdentity(const TreeModel& model, const std::string& gid, const std::string& name,
                          const std::string& connStr, Pred eligible)
{
    MatchResult result;
    const auto order = preorder(model);
    if (!gid.empty())
        for (int i : order)
        {
            const Node& n = model.nodes[static_cast<size_t>(i)];
            if (eligible(n) && n.globalId == gid)
                return {i, true};
        }
    if (name.empty())
        return result;
    for (int i : order)
    {
        const Node& n = model.nodes[static_cast<size_t>(i)];
        if (eligible(n) && n.name == name && (connStr.empty() || n.connStr == connStr))
            return {i, false};
    }
    return result;
}
