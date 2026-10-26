#pragma once
#include "chart.h"
#include "property_model.h"
#include "settings.h"
#include "streaming.h"
#include "theme.h"
#include "tree_model.h"
#include "worker.h"
#include <atomic>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

enum class Tab
{
    Devices,
    Configuration,
    LiveView
};

struct DeviceEntry
{
    std::string connStr;
    std::string name;
    DevState state = DevState::Disconnected;
    bool persisted = false;
    bool discovered = false;
    bool viewOnly = false;
    bool locked = false;
    daq::DevicePtr device;
    std::string lastError;
    int retryIndex = 0;
    double nextRetry = 0.0;
};

struct Identity
{
    std::string globalId;
    std::string name;
    std::string connStr;
    unsigned long long version = 0;
};

// Flags set by core-event handlers on SDK threads; shared so a late event has somewhere to land.
struct ChangeFlags
{
    std::atomic<bool> refresh{false};
    std::atomic<bool> property{false};
    std::function<void()> wake;
};

struct ErrorItem
{
    std::string title;
    std::string text;
};

enum class ModalKind
{
    None,
    Error,
    AddDevice,
    AddFunctionBlock,
    Confirm,
    Info,
    Callable,
    Inspect,
    Busy
};

struct InfoRow
{
    std::string key;
    std::string value;
    Severity tone = Severity::None;
    bool header = false;
};

struct InfoTab
{
    std::string title;
    std::vector<InfoRow> rows;
};

struct StatusEntry
{
    std::string name;
    std::string value;
    std::string message;
};

// Cached display state for the Configuration toolbar, filled by the refresh and the selection step.
struct ToolbarState
{
    bool hasSelection = false;
    daq::DevicePtr device;
    std::vector<std::string> modes;
    std::string currentMode;
    bool locked = false;
    bool viewOnly = false;
    bool reconnecting = false;
    bool active = true;
    std::vector<StatusEntry> statuses;
    std::vector<sdk::FbType> deviceTypes;
};

struct RowMessage
{
    std::string text;
    bool error = false;
    std::string liveTextAtFailure;
};

struct CallableState
{
    std::string path;
    std::string title;
    PropRow row;
    std::string componentId;
    std::vector<std::string> argText;
    std::vector<std::string> argError;
    bool busy = false;
    bool hasOutcome = false;
    bool ok = false;
    ValueNode result;
    std::string error;
    unsigned long long token = 0;
};

class App
{
public:
    App(std::function<void()> wake);
    ~App();

    void start();
    // Runs at the start of every frame: drains results and events, refreshes at most once.
    void beginFrame(double now);
    void draw();
    // Native file dialogs block, so they run between frames from the loop.
    void runPendingFileDialog();
    bool wantsContinuousFrames(double now) const;
    double nextWakeIn(double now) const;
    void shutdown();

    Settings& settings()
    {
        return settings_;
    }
    void saveSettings();

private:
    void post(Cmd cmd, const std::string& busyKey, std::function<void(CmdResult&)> run, CmdResult seed = {});
    void applyResult(CmdResult& r);
    bool busy(const std::string& key) const
    {
        return busyKeys_.count(key) > 0;
    }
    void showError(const std::string& title, const std::string& text);
    void reportReadErrors(const std::vector<std::string>& errors);

    // Session
    DeviceEntry* entry(const std::string& connStr);
    std::vector<DeviceEntry*> orderedEntries();
    void bumpRegistry();
    void connectDevice(const std::string& connStr, bool automatic);
    void requestDisconnect(const std::string& connStr);
    void startDiscovery();
    void scheduleRetry(DeviceEntry& e, bool advance);
    void runRetries(double now);
    void persistDeviceList();
    void mergeDiscovery(const std::vector<DiscoveredDevice>& found);
    void deriveConnectionStates();

    // Refresh and selection
    bool refresh();
    bool selectionStep();
    void applyIdentityToTrees(const TreeModel& model);
    void updateSubscription(const daq::ComponentPtr& component);
    void reloadSnapshot();
    void readToolbar(const TreeModel& model);
    void readInfo();
    void reconcileReaders(const TreeModel& model);
    std::vector<FeedSpec> desiredFeeds(const TreeModel& model) const;
    void closeOrphanedDialogs(const TreeModel& model);
    void maybeAutoInstance(const TreeModel& model);
    std::vector<int> previewSignals(const TreeModel& model, int node, size_t* total) const;
    void publishIdentity(const Node* node);
    void selectConfigNode(int index);
    void selectLiveNode(int index);
    bool deviceViewOnly(const Node& n) const;
    bool deviceLocked(const Node& n) const;
    DevState deviceStateOf(const Node& n) const;

    // Views
    void drawTabStrip();
    void drawDevicesTab();
    void drawConfigurationTab();
    void drawConfigToolbar();
    void drawConfigTree(float height);
    void drawPropertyEditor();
    void drawPropertyRows(const std::vector<PropRow>& rows, int depth, bool readOnlyAll, const std::string& reason);
    void drawPropertyRow(const PropRow& row, int depth, bool readOnlyAll, const std::string& reason);
    void drawPropertyField(const PropRow& row, bool readOnly, const std::string& reason, float width);
    void drawTextField(const PropRow& row, const std::string& editKey, const std::string& shown, bool readOnly,
                       const std::string& reason, float width, const std::function<void(const std::string&)>& commit);
    void drawPropertyMenu(const PropRow& row);
    void commitText(const PropRow& row, const std::string& text);
    void writeProperty(const PropRow& row, const daq::BaseObjectPtr& value, const std::string& note);
    void invokeCallable(CallableState& state);
    void drawPreviewColumn();
    void drawPreviewPanel(const Node& node, const std::string& panelId, float height, bool showPorts);
    void drawPortRow(const Node& port);
    void drawHistoryControl(const char* id, double* history, const char* key);
    void drawLiveTab();
    void drawLiveTree();
    void drawTreeRows(bool live, float width);
    void drawModals();
    void drawErrorModal();
    void drawAddDeviceModal();
    void drawAddFunctionBlockModal();
    void drawConfirmModal();
    void drawInfoModal();
    void drawCallableModal();
    void drawInspectModal();
    void drawBusyModal();
    void drawValueTree(const ValueNode& node, const std::string& id, int depth);
    void openInfo(int initialTab);
    void openModal(ModalKind kind);
    void buildLiveProjection();
    int firstLiveSignal(int index) const;

    // Settings
    void loadLayout();
    void storeExpansion(bool live);
    void writeExpansion(bool live);
    void pruneInstanceSections(const TreeModel& model);
    void storeSelection();
    void storeInstanceSections(const std::string& hostId);

    std::function<void()> wake_;
    Settings settings_;
    std::unique_ptr<Worker> worker_;
    daq::InstancePtr instance_;
    std::unique_ptr<ReaderPool> pool_;
    std::shared_ptr<ChangeFlags> flags_;
    daq::ComponentPtr subscribed_;
    daq::EventHandlerPtr<daq::ComponentPtr, daq::CoreEventArgsPtr> componentHandler_;
    bool liveUpdatesUnavailable_ = false;

    std::vector<DeviceEntry> entries_;
    std::vector<std::string> persisted_;
    unsigned long long registryVersion_ = 1;
    unsigned long long refreshedRegistryVersion_ = 0;
    bool startupInFlight_ = false;
    bool discoveryInFlight_ = false;
    std::vector<std::string> pendingDisconnects_;
    std::set<std::string> busyKeys_;
    std::string selectedDevice_;
    std::string devicePublished_;
    unsigned long long devicePublishedVersion_ = 0;

    TreeModel model_;
    bool refreshPending_ = true;
    bool selectionPending_ = false;
    double now_ = 0.0;

    Tab tab_ = Tab::Devices;
    Identity shared_;
    unsigned long long configHandled_ = 0;
    unsigned long long liveHandled_ = 0;
    Identity configSel_;
    bool configRestoring_ = false;
    int configIndex_ = -1;
    Identity liveSel_;
    Identity livePending_;
    int liveIndex_ = -1;
    bool liveVanished_ = false;
    std::string selectedComponentId_;

    PropSnapshot snapshot_;
    std::string snapshotFor_;
    std::string editPath_;
    std::string editBuffer_;
    std::map<std::string, RowMessage> rowMessages_;
    ToolbarState toolbar_;

    std::deque<ErrorItem> errors_;
    ErrorItem currentError_;
    PropRow menuRow_;
    ImGuiID propMenuId_ = 0;
    daq::TypeManagerPtr typeManager_;
    std::vector<std::vector<int>> liveKids_;
    std::string inspectSubjectId_;
    std::set<std::string> reportedReadErrors_;
    ModalKind modal_ = ModalKind::None;
    std::string addDeviceText_;
    std::vector<sdk::FbType> addFbTypes_;
    int addFbChoice_ = -1;
    daq::ComponentPtr addFbTarget_;
    std::string addFbTargetId_;
    bool addFbForInstance_ = false;
    std::string confirmText_;
    std::string confirmSubjectId_;
    std::function<void()> confirmAction_;
    std::string infoSubjectId_;
    std::string infoTitle_;
    std::vector<InfoTab> infoTabs_;
    int infoInitialTab_ = -1;
    bool infoSelectTab_ = false;
    CallableState callable_;
    unsigned long long callableToken_ = 0;
    std::string inspectTitle_;
    ValueNode inspectTree_;
    std::string busyText_;
    bool busyDrawn_ = false;
    bool busyDone_ = false;

    enum class FileAction
    {
        None,
        Load,
        Save
    } fileAction_ = FileAction::None;
    daq::DevicePtr fileDevice_;

    float configFrac_[2] = {0.2f, 0.6f};
    float liveTreeFrac_ = -1.0f;
    float liveChartsFrac_ = 0.5f;
    std::map<std::string, std::vector<float>> instanceSections_;
    std::map<std::string, bool> configExpanded_;
    std::map<std::string, bool> liveExpanded_;
    std::set<std::string> collapsedGroups_;
    double previewHistory_ = 0.5;
    double liveHistory_ = 1.0;
    double levelMin_ = -100.0;
    double levelMax_ = 0.0;
    size_t lines_ = 1024;
    std::string levelMinText_;
    std::string levelMaxText_;
    std::string levelMessage_;
    std::string linesText_;
    std::map<std::string, std::string> historyText_;

    std::set<std::string> autoInstanceDone_;
    std::string autoInstanceMessage_;
    std::string autoInstanceHost_;
    unsigned long long configSelectionSerial_ = 0;
};
