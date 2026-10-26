#include "app.h"
#include "format.h"
#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <sstream>

namespace
{
constexpr double kRetryIntervals[] = {2, 4, 8, 16, 32};
constexpr double kRetryCeiling = 60;
constexpr size_t kPreviewLimit = 8;

const char* tabName(Tab t)
{
    switch (t)
    {
        case Tab::Configuration: return "configuration";
        case Tab::LiveView: return "liveView";
        default: return "devices";
    }
}

bool isPropertyEvent(const std::string& name)
{
    return name == "PropertyValueChanged" || name == "PropertyObjectUpdateEnd";
}

std::string rootOfKey(const std::string& key)
{
    const size_t p = key.find('\x1f');
    return p == std::string::npos ? key : key.substr(0, p);
}
}

App::App(std::function<void()> wake)
    : wake_(std::move(wake))
    , flags_(std::make_shared<ChangeFlags>())
{
    flags_->wake = wake_;
}

App::~App() = default;

void App::start()
{
    const auto file = Settings::defaultDirectory() / "settings.ini";
    if (auto problem = settings_.load(file))
        showError("Settings could not be read", *problem);
    loadLayout();

    std::string error;
    const bool created = sdk::guard(
        [&] {
            std::string modulePath;
            if (const char* env = std::getenv("OPENDAQ_MODULES_PATH"); env && *env)
                modulePath = env;
            instance_ = daq::Instance(modulePath);
        },
        error);
    if (!created)
    {
        showError("openDAQ could not start", error);
        worker_ = std::make_unique<Worker>(wake_);
        return;
    }

    daq::TypeManagerPtr typeManager;
    if (!sdk::guard([&] { typeManager = instance_.getContext().getTypeManager(); }, error))
        showError("openDAQ could not start", error);
    typeManager_ = typeManager;
    pool_ = std::make_unique<ReaderPool>(wake_, typeManager);

    auto flags = flags_;
    if (!sdk::guard(
            [&] {
                instance_.getContext().getOnCoreEvent() +=
                    [flags](daq::ComponentPtr&, daq::CoreEventArgsPtr& args) {
                        const std::string name = args.assigned() ? sdk::str(args.getEventName()) : std::string();
                        if (isPropertyEvent(name) || name == "TypeAdded" || name == "TypeRemoved")
                            return;
                        flags->refresh = true;
                        flags->wake();
                    };
            },
            error))
        showError("Live updates unavailable", "Subscribing to the instance's core events failed:\n" + error);

    for (const auto& conn : persisted_)
    {
        DeviceEntry e;
        e.connStr = conn;
        e.name = conn;
        e.persisted = true;
        e.state = DevState::Connecting;
        entries_.push_back(e);
    }
    worker_ = std::make_unique<Worker>(wake_);
    startupInFlight_ = true;
    for (const auto& conn : persisted_)
        connectDevice(conn, true);
    startDiscovery();
}

void App::post(Cmd cmd, const std::string& busyKey, std::function<void(CmdResult&)> run, CmdResult seed)
{
    if (!worker_)
        return;
    if (!busyKey.empty())
        busyKeys_.insert(busyKey);
    worker_->post(Command{cmd, busyKey, std::move(run), std::move(seed)});
}

void App::showError(const std::string& title, const std::string& text)
{
    errors_.push_back({title, text});
}

void App::reportReadErrors(const std::vector<std::string>& errors)
{
    for (const auto& e : errors)
        if (reportedReadErrors_.insert(e).second)
            showError("Reading from the device failed", e);
}

DeviceEntry* App::entry(const std::string& connStr)
{
    for (auto& e : entries_)
        if (e.connStr == connStr)
            return &e;
    return nullptr;
}

std::vector<DeviceEntry*> App::orderedEntries()
{
    std::vector<DeviceEntry*> out;
    for (const auto& conn : persisted_)
        if (auto* e = entry(conn))
            out.push_back(e);
    std::vector<DeviceEntry*> rest;
    for (auto& e : entries_)
        if (std::find(persisted_.begin(), persisted_.end(), e.connStr) == persisted_.end())
            rest.push_back(&e);
    std::stable_sort(rest.begin(), rest.end(), [](const DeviceEntry* a, const DeviceEntry* b) {
        return a->name != b->name ? a->name < b->name : a->connStr < b->connStr;
    });
    out.insert(out.end(), rest.begin(), rest.end());
    return out;
}

void App::bumpRegistry()
{
    ++registryVersion_;
}

void App::persistDeviceList()
{
    settings_.setList("devices/connected", persisted_);
    saveSettings();
}

void App::connectDevice(const std::string& connStr, bool automatic)
{
    DeviceEntry* e = entry(connStr);
    if (!e)
        return;
    daq::DevicePtr old = e->device;
    e->state = DevState::Connecting;
    bumpRegistry();
    daq::InstancePtr instance = instance_;
    CmdResult seed;
    seed.connStr = connStr;
    seed.automatic = automatic;
    post(Cmd::Connect, "device:" + connStr,
         [instance, connStr, old](CmdResult& r) {
             if (old.assigned())
             {
                 std::string removal;
                 if (!sdk::guard([&] { instance.removeDevice(old); }, removal))
                     r.title = "The previous device object could not be removed: " + removal;
             }
             r.device = instance.addDevice(connStr);
             const auto info = r.device.getInfo();
             r.name = info.assigned() ? sdk::str(info.getName()) : std::string();
             if (r.name.empty())
                 r.name = sdk::str(r.device.getName());
             bool configurable = connStr.rfind("daq.ns://", 0) != 0;
             if (configurable && info.assigned())
             {
                 const auto caps = sdk::elements<daq::IServerCapability>(info.getServerCapabilities());
                 if (!caps.empty())
                 {
                     configurable = false;
                     for (const auto& c : caps)
                     {
                         const auto t = c.getProtocolType();
                         if (t == daq::ProtocolType::Configuration || t == daq::ProtocolType::ConfigurationAndStreaming)
                             configurable = true;
                     }
                 }
             }
             r.viewOnly = !configurable;
         },
         seed);
}

void App::requestDisconnect(const std::string& connStr)
{
    DeviceEntry* e = entry(connStr);
    if (!e)
        return;
    e->state = DevState::Disconnecting;
    e->nextRetry = 0.0;
    bumpRegistry();
    busyKeys_.insert("device:" + connStr);
    pendingDisconnects_.push_back(connStr);
    refreshPending_ = true;
}

void App::startDiscovery()
{
    discoveryInFlight_ = true;
    daq::InstancePtr instance = instance_;
    post(Cmd::Discover, "rescan", [instance](CmdResult& r) {
        for (const auto& info : sdk::elements<daq::IDeviceInfo>(instance.getAvailableDevices()))
        {
            DiscoveredDevice d;
            d.connStr = sdk::str(info.getConnectionString());
            d.name = sdk::str(info.getName());
            if (!d.connStr.empty())
                r.found.push_back(d);
        }
    });
}

void App::scheduleRetry(DeviceEntry& e, bool advance)
{
    if (advance)
        ++e.retryIndex;
    else
        e.retryIndex = 0;
    const int n = static_cast<int>(sizeof kRetryIntervals / sizeof kRetryIntervals[0]);
    const double interval = e.retryIndex < n ? kRetryIntervals[e.retryIndex] : kRetryCeiling;
    e.nextRetry = now_ + interval;
    e.state = DevState::Unreachable;
}

void App::runRetries(double now)
{
    for (auto& e : entries_)
        if (e.state == DevState::Unreachable && e.nextRetry > 0.0 && now >= e.nextRetry && !busy("device:" + e.connStr))
        {
            e.nextRetry = 0.0;
            connectDevice(e.connStr, true);
            busyKeys_.insert("retry:" + e.connStr);
        }
}

void App::mergeDiscovery(const std::vector<DiscoveredDevice>& found)
{
    for (auto& e : entries_)
        e.discovered = false;
    for (const auto& d : found)
    {
        if (DeviceEntry* e = entry(d.connStr))
        {
            e->discovered = true;
            if (e->state != DevState::Connected && e->state != DevState::Reconnecting && !d.name.empty() &&
                !e->device.assigned())
                e->name = d.name;
            continue;
        }
        DeviceEntry e;
        e.connStr = d.connStr;
        e.name = d.name.empty() ? d.connStr : d.name;
        e.discovered = true;
        entries_.push_back(e);
    }
    entries_.erase(std::remove_if(entries_.begin(), entries_.end(),
                                  [](const DeviceEntry& e) {
                                      return !e.discovered && !e.persisted && e.state == DevState::Disconnected &&
                                             !e.device.assigned();
                                  }),
                   entries_.end());
    bumpRegistry();
}

void App::applyResult(CmdResult& r)
{
    if (!r.busyKey.empty())
        busyKeys_.erase(r.busyKey);
    refreshPending_ = true;
    switch (r.cmd)
    {
        case Cmd::Connect:
        {
            const bool wasRetry = busyKeys_.erase("retry:" + r.connStr) > 0;
            DeviceEntry* e = entry(r.connStr);
            if (!e)
                break;
            if (e->state == DevState::Disconnecting || e->state == DevState::Disconnected)
                break;
            if (!r.title.empty())
                showError("Reconnect: " + e->name, r.connStr + "\n" + r.title);
            if (r.ok)
            {
                e->device = r.device;
                if (!r.name.empty())
                    e->name = r.name;
                e->viewOnly = r.viewOnly;
                e->state = DevState::Connected;
                e->lastError = r.title;
                e->retryIndex = 0;
                e->nextRetry = 0.0;
                if (!r.automatic && !e->persisted)
                {
                    e->persisted = true;
                    persisted_.push_back(e->connStr);
                    persistDeviceList();
                }
            }
            else
            {
                e->device = nullptr;
                e->lastError = r.title.empty() ? r.error : r.title + "\n" + r.error;
                if (r.automatic)
                    scheduleRetry(*e, wasRetry);
                else
                {
                    e->state = DevState::Disconnected;
                    showError("Connect failed: " + e->name, r.connStr + "\n" + r.error);
                }
            }
            bumpRegistry();
            break;
        }
        case Cmd::Disconnect:
        {
            if (DeviceEntry* e = entry(r.connStr))
            {
                e->state = DevState::Disconnected;
                e->device = nullptr;
                e->retryIndex = 0;
                e->nextRetry = 0.0;
                bumpRegistry();
            }
            if (!r.ok)
                showError("Disconnect failed: " + r.name, r.connStr + "\n" + r.error);
            break;
        }
        case Cmd::Discover:
        {
            discoveryInFlight_ = false;
            startupInFlight_ = false;
            if (r.ok)
                mergeDiscovery(r.found);
            else
                showError("Device scan failed", r.error);
            break;
        }
        case Cmd::WriteProperty:
        {
            if (r.ok)
            {
                if (r.title.empty())
                    rowMessages_.erase(r.path);
                else
                    rowMessages_[r.path] = {r.title, false, {}};
            }
            else
            {
                const PropRow* row = findRow(snapshot_.rows, r.path);
                rowMessages_[r.path] = {r.error, true, row ? row->text : std::string()};
            }
            break;
        }
        case Cmd::Invoke:
        {
            if (modal_ == ModalKind::Callable && callable_.token == r.token)
            {
                callable_.busy = false;
                callable_.hasOutcome = true;
                callable_.ok = r.ok;
                callable_.error = r.error;
                callable_.result = r.ok && callable_.row.type == daq::ctFunc ? buildValueTree(r.value, "Result") : ValueNode{};
            }
            break;
        }
        case Cmd::AutoInstance:
            if (!r.ok)
            {
                autoInstanceMessage_ = "Creating an instance failed: " + r.error;
                autoInstanceHost_ = r.gid;
            }
            break;
        case Cmd::RemoveFunctionBlock:
            if (r.ok)
            {
                configSel_ = {r.gid, r.name, r.connStr, 0};
                configRestoring_ = false;
                ++configSelectionSerial_;
                selectionPending_ = true;
                shared_ = {r.gid, r.name, r.connStr, shared_.version + 1};
                configHandled_ = shared_.version;
                storeSelection();
            }
            else
                showError(r.title, r.error);
            break;
        case Cmd::LoadConfig:
        case Cmd::SaveConfig:
            // A fast operation still gets the one frame that shows the busy dialog.
            if (modal_ == ModalKind::Busy)
            {
                if (busyDrawn_)
                    modal_ = ModalKind::None;
                else
                    busyDone_ = true;
            }
            if (!r.ok)
                showError(r.title, r.error);
            break;
        default:
            if (!r.ok)
                showError(r.title, r.error);
            break;
    }
}

void App::deriveConnectionStates()
{
    std::vector<std::string> errors;
    std::set<std::string> presentIds;
    std::set<const void*> presentPtrs;
    std::string presenceError;
    const bool presenceKnown = sdk::guard(
        [&] {
            for (const auto& d : sdk::elements<daq::IDevice>(instance_.getRootDevice().getDevices()))
            {
                presentPtrs.insert(d.getObject());
                presentIds.insert(sdk::str(d.getGlobalId()));
            }
        },
        presenceError);
    if (!presenceKnown)
        errors.push_back("Connected devices: " + presenceError);

    for (auto& e : entries_)
    {
        if (!e.device.assigned() || (e.state != DevState::Connected && e.state != DevState::Reconnecting))
            continue;
        const DevState before = e.state;
        std::string gid, err;
        if (!sdk::guard([&] { gid = sdk::str(e.device.getGlobalId()); }, err))
            errors.push_back("Global id of " + e.connStr + ": " + err);
        if (presenceKnown && !presentPtrs.count(e.device.getObject()) && !presentIds.count(gid))
        {
            e.lastError = "The device was removed from the instance without a disconnect.";
            scheduleRetry(e, false);
            bumpRegistry();
            continue;
        }
        bool reconnecting = false, unrecoverable = false;
        if (!sdk::guard(
                [&] {
                    for (const auto& [k, v] : sdk::dictItems(e.device.getConnectionStatusContainer().getStatuses()))
                    {
                        const std::string value = sdk::toText(v);
                        if (value == "Reconnecting")
                            reconnecting = true;
                        if (sdk::toText(k) == "ConfigurationStatus" && value == "Unrecoverable")
                            unrecoverable = true;
                    }
                },
                err))
            errors.push_back("Connection status of " + e.connStr + ": " + err);
        if (!sdk::guard([&] { e.locked = e.device.isLocked(); }, err))
            errors.push_back("Lock state of " + e.connStr + ": " + err);
        if (unrecoverable)
        {
            e.lastError = "The SDK reported the configuration connection as unrecoverable.";
            scheduleRetry(e, false);
        }
        else
            e.state = reconnecting ? DevState::Reconnecting : DevState::Connected;
        if (e.state != before)
            bumpRegistry();
    }
    reportReadErrors(errors);
}

bool App::refresh()
{
    if (!instance_.assigned() || !worker_)
        return true;
    std::unique_lock lock(worker_->instanceLock(), std::try_to_lock);
    if (!lock.owns_lock())
        return false;
    deriveConnectionStates();
    refreshedRegistryVersion_ = registryVersion_;

    std::vector<DeviceRoot> roots;
    for (DeviceEntry* e : orderedEntries())
        if (e->device.assigned() && (e->state == DevState::Connected || e->state == DevState::Reconnecting))
            roots.push_back({e->connStr, e->device, e->state});
    TreeModel fresh = buildTreeModel(roots, &model_);
    reportReadErrors(fresh.readErrors);

    std::swap(model_, fresh);
    buildLiveProjection();
    applyIdentityToTrees(model_);
    const Node* sel = model_.at(configIndex_);
    updateSubscription(sel ? sel->component : daq::ComponentPtr());
    reloadSnapshot();
    readToolbar(model_);
    readInfo();
    maybeAutoInstance(model_);
    reconcileReaders(model_);
    closeOrphanedDialogs(model_);
    pruneInstanceSections(model_);
    fresh = TreeModel();

    for (const auto& conn : pendingDisconnects_)
    {
        DeviceEntry* e = entry(conn);
        if (!e)
            continue;
        daq::InstancePtr instance = instance_;
        daq::DevicePtr device = e->device;
        CmdResult seed;
        seed.connStr = conn;
        seed.name = e->name;
        busyKeys_.erase("device:" + conn);
        post(Cmd::Disconnect, "device:" + conn,
             [instance, device](CmdResult&) {
                 if (device.assigned())
                     instance.removeDevice(device);
             },
             seed);
        if (e->persisted)
        {
            e->persisted = false;
            persisted_.erase(std::remove(persisted_.begin(), persisted_.end(), conn), persisted_.end());
            persistDeviceList();
        }
    }
    pendingDisconnects_.clear();
    return true;
}

bool App::selectionStep()
{
    if (!instance_.assigned() || !worker_)
        return true;
    std::unique_lock lock(worker_->instanceLock(), std::try_to_lock);
    if (!lock.owns_lock())
        return false;
    const Node* sel = model_.at(configIndex_);
    updateSubscription(sel ? sel->component : daq::ComponentPtr());
    reloadSnapshot();
    readToolbar(model_);
    readInfo();
    maybeAutoInstance(model_);
    reconcileReaders(model_);
    return true;
}

void App::beginFrame(double now)
{
    now_ = now;
    if (worker_)
        for (auto& r : worker_->drain())
            applyResult(r);
    if (pool_)
        for (const auto& m : pool_->drainMessages())
            showError("A signal reader did not stop", m);
    runRetries(now);
    if (!devicePublished_.empty())
    {
        const DeviceEntry* e = entry(devicePublished_);
        if (!e || (e->state != DevState::Connected && e->state != DevState::Reconnecting))
        {
            if (shared_.version == devicePublishedVersion_)
                publishIdentity(nullptr);
            devicePublished_.clear();
        }
    }

    if (flags_->refresh.exchange(false) || registryVersion_ != refreshedRegistryVersion_)
        refreshPending_ = true;

    if (shared_.version != configHandled_ || shared_.version != liveHandled_)
    {
        applyIdentityToTrees(model_);
        selectionPending_ = true;
    }

    if (refreshPending_)
    {
        if (refresh())
        {
            refreshPending_ = false;
            selectionPending_ = false;
            flags_->property = false;
        }
    }
    else if (selectionPending_)
    {
        if (selectionStep())
            selectionPending_ = false;
    }
    if (flags_->property.load() && worker_)
    {
        std::unique_lock lock(worker_->instanceLock(), std::try_to_lock);
        if (lock.owns_lock())
        {
            flags_->property = false;
            reloadSnapshot();
        }
    }
    if (pool_)
    {
        pool_->drain(now);
        // A reader that met a descriptor event cannot rebuild itself; the next refresh compares descriptors.
        if (pool_->takeDescriptorEvents())
            refreshPending_ = true;
    }
}

bool App::wantsContinuousFrames(double now) const
{
    return pool_ && pool_->anyStreaming(now);
}

double App::nextWakeIn(double now) const
{
    double best = -1.0;
    for (const auto& e : entries_)
        if (e.state == DevState::Unreachable && e.nextRetry > 0.0)
        {
            // Wake when the countdown's whole second changes, and exactly when the retry is due.
            const double remaining = e.nextRetry - now;
            double next = remaining - std::floor(remaining);
            if (next <= 0.0)
                next = 1.0;
            next = std::min(next, std::max(remaining, 0.0));
            if (best < 0.0 || next < best)
                best = next;
        }
    return best;
}

void App::shutdown()
{
    saveSettings();
    if (pool_)
        pool_->shutdown();
    if (worker_ && !worker_->stop(std::chrono::seconds(5)))
        std::quick_exit(0);
    updateSubscription(daq::ComponentPtr());
    model_ = TreeModel();
    snapshot_ = PropSnapshot();
    toolbar_ = ToolbarState();
    callable_ = CallableState();
    for (auto& e : entries_)
        e.device = nullptr;
    pool_.reset();
    instance_ = nullptr;
}

DevState App::deviceStateOf(const Node& n) const
{
    const Node* dev = model_.at(n.device);
    return dev ? dev->deviceState : DevState::Connected;
}

bool App::deviceViewOnly(const Node& n) const
{
    for (const auto& e : entries_)
        if (e.connStr == n.connStr)
            return e.viewOnly;
    return false;
}

bool App::deviceLocked(const Node& n) const
{
    for (const auto& e : entries_)
        if (e.connStr == n.connStr)
            return e.locked;
    return false;
}

static bool liveEligible(const Node& n)
{
    return n.type == NodeType::Signal && n.active && n.visible;
}

static int firstSignalBelow(const TreeModel& m, int index)
{
    const Node* n = m.at(index);
    if (!n)
        return -1;
    for (int c : n->children)
    {
        const Node& child = m.nodes[static_cast<size_t>(c)];
        if (liveEligible(child))
            return c;
        if (child.type == NodeType::Channel || child.type == NodeType::FunctionBlock || child.type == NodeType::Folder)
            if (int s = firstSignalBelow(m, c); s >= 0)
                return s;
    }
    return -1;
}

void App::applyIdentityToTrees(const TreeModel& model)
{
    auto any = [](const Node&) { return true; };
    // An externally changed identity moves the selection; it is never republished.
    if (shared_.version != configHandled_)
    {
        configHandled_ = shared_.version;
        if (configSel_.globalId != shared_.globalId || configSel_.name != shared_.name)
        {
            configSel_ = shared_;
            configRestoring_ = shared_.connStr.empty() && !shared_.globalId.empty();
            ++configSelectionSerial_;
        }
    }
    if (shared_.version != liveHandled_)
    {
        liveHandled_ = shared_.version;
        livePending_ = shared_;
    }
    // A pending identity is retried on every refresh until its global id matches; a match by
    // name alone is applied provisionally and keeps it pending.
    if (!livePending_.globalId.empty() || !livePending_.name.empty())
    {
        const MatchResult m = matchIdentity(model, livePending_.globalId, livePending_.name, livePending_.connStr, any);
        const Node* n = model.at(m.node);
        int pick = -1;
        if (n && liveEligible(*n))
            pick = m.node;
        else if (n && (n->type == NodeType::Channel || n->type == NodeType::FunctionBlock))
            pick = firstSignalBelow(model, m.node);
        if (pick >= 0)
        {
            const Node& p = model.nodes[static_cast<size_t>(pick)];
            liveSel_ = {p.globalId, p.name, p.connStr, 0};
            liveVanished_ = false;
        }
        if (n && (m.byId || livePending_.globalId.empty()))
            livePending_ = Identity{};
    }

    const int previousConfig = configIndex_;
    configIndex_ = -1;
    if (!configSel_.globalId.empty() || !configSel_.name.empty())
    {
        const MatchResult m = matchIdentity(model, configSel_.globalId, configSel_.name, configSel_.connStr, any);
        if (m.node >= 0)
        {
            configIndex_ = m.node;
            configRestoring_ = false;
            const Node& n = model.nodes[static_cast<size_t>(m.node)];
            configSel_.connStr = n.connStr;
            if (m.byId)
                configSel_.name = n.name;
        }
        else if (!configRestoring_)
            configSel_ = Identity{};
    }
    selectedComponentId_ = configIndex_ >= 0 ? model.nodes[static_cast<size_t>(configIndex_)].globalId : std::string();
    if (previousConfig != configIndex_ && configIndex_ < 0)
        autoInstanceMessage_.clear();

    liveIndex_ = -1;
    if (!liveSel_.globalId.empty() || !liveSel_.name.empty())
    {
        const MatchResult m = matchIdentity(model, liveSel_.globalId, liveSel_.name, liveSel_.connStr,
                                            [](const Node& n) { return n.type == NodeType::Signal; });
        const Node* n = model.at(m.node);
        if (n && liveEligible(*n))
        {
            liveIndex_ = m.node;
            liveSel_.connStr = n->connStr;
        }
        else if (n)
        {
            liveSel_ = Identity{};
            liveVanished_ = false;
        }
        else
        {
            liveSel_ = Identity{};
            liveVanished_ = true;
        }
    }
}

void App::publishIdentity(const Node* node)
{
    shared_.globalId = node ? node->globalId : std::string();
    shared_.name = node ? node->name : std::string();
    shared_.connStr = node ? node->connStr : std::string();
    ++shared_.version;
    storeSelection();
}

void App::selectConfigNode(int index)
{
    const Node* n = model_.at(index);
    configSel_ = n ? Identity{n->globalId, n->name, n->connStr, 0} : Identity{};
    configRestoring_ = false;
    configIndex_ = index;
    ++configSelectionSerial_;
    autoInstanceMessage_.clear();
    selectedComponentId_ = n ? n->globalId : std::string();
    publishIdentity(n);
    configHandled_ = shared_.version;
    selectionPending_ = true;
}

void App::selectLiveNode(int index)
{
    const Node* n = model_.at(index);
    liveSel_ = n ? Identity{n->globalId, n->name, n->connStr, 0} : Identity{};
    livePending_ = Identity{};
    liveVanished_ = false;
    liveIndex_ = index;
    publishIdentity(n);
    liveHandled_ = shared_.version;
    selectionPending_ = true;
}

void App::updateSubscription(const daq::ComponentPtr& component)
{
    const void* current = subscribed_.assigned() ? subscribed_.getObject() : nullptr;
    const void* wanted = component.assigned() ? component.getObject() : nullptr;
    if (current == wanted)
        return;
    std::string error;
    if (subscribed_.assigned() && componentHandler_.assigned())
        if (!sdk::guard(
                [&] {
                    daq::EventPtr<> ev;
                    daq::checkErrorInfo(subscribed_->getOnComponentCoreEvent(&ev));
                    daq::checkErrorInfo(ev->removeHandler(componentHandler_));
                },
                error))
            reportReadErrors({"Unsubscribing from the previous component failed: " + error});
    subscribed_ = nullptr;
    componentHandler_ = nullptr;
    liveUpdatesUnavailable_ = false;
    if (!component.assigned())
        return;
    auto flags = flags_;
    const bool ok = sdk::guard(
        [&] {
            using Sub = delegate<void(daq::ComponentPtr&, daq::CoreEventArgsPtr&)>;
            Sub sub = [flags](daq::ComponentPtr&, daq::CoreEventArgsPtr& args) {
                const std::string name = args.assigned() ? sdk::str(args.getEventName()) : std::string();
                if (isPropertyEvent(name))
                {
                    flags->property = true;
                    flags->wake();
                }
            };
            daq::EventHandlerPtr<daq::ComponentPtr, daq::CoreEventArgsPtr> handler;
            daq::checkErrorInfo(
                daq::createObjectForwarding<daq::IEventHandler, daq::EventHandlerImpl<daq::ComponentPtr, daq::CoreEventArgsPtr>>(
                    &handler, std::move(sub)));
            daq::EventPtr<> ev;
            daq::checkErrorInfo(component->getOnComponentCoreEvent(&ev));
            daq::checkErrorInfo(ev->addHandler(handler));
            componentHandler_ = handler;
        },
        error);
    if (ok)
        subscribed_ = component;
    else
        liveUpdatesUnavailable_ = true;
}

void App::reloadSnapshot()
{
    const Node* n = model_.at(configIndex_);
    PropSnapshot fresh;
    std::string forId;
    if (n && n->type != NodeType::Folder && n->type != NodeType::Signal && n->component.assigned())
    {
        forId = n->globalId;
        const auto obj = n->component.asPtrOrNull<daq::IPropertyObject>();
        fresh = buildSnapshot(obj);
        if (deviceStateOf(*n) != DevState::Connected && !fresh.errors.empty() && forId == snapshotFor_)
            return;
        reportReadErrors(fresh.errors);
    }
    if (forId != snapshotFor_)
    {
        editPath_.clear();
        rowMessages_.clear();
    }
    snapshot_ = std::move(fresh);
    snapshotFor_ = forId;
    if (!editPath_.empty() && !findRow(snapshot_.rows, editPath_))
        editPath_.clear();
    for (auto it = rowMessages_.begin(); it != rowMessages_.end();)
    {
        const PropRow* row = findRow(snapshot_.rows, it->first);
        if (!row || (it->second.error && row->text != it->second.liveTextAtFailure))
            it = rowMessages_.erase(it);
        else
            ++it;
    }
}

void App::readToolbar(const TreeModel& model)
{
    ToolbarState t;
    const Node* n = model.at(configIndex_);
    if (!n)
    {
        toolbar_ = t;
        return;
    }
    t.hasSelection = true;
    std::vector<std::string> errors;
    int devIndex = configIndex_;
    while (devIndex >= 0 && model.nodes[static_cast<size_t>(devIndex)].type != NodeType::Device)
        devIndex = model.nodes[static_cast<size_t>(devIndex)].parent;
    const Node* dev = model.at(devIndex);
    t.viewOnly = deviceViewOnly(*n);
    t.locked = deviceLocked(*n);
    t.reconnecting = deviceStateOf(*n) == DevState::Reconnecting;
    if (dev)
    {
        t.device = dev->component.asPtrOrNull<daq::IDevice>();
        std::string err;
        if (t.device.assigned() &&
            !sdk::guard(
                [&] {
                    for (const auto& m : sdk::listItems(t.device.getAvailableOperationModes()))
                        t.modes.push_back(sdk::str(daq::OperationModeTypeToString(
                            static_cast<daq::OperationModeType>(static_cast<int64_t>(m)))));
                    t.currentMode = sdk::str(daq::OperationModeTypeToString(t.device.getOperationMode()));
                    t.locked = t.device.isLocked();
                    t.deviceTypes = sdk::functionBlockTypes(t.device.getAvailableFunctionBlockTypes());
                },
                err))
            errors.push_back("Device state: " + err);
    }
    if (n->component.assigned() && n->type != NodeType::Folder)
    {
        t.active = n->active;
        std::string err;
        if (!sdk::guard(
                [&] {
                    const auto container = n->component.getStatusContainer();
                    if (!container.assigned())
                        return;
                    for (const auto& [k, v] : sdk::dictItems(container.getStatuses()))
                    {
                        StatusEntry s;
                        s.name = sdk::toText(k);
                        s.value = sdk::toText(v);
                        s.message = sdk::str(container.getStatusMessage(k.asPtr<daq::IString>()));
                        t.statuses.push_back(s);
                    }
                },
                err))
            errors.push_back("Statuses: " + err);
    }
    if (t.reconnecting && !errors.empty() && toolbar_.hasSelection)
    {
        toolbar_.reconnecting = true;
        return;
    }
    reportReadErrors(errors);
    toolbar_ = std::move(t);
}

void App::reconcileReaders(const TreeModel& model)
{
    if (pool_)
        pool_->reconcile(desiredFeeds(model));
}

std::vector<int> App::previewSignals(const TreeModel& model, int node, size_t* total) const
{
    std::vector<int> out;
    std::set<std::string> seen;
    std::function<void(int)> visit = [&](int i) {
        const Node& n = model.nodes[static_cast<size_t>(i)];
        if (n.type == NodeType::Signal)
        {
            if (seen.insert(signalKey(n)).second)
                out.push_back(i);
            return;
        }
        for (int c : n.children)
            visit(c);
    };
    if (model.at(node))
        visit(node);
    if (total)
        *total = out.size();
    if (out.size() > kPreviewLimit)
        out.resize(kPreviewLimit);
    return out;
}

std::vector<FeedSpec> App::desiredFeeds(const TreeModel& model) const
{
    std::vector<FeedSpec> specs;
    auto add = [&](const char* consumer, int index, double history, bool spectrum) {
        const Node& n = model.nodes[static_cast<size_t>(index)];
        FeedSpec s;
        s.consumer = consumer;
        s.id = signalKey(n);
        s.name = n.name;
        s.signal = n.component.asPtrOrNull<daq::ISignal>();
        s.descriptor = n.descriptor;
        s.history = history;
        s.lines = lines_;
        s.spectrum = spectrum;
        if (s.signal.assigned())
            specs.push_back(std::move(s));
    };
    if (const Node* live = model.at(liveIndex_); live && live->type == NodeType::Signal)
        add("live", liveIndex_, liveHistory_, true);
    if (const Node* n = model.at(configIndex_))
    {
        if (n->type == NodeType::Signal)
            add("preview", configIndex_, previewHistory_, false);
        else if (n->isHost && n->type == NodeType::FunctionBlock)
        {
            for (int inst : n->instances)
                for (int s : previewSignals(model, inst, nullptr))
                    add("preview", s, previewHistory_, false);
        }
        else if (n->type != NodeType::Folder)
            for (int s : previewSignals(model, configIndex_, nullptr))
                add("preview", s, previewHistory_, false);
    }
    return specs;
}

void App::maybeAutoInstance(const TreeModel& model)
{
    const Node* n = model.at(configIndex_);
    if (!n || n->type != NodeType::FunctionBlock || !n->isHost || !n->instances.empty() || n->fbTypes.empty())
        return;
    if (deviceViewOnly(*n) || deviceLocked(*n))
        return;
    const std::string key = n->globalId + "#" + std::to_string(configSelectionSerial_);
    if (!autoInstanceDone_.insert(key).second)
        return;
    daq::SignalPtr signal;
    for (const auto& vs : model.valueSignals)
    {
        const Node& sn = model.nodes[static_cast<size_t>(vs.node)];
        if (sn.device == n->device)
        {
            signal = sn.component.asPtrOrNull<daq::ISignal>();
            break;
        }
    }
    const auto host = n->component.asPtrOrNull<daq::IFunctionBlock>();
    const std::string typeId = n->fbTypes.front().id;
    CmdResult seed;
    seed.gid = n->globalId;
    post(Cmd::AutoInstance, "addinstance:" + n->globalId,
         [host, typeId, signal](CmdResult&) {
             const auto fb = host.addFunctionBlock(typeId);
             const auto ports = sdk::elements<daq::IInputPort>(fb.getInputPorts());
             if (!ports.empty() && signal.assigned())
                 ports.front().connect(signal);
         },
         seed);
}

void App::closeOrphanedDialogs(const TreeModel& model)
{
    auto exists = [&](const std::string& gid) {
        if (gid.empty())
            return false;
        for (const auto& n : model.nodes)
            if (n.globalId == gid)
                return true;
        return false;
    };
    if (modal_ == ModalKind::Info && !exists(infoSubjectId_))
        modal_ = ModalKind::None;
    if (modal_ == ModalKind::Callable && !exists(callable_.componentId))
        modal_ = ModalKind::None;
    if (modal_ == ModalKind::Confirm && !confirmSubjectId_.empty() && !exists(confirmSubjectId_))
        modal_ = ModalKind::None;
    if (modal_ == ModalKind::AddFunctionBlock && !addFbTargetId_.empty() && !exists(addFbTargetId_))
        modal_ = ModalKind::None;
    if (modal_ == ModalKind::Inspect && !exists(inspectSubjectId_))
        modal_ = ModalKind::None;
}

void App::saveSettings()
{
    writeExpansion(false);
    writeExpansion(true);
    settings_.set("shell/theme", theme::mode() == ThemeMode::Dark ? "dark" : "light");
    settings_.set("shell/lastTab", tabName(tab_));
    std::string error;
    if (!settings_.save(&error))
        showError("Settings could not be saved", error);
}

void App::loadLayout()
{
    persisted_ = settings_.getList("devices/connected");
    const auto theme = settings_.getString("shell/theme");
    theme::setMode(theme && *theme == "light" ? ThemeMode::Light : ThemeMode::Dark);
    if (const auto t = settings_.getString("shell/lastTab"))
        tab_ = *t == "configuration" ? Tab::Configuration : *t == "liveView" ? Tab::LiveView : Tab::Devices;

    const auto cols = fmt_util::split(settings_.getString("layout/configColumns").value_or(""), ',');
    if (cols.size() == 2)
    {
        auto a = fmt_util::parseDouble(cols[0]);
        auto b = fmt_util::parseDouble(cols[1]);
        if (a && b && *a > 0 && *b > *a && *b < 1)
        {
            configFrac_[0] = static_cast<float>(*a);
            configFrac_[1] = static_cast<float>(*b);
        }
    }
    if (auto v = settings_.getDouble("layout/liveTree"); v && *v > 0 && *v < 1)
        liveTreeFrac_ = static_cast<float>(*v);
    if (auto v = settings_.getDouble("layout/liveCharts"); v && *v > 0 && *v < 1)
        liveChartsFrac_ = static_cast<float>(*v);
    for (const auto& key : settings_.keysWithPrefix("layout/instanceSections/"))
    {
        std::vector<float> fr;
        bool ok = true;
        for (const auto& part : fmt_util::split(*settings_.getString(key), ','))
        {
            auto v = fmt_util::parseDouble(part);
            if (!v || *v <= 0 || *v >= 1)
            {
                ok = false;
                break;
            }
            fr.push_back(static_cast<float>(*v));
        }
        if (ok && !fr.empty())
            instanceSections_[key.substr(std::string("layout/instanceSections/").size())] = fr;
    }
    for (const auto& k : settings_.getList("tree/config/expanded"))
        configExpanded_[k] = true;
    for (const auto& k : settings_.getList("tree/config/collapsed"))
        configExpanded_[k] = false;
    for (const auto& k : settings_.getList("tree/live/expanded"))
        liveExpanded_[k] = true;
    for (const auto& k : settings_.getList("tree/live/collapsed"))
        liveExpanded_[k] = false;
    for (const auto& k : settings_.getList("properties/collapsedGroups"))
        collapsedGroups_.insert(k);
    auto clampHistory = [](double v) { return std::clamp(v, 0.1, 20.0); };
    if (auto v = settings_.getDouble("preview/history"))
        previewHistory_ = clampHistory(*v);
    if (auto v = settings_.getDouble("live/history"))
        liveHistory_ = clampHistory(*v);
    auto lo = settings_.getDouble("spectrum/levelMin");
    auto hi = settings_.getDouble("spectrum/levelMax");
    if (lo && hi && *lo < *hi)
    {
        levelMin_ = *lo;
        levelMax_ = *hi;
    }
    if (auto v = settings_.getInt("spectrum/lines"); v && *v >= 64 && *v <= 32768 && (*v & (*v - 1)) == 0)
        lines_ = static_cast<size_t>(*v);
    shared_.globalId = settings_.getString("selection/globalId").value_or("");
    shared_.name = settings_.getString("selection/name").value_or("");
    if (!shared_.globalId.empty() || !shared_.name.empty())
        shared_.version = 1;
    levelMinText_ = fmt_util::plain(levelMin_);
    levelMaxText_ = fmt_util::plain(levelMax_);
    linesText_ = std::to_string(lines_);
}

void App::storeExpansion(bool)
{
    saveSettings();
}

// Entries whose device is neither persisted nor connected are pruned on every write.
void App::writeExpansion(bool live)
{
    auto& map = live ? liveExpanded_ : configExpanded_;
    std::set<std::string> keep(persisted_.begin(), persisted_.end());
    for (const auto& e : entries_)
        if (e.device.assigned())
            keep.insert(e.connStr);
    std::vector<std::string> expanded, collapsed;
    for (auto it = map.begin(); it != map.end();)
    {
        if (!keep.count(rootOfKey(it->first)))
        {
            it = map.erase(it);
            continue;
        }
        (it->second ? expanded : collapsed).push_back(it->first);
        ++it;
    }
    settings_.setList(live ? "tree/live/expanded" : "tree/config/expanded", expanded);
    settings_.setList(live ? "tree/live/collapsed" : "tree/config/collapsed", collapsed);
}

void App::storeSelection()
{
    settings_.set("selection/globalId", shared_.globalId);
    settings_.set("selection/name", shared_.name);
    saveSettings();
}

void App::storeInstanceSections(const std::string& hostId)
{
    const std::string key = "layout/instanceSections/" + hostId;
    auto it = instanceSections_.find(hostId);
    if (it == instanceSections_.end())
    {
        settings_.remove(key);
        saveSettings();
        return;
    }
    std::string text;
    for (float f : it->second)
        text += (text.empty() ? "" : ",") + fmt_util::plain(std::round(f * 10000.0) / 10000.0);
    settings_.set(key, text);
    saveSettings();
}

// Section fractions no longer describe a host whose number of instances changed.
void App::pruneInstanceSections(const TreeModel& model)
{
    for (const auto& n : model.nodes)
    {
        if (!n.isHost || n.isInstance)
            continue;
        auto it = instanceSections_.find(n.globalId);
        if (it != instanceSections_.end() && it->second.size() != n.instances.size())
        {
            instanceSections_.erase(it);
            storeInstanceSections(n.globalId);
        }
    }
}
