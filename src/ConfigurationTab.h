#pragma once

#include <QWidget>
#include <QSplitter>
#include <QTreeWidget>
#include <QScrollArea>
#include <QVBoxLayout>
#include <QFormLayout>
#include <QLabel>
#include <QPushButton>
#include <QFrame>
#include <QTimer>
#include <QMenu>
#include <QMap>
#include <opendaq/opendaq.h>
#include <coretypes/event_handler_impl.h>
#include "DevicesTab.h"
#include "ReaderThread.h"

// Forward declarations
class PropertyEditor;
class SignalPreviewPanel;

// ─────────────────────────────────────────────────────────────────────────────
// ConfigurationTab — three-column layout: Device Tree | Property Editor | Signal Preview
// ─────────────────────────────────────────────────────────────────────────────
class ConfigurationTab : public QWidget
{
    Q_OBJECT

public:
    explicit ConfigurationTab(QWidget *parent = nullptr);
    ~ConfigurationTab() override;

    void setDevicesTab(DevicesTab *devicesTab);
    void onTabActivated();

protected:
    // Reapply theme-dependent toolbar styling when the app theme changes.
    void changeEvent(QEvent *e) override;

Q_SIGNALS:
    void propertyWritten(daq::ComponentPtr component);

private Q_SLOTS:
    void onDevicesChanged();
    void onTreeSelectionChanged();
    void onPropertyWritten(daq::ComponentPtr component);
    void onExternalSelectionChanged(const QString &name);
    void onComponentActiveChanged(daq::ComponentPtr component, bool active);
    void onComponentStatusChanged(daq::ComponentPtr component);
    void onInputPortConnectionChanged();
    void onAddInstance();

    // Toolbar actions
    void onOpModeChanged(int index);
    void onAddFunctionBlock();
    void onRemoveFunctionBlock();
    void onLoadConfig();
    void onSaveConfig();
    void onToggleActive();
    void onShowAttributes();
    void onShowStatus();

private:
    void refreshTree();
    void buildToolbar(QBoxLayout *outer);
    void updateToolbarState();
    // Nearest IDevice ancestor of the current selection (or the selection itself).
    daq::DevicePtr deviceForSelection() const;
    // Component the "Add Function Block" action targets: the selected component if
    // it can host function blocks (device or function block), else the owning device.
    daq::ComponentPtr addFbTarget() const;
    // All signals in the system that can be picked for a function-block input port.
    QVector<daq::SignalPtr> collectConnectableSignals() const;
    // Column 3 dispatch: instance-manager view for FB hosts, else single preview.
    void rebuildPreviewColumn(const daq::ComponentPtr &component);
    // Re-apply theme colors to the column-3 top bar (title + Add Instance button).
    void applyPreviewColumnTheme();
    void clearInstancePanels();
    SignalPreviewPanel *addInstancePanel();
    // True if the component hosts function-block instances (has children, or can
    // add child function-block types) — e.g. an "IIR filter math" block.
    bool isInstanceHost(const daq::ComponentPtr &component) const;
    void addIoFolderToTree(QTreeWidgetItem *parent, const daq::FolderPtr &folder,
                           const QString &connStr);
    void addFunctionBlocksToTree(QTreeWidgetItem *parent, const daq::DevicePtr &dev,
                                 const QString &connStr);
    void addSubDevicesToTree(QTreeWidgetItem *parent, const daq::DevicePtr &dev,
                             const QString &connStr);
    void restoreTreeSelection();
    // Recompute dot icons (status severity, else active/inactive) for tree items
    // that map to the given component.
    void updateTreeIconsFor(const daq::ComponentPtr &component);
    // Persist / restore the expanded-collapsed state of tree nodes across restarts.
    void saveTreeExpansion();
    void applyTreeExpansion();

    bool m_blockExternalSync = false;
    bool m_restoringTree = false;   // guard: ignore expand/collapse signals while rebuilding

    QSplitter          *m_splitter;
    QTreeWidget        *m_deviceTree;
    PropertyEditor     *m_propertyEditor;

    // ── Column 3 — "Instances & Previews" ──
    QWidget            *m_previewColumn    = nullptr;  // container in the splitter
    QWidget            *m_previewTopBar    = nullptr;  // top bar (title + Add Instance)
    QLabel             *m_instTitle        = nullptr;  // top-bar title
    class QToolButton  *m_addInstanceBtn   = nullptr;  // + Add Instance (host mode)
    QSplitter          *m_instanceSplitter = nullptr;  // stacks per-instance panels
    QVector<SignalPreviewPanel *> m_instancePanels;    // one per shown instance

    DevicesTab         *m_devicesTab = nullptr;

    // ── Toolbar (top of tab) ──
    QWidget            *m_toolbar     = nullptr;
    QLabel             *m_opModeLabel = nullptr;
    class QComboBox    *m_opModeCombo = nullptr;
    class QToolButton  *m_addFbBtn    = nullptr;
    class QToolButton  *m_removeFbBtn = nullptr;
    class QToolButton  *m_loadCfgBtn  = nullptr;
    class QToolButton  *m_saveCfgBtn  = nullptr;
    class QToolButton  *m_tbActiveBtn = nullptr;
    class QToolButton  *m_attrBtn     = nullptr;
    class QToolButton  *m_statusBtn   = nullptr;

    // Current tree selection (updated in onTreeSelectionChanged)
    daq::ComponentPtr   m_selComponent;
    daq::DevicePtr      m_selDevice;   // owning device (resolved via tree hierarchy)
    QString             m_selType;
    bool                m_updatingToolbar = false;  // guard combo signal echo

    // UserRole+1 → ComponentPtr (void* wrapped), UserRole+2 → connStr
    static constexpr int COMP_ROLE     = Qt::UserRole + 1;
    static constexpr int CONNSTR_ROLE  = Qt::UserRole + 2;
    static constexpr int COMPTYPE_ROLE = Qt::UserRole + 3; // "device","channel","fb","signal","port"
};

// ─────────────────────────────────────────────────────────────────────────────
// PropertyEditor — renders visible_properties for the selected component
// ─────────────────────────────────────────────────────────────────────────────
class PropertyEditor : public QWidget
{
    Q_OBJECT

public:
    explicit PropertyEditor(QWidget *parent = nullptr);
    ~PropertyEditor() override;

    void load(const daq::ComponentPtr &component, bool forceReadonly);
    void clear();
    void saveGroupState();

Q_SIGNALS:
    void propertyWritten(daq::ComponentPtr component);
    // Emitted whenever the Active attribute of the current component changes —
    // either because the user clicked the button or an external client changed it.
    void activeChanged(daq::ComponentPtr component, bool active);
    // Emitted when the component's status container fires a StatusChanged core
    // event, so the toolbar Status button can refresh.
    void statusChanged(daq::ComponentPtr component);

protected:
    void changeEvent(QEvent *e) override;

private:
    void applyThemeStyles();
    void buildForm(const daq::ComponentPtr &component, bool forceReadonly,
                   QWidget *container, QFormLayout *form);
    void addPropertyRow(const daq::PropertyPtr &prop,
                        const daq::PropertyObjectPtr &obj,
                        bool forceReadonly,
                        QWidget *container, QFormLayout *form,
                        const QString &inheritedUnit = {});
    void showMetadataDialog(const daq::PropertyPtr &prop,
                            const daq::PropertyObjectPtr &obj);
    void showWriteError(const QString &propName, const QString &detail);

    QWidget     *m_headerRow   = nullptr;
    QLabel      *m_header;
    QLabel      *m_errorBar;   // transient error notification
    QScrollArea *m_scroll;
    QWidget     *m_formContainer;

    daq::ComponentPtr        m_component;
    bool                     m_forceReadonly = false;
    QMap<QString, bool>      m_groupState;

    // External property-change subscription (CoreEvent fires for remote changes too)
    daq::EventPtr<daq::ComponentPtr, daq::CoreEventArgsPtr>    m_propChangeEvent;
    daq::EventHandlerPtr<daq::ComponentPtr, daq::CoreEventArgsPtr> m_propChangeHandler;

    // Guard: prevent multiple deferred reloads from accumulating on StyleChange
    bool m_pendingThemeReload = false;
};

// ─────────────────────────────────────────────────────────────────────────────
// SignalPreviewPanel — live charts / numeric readouts for selected component
// ─────────────────────────────────────────────────────────────────────────────
struct SignalSlot {
    daq::SignalPtr  signal;
    ReaderThread   *reader    = nullptr;
    bool            isHighRate = false;  // >= 20 Hz → chart; else numeric
    // For numeric mode
    QLabel         *numLabel  = nullptr;
    // For chart mode
    QVector<SamplePoint> window;
    int                  windowHead = 0;
    double               yMin  =  1e300;
    double               yMax  = -1e300;
    bool                 yDirty = true;
};

class SignalPreviewPanel : public QWidget
{
    Q_OBJECT

public:
    explicit SignalPreviewPanel(QWidget *parent = nullptr);
    ~SignalPreviewPanel() override;

    void showComponent(const daq::ComponentPtr &component);
    void notifyActiveChanged(const daq::ComponentPtr &component, bool active);
    void refreshRanges();
    void stopAll();

    // Signals selectable in the input-port combos (all connectable signals in the
    // system). Set by ConfigurationTab before showComponent().
    void setAvailableSignals(const QVector<daq::SignalPtr> &signals);
    // Header text (defaults to "Preview"); used to name an instance section.
    void setTitle(const QString &title);
    // Show a ✕ button in the header that emits removeRequested().
    void setRemovable(bool removable);

Q_SIGNALS:
    // Emitted after the user connects/disconnects a function-block input port, so
    // the owning tab can refresh the property editor / preview / tree.
    void inputPortConnectionChanged();
    // Emitted when the header ✕ is clicked (instance mode).
    void removeRequested();

protected:
    void paintEvent(QPaintEvent *event) override;
    void changeEvent(QEvent *e) override;

private:
    void applyThemeStyles();
    // Builds the "Input Signals" editor at the top of the column when the shown
    // component is a function block with input ports; hidden otherwise.
    void buildInputPortsSection(const daq::ComponentPtr &component);
    // signalIndex is an index into m_availableSignals, or -1 to disconnect.
    void connectInputPort(const daq::InputPortPtr &port, int signalIndex);

private Q_SLOTS:
    void onRenderTimer();

private:
    void buildSlots(const daq::ComponentPtr &component);
    void collectSignals(const daq::ComponentPtr &component,
                        QVector<daq::SignalPtr> &out);
    double estimateSampleRate(const daq::SignalPtr &sig);
    void paintChart(QPainter &p, const QRectF &plotRect, SignalSlot &slot,
                    const QString &label);

    QVBoxLayout  *m_layout;
    QWidget      *m_headerRow = nullptr;         // header bar: title + optional ✕
    QLabel       *m_header;
    class QToolButton *m_removeBtn = nullptr;    // instance remove (hidden by default)
    QWidget      *m_inputPortsBox = nullptr;    // "Input Signals" editor (function blocks)
    QVBoxLayout  *m_inputPortsLayout = nullptr; // rows: port label + signal combo
    QWidget      *m_placeholder;
    QWidget      *m_chartArea;     // parent for numeric labels; chart drawn via paintEvent

    QVector<daq::SignalPtr> m_availableSignals;  // choices for the input-port combos
    bool                    m_updatingPorts = false;  // guard combo signal echo

    QVector<SignalSlot *> m_slots;
    QTimer               *m_renderTimer;
    bool                  m_inactive = false;       // component is not active
    daq::ComponentPtr     m_currentComponent;       // component currently shown
    bool                  m_pendingRebuild = false; // guard against duplicate deferred rebuilds

    static constexpr double HISTORY_SECS = 0.5;
    static constexpr double Y_MARGIN     = 0.10;
    static constexpr double Y_FLOOR_FRAC = 0.01;
};
