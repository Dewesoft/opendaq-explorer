#include "ConfigurationTab.h"
#include "Log.h"
#include "Theme.h"
#include "ArrowComboBox.h"

#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QFormLayout>
#include <QLabel>
#include <QFont>
#include <QPushButton>
#include <QCheckBox>
#include <QSpinBox>
#include <QDoubleSpinBox>
#include <QLineEdit>
#include <QComboBox>
#include <QGroupBox>
#include <QScrollArea>
#include <QFrame>
#include <QDialog>
#include <QDialogButtonBox>
#include <QTableWidget>
#include <QHeaderView>
#include <QSettings>
#include <QTextEdit>
#include <QTreeWidgetItem>
#include <QMenu>
#include <QContextMenuEvent>
#include <QPainter>
#include <QPainterPath>
#include <QToolButton>
#include <QSizePolicy>
#include <QPointer>
#include <QCoreApplication>
#include <QFileDialog>
#include <QListWidget>
#include <QFile>
#include <QMessageBox>
#include <QAbstractItemView>
#include <QApplication>
#include <QSet>
#include <QPalette>
#include <QStyleOptionViewItem>
#include <QItemSelectionModel>
#include <functional>
#include <opendaq/opendaq.h>
#include <coretypes/function_ptr.h>
#include <coretypes/procedure_ptr.h>
#include <opendaq/search_filter_factory.h>
#include <cmath>
#include <algorithm>

// ─────────────────────────────────────────────────────────────────────────────
// DeviceTreeWidget — QTreeWidget that draws a full-width light-orange top/bottom
// edge across selected rows (branch/indent column included). A ::item stylesheet
// border only covers the cell, not the indentation, so the edge is painted here.
// ─────────────────────────────────────────────────────────────────────────────
namespace {
class DeviceTreeWidget : public QTreeWidget
{
public:
    using QTreeWidget::QTreeWidget;

protected:
    void drawRow(QPainter *painter, const QStyleOptionViewItem &options,
                 const QModelIndex &index) const override
    {
        QTreeWidget::drawRow(painter, options, index);  // fill + branch/arrow + text
        // State_Selected isn't reliably set on the row-level options passed here,
        // so consult the selection model directly.
        const bool selected =
            (options.state & QStyle::State_Selected) ||
            (selectionModel() && selectionModel()->isSelected(index));
        if (!selected) return;
        painter->save();
        painter->setClipping(false);   // base drawRow may have left a clip set
        painter->setPen(QPen(Theme::treeSelEdge(), 1));  // orange (dark) / blue (light)
        const int yTop = options.rect.top();
        const int yBot = options.rect.bottom();
        const int xRight = viewport()->width() - 1;
        painter->drawLine(0, yTop, xRight, yTop);
        painter->drawLine(0, yBot, xRight, yBot);
        painter->restore();
    }
};
} // namespace

// ─── Theme-aware style helpers ────────────────────────────────────────────────
namespace {
    inline QString propHeaderSS() {
        return QString("background: %1; border-bottom: 1px solid %2;")
            .arg(Theme::panelHeader().name(), Theme::panelBorder().name());
    }
    inline QString propTitleSS() {
        return QString("color: %1; font-weight: bold; font-size: 11pt; background: transparent; border: none;")
            .arg(Theme::accentColor().name());
    }
    inline QString propErrorBarSS() {
        return QString("background: %1; color: %2; font-size: 9pt; padding: 4px 10px; border-bottom: 1px solid %3;")
            .arg(Theme::errorBg().name())
            .arg(Theme::errorFg().name())
            .arg(Theme::errorBorder().name());
    }
    inline QString previewHeaderSS() {
        return QString(
            "background: %1; color: %2; font-weight: bold; font-size: 11pt;"
            "padding: 8px 12px; border-bottom: 1px solid %3;")
            .arg(Theme::panelHeader().name())
            .arg(Theme::accentColor().name())
            .arg(Theme::panelBorder().name());
    }
    inline QString collapsibleToggleSS() {
        return QString(
            "QPushButton { background: %1; color: %2; text-align: left;"
            "  border: none; padding: 5px 8px; font-weight: bold; }"
            "QPushButton:checked { background: %3; }")
            .arg(Theme::containerBg().name())
            .arg(Theme::accentColor().name())
            .arg(Theme::panelBg().name());
    }
    inline QString listEditBtnSS() {
        return QString(
            "QPushButton { background: %1; color: %2; border: 1px solid %2;"
            "  border-radius: 4px; padding: 2px 10px; }"
            "QPushButton:hover { background: %3; }")
            .arg(Theme::containerBg().name())
            .arg(Theme::accentColor().name())
            .arg(Theme::panelHeader().name());
    }
    inline QString actionBtnNormalSS() {
        return QString(
            "QPushButton { background: %1; color: %2; border: 1px solid %3;"
            "  border-radius: 4px; padding: 4px 12px; font-weight: bold; }"
            "QPushButton:hover { background: %4; }"
            "QPushButton:pressed { background: %1; }")
            .arg(Theme::containerBg().name())
            .arg(Theme::axisLabel().name())
            .arg(Theme::accentColor().name())
            .arg(Theme::panelHeader().name());
    }
    inline QString actionBtnResultSS() {
        return QString(
            "QPushButton { background: %1; color: %2; border: 1px solid %2;"
            "  border-radius: 4px; padding: 4px 12px; font-weight: bold; }")
            .arg(Theme::containerBg().name())
            .arg(Theme::accentColor().name());
    }
    inline QString dlgSS() {
        return QString(
            "QDialog { background: %1; color: %2; }"
            "QLabel { color: %3; }"
            "QTableWidget { background: %4; color: %2; gridline-color: %5; border: 1px solid %6; }"
            "QTableWidget::item:selected { background: %7; color: %8; }"
            "QHeaderView::section { background: %9; color: %3; border: none; padding: 4px; font-size: 9pt; }"
            "QScrollBar:vertical { background: %1; width: 8px; }"
            "QScrollBar::handle:vertical { background: %6; border-radius: 4px; }"
            "QPushButton { background: %9; color: %3; border: 1px solid %5; border-radius: 4px; padding: 4px 14px; }"
            "QPushButton:hover { background: %4; }"
            "QPushButton#ok { color: %7; border-color: %7; }")
            .arg(Theme::panelBg().name())       // 1 dialog bg
            .arg(Theme::textColor().name())     // 2 text
            .arg(Theme::axisLabel().name())     // 3 label
            .arg(Theme::plotArea().name())      // 4 table bg / hover
            .arg(Theme::gridMajor().name())     // 5 gridline
            .arg(Theme::plotBorder().name())    // 6 scrollbar handle / border
            .arg(Theme::accentColor().name())   // 7 selection / ok color
            .arg(Theme::isDark() ? "#000" : "#FFF")  // 8 selection text
            .arg(Theme::panelHeader().name());  // 9 header section
    }
} // namespace

// ─── helpers ─────────────────────────────────────────────────────────────────

// Read active state from a component, defaulting to true if unsupported.
static bool componentIsActive(const daq::ComponentPtr &comp)
{
    try { return comp.assigned() && (bool)comp.getActive(); }
    catch (...) { return true; }
}

// Severity color from a component's status container: red for any "Error",
// orange for any "Warning"; invalid QColor when there is no error/warning status.
static QColor componentStatusColor(const daq::ComponentPtr &comp)
{
    if (!comp.assigned()) return {};
    try {
        auto sc = comp.getStatusContainer();
        if (!sc.assigned()) return {};
        auto keys = sc.getStatuses().getKeyList();
        bool warn = false;
        for (daq::SizeT i = 0; i < keys.getCount(); ++i) {
            QString v;
            try { v = QString::fromStdString(sc.getStatus(keys.getItemAt(i)).toString()).toLower(); }
            catch (...) { continue; }
            if (v.contains("error")) return QColor("#FF6157");  // red — highest priority
            if (v.contains("warn"))  warn = true;
        }
        if (warn) return QColor("#FFD21A");  // orange/yellow
    } catch (...) {}
    return {};
}

// Tree dot: red on error, orange on warning, else green (active) / grey (inactive).
static QIcon statusDotIcon(const daq::ComponentPtr &comp)
{
    QColor c = componentStatusColor(comp);
    if (!c.isValid())
        c = componentIsActive(comp) ? QColor("#44CC44") : QColor("#666666");
    QPixmap px(12, 12);
    px.fill(Qt::transparent);
    QPainter p(&px);
    p.setRenderHint(QPainter::Antialiasing);
    p.setBrush(c);
    p.setPen(Qt::NoPen);
    p.drawEllipse(1, 1, 10, 10);
    // Register the same pixmap for Normal AND Selected states, otherwise Qt
    // auto-tints the dot with the selection highlight when the row is selected.
    QIcon icon;
    icon.addPixmap(px, QIcon::Normal);
    icon.addPixmap(px, QIcon::Selected);
    return icon;
}

static daq::ComponentPtr wrapComponent(void *raw)
{
    if (!raw) return {};
    auto *iface = static_cast<daq::IComponent *>(raw);
    return daq::ComponentPtr(iface);
}

// Store a component reference counted in a tree item.
static void storeComponent(QTreeWidgetItem *item, const daq::ComponentPtr &comp,
                            const QString &connStr)
{
    if (comp.assigned()) {
        daq::IComponent *raw = comp.getObject();
        raw->addRef();
        item->setData(0, Qt::UserRole + 1, QVariant::fromValue<void *>(static_cast<void *>(raw)));
    } else {
        item->setData(0, Qt::UserRole + 1, QVariant::fromValue<void *>(nullptr));
    }
    item->setData(0, Qt::UserRole + 2, connStr);
}

static daq::ComponentPtr loadComponent(QTreeWidgetItem *item)
{
    void *raw = item->data(0, Qt::UserRole + 1).value<void *>();
    if (!raw) return {};
    auto *iface = static_cast<daq::IComponent *>(raw);
    return daq::ComponentPtr(iface);
}

// Nearest IDevice at or above the given tree item. Walking the TREE (rather than
// the component parent chain) also resolves folder nodes (Channels / Function
// Blocks / Signals), which carry no component of their own.
static daq::DevicePtr deviceFromTreeItem(QTreeWidgetItem *item)
{
    for (QTreeWidgetItem *it = item; it; it = it->parent()) {
        daq::ComponentPtr c = loadComponent(it);
        if (c.assigned()) {
            auto d = c.asPtrOrNull<daq::IDevice>();
            if (d.assigned()) return d;
        }
    }
    return {};
}

static void releaseTreeItem(QTreeWidgetItem *item)
{
    void *raw = item->data(0, Qt::UserRole + 1).value<void *>();
    if (raw) {
        static_cast<daq::IComponent *>(raw)->releaseRef();
        item->setData(0, Qt::UserRole + 1, QVariant::fromValue<void *>(nullptr));
    }
    for (int i = 0; i < item->childCount(); ++i)
        releaseTreeItem(item->child(i));
}

// Add a function-block node with its input ports, then recurse into any nested
// function blocks (instances). Used for device-level, channel-level, and nested FBs.
static void addFunctionBlockNode(QTreeWidgetItem *parent, const daq::FunctionBlockPtr &fb,
                                 const QString &connStr)
{
    auto *fbItem = new QTreeWidgetItem(parent);
    storeComponent(fbItem, fb, connStr);
    fbItem->setData(0, Qt::UserRole + 3, QString("fb"));
    QString name;
    try { name = QString::fromStdString(fb.getName()); } catch (...) { name = "FunctionBlock"; }
    fbItem->setText(0, name);
    fbItem->setIcon(0, statusDotIcon(fb));

    // Input ports
    try {
        for (const auto &port : fb.getInputPorts()) {
            auto *portItem = new QTreeWidgetItem(fbItem);
            storeComponent(portItem, port, connStr);
            portItem->setData(0, Qt::UserRole + 3, QString("port"));
            QString portName;
            try { portName = QString::fromStdString(port.getName()); } catch (...) { portName = "InputPort"; }
            portItem->setText(0, portName);
            portItem->setIcon(0, statusDotIcon(port));
        }
    } catch (...) {}

    // Child function-block instances (e.g. "IIR filter 1/2" inside "IIR filter
    // math 1") are intentionally NOT added to the tree — they are managed in the
    // "Instances & Previews" column when this host block is selected.
}

// ─────────────────────────────────────────────────────────────────────────────
// ConfigurationTab
// ─────────────────────────────────────────────────────────────────────────────

ConfigurationTab::ConfigurationTab(QWidget *parent)
    : QWidget(parent)
{
    auto *rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);

    // Toolbar across the top (device actions + component status)
    buildToolbar(rootLayout);

    m_splitter = new QSplitter(Qt::Horizontal, this);

    // Column 1 — Device Tree
    m_deviceTree = new DeviceTreeWidget(this);
    m_deviceTree->setHeaderLabel("Devices");
    m_deviceTree->setMinimumWidth(160);
    m_deviceTree->setFont(QFont("Segoe UI", 10));
    // Appearance is handled by the global application stylesheet (Theme.h).
    // The branch/indentation column is drawn by the base style (not the item
    // stylesheet), so its selection fill uses the palette Highlight — set it to
    // the same dark orange as ::item:selected so the whole row is one uniform bar
    // with no default (blue) highlight, while keeping the expand/collapse arrows.
    {
        QPalette pal = m_deviceTree->palette();
        pal.setColor(QPalette::Highlight, Theme::treeSelBody());
        pal.setColor(QPalette::HighlightedText, QColor("#FFFFFF"));
        m_deviceTree->setPalette(pal);
    }

    // Column 2 — Property Editor
    m_propertyEditor = new PropertyEditor(this);

    // Column 3 — "Instances & Previews": a top bar (title + Add Instance) over a
    // vertical splitter that stacks one preview panel per shown instance.
    m_previewColumn = new QWidget(this);
    m_previewColumn->setMinimumWidth(200);
    auto *colLayout = new QVBoxLayout(m_previewColumn);
    colLayout->setContentsMargins(0, 0, 0, 0);
    colLayout->setSpacing(0);

    m_previewTopBar = new QWidget(m_previewColumn);
    m_previewTopBar->setAttribute(Qt::WA_StyledBackground, true);
    auto *tbLayout = new QHBoxLayout(m_previewTopBar);
    tbLayout->setContentsMargins(12, 6, 8, 6);
    tbLayout->setSpacing(8);
    m_instTitle = new QLabel("Preview", m_previewTopBar);
    m_addInstanceBtn = new QToolButton(m_previewTopBar);
    m_addInstanceBtn->setText("+ Add Instance");
    m_addInstanceBtn->setToolButtonStyle(Qt::ToolButtonTextOnly);
    m_addInstanceBtn->setCursor(Qt::PointingHandCursor);
    m_addInstanceBtn->setVisible(false);
    connect(m_addInstanceBtn, &QToolButton::clicked, this, &ConfigurationTab::onAddInstance);
    tbLayout->addWidget(m_instTitle, 1);
    tbLayout->addWidget(m_addInstanceBtn, 0);
    colLayout->addWidget(m_previewTopBar, 0);
    applyPreviewColumnTheme();

    m_instanceSplitter = new QSplitter(Qt::Vertical, m_previewColumn);
    m_instanceSplitter->setChildrenCollapsible(false);
    colLayout->addWidget(m_instanceSplitter, 1);

    m_splitter->addWidget(m_deviceTree);
    m_splitter->addWidget(m_propertyEditor);
    m_splitter->addWidget(m_previewColumn);

    // Default 1/4 : 1/4 : 1/2
    m_splitter->setSizes({250, 250, 500});
    m_splitter->setStretchFactor(0, 1);
    m_splitter->setStretchFactor(1, 1);
    m_splitter->setStretchFactor(2, 2);
    m_splitter->setCollapsible(0, false);
    m_splitter->setCollapsible(1, false);
    m_splitter->setCollapsible(2, false);

    // Restore persisted splitter state
    {
        QSettings s("OpenDAQ", "openDAQExplorer");
        QByteArray saved = s.value("configTabSplitter").toByteArray();
        if (!saved.isEmpty())
            m_splitter->restoreState(saved);
    }

    // Persist splitter changes immediately when the user drags a handle
    connect(m_splitter, &QSplitter::splitterMoved, this, [this](int, int) {
        QSettings s("OpenDAQ", "openDAQExplorer");
        s.setValue("configTabSplitter", m_splitter->saveState());
    });

    rootLayout->addWidget(m_splitter);

    connect(m_deviceTree, &QTreeWidget::currentItemChanged,
            this, [this](QTreeWidgetItem *, QTreeWidgetItem *) {
                onTreeSelectionChanged();
            });

    // Persist expand/collapse state whenever the user toggles a node.
    connect(m_deviceTree, &QTreeWidget::itemExpanded,
            this, [this](QTreeWidgetItem *) { saveTreeExpansion(); });
    connect(m_deviceTree, &QTreeWidget::itemCollapsed,
            this, [this](QTreeWidgetItem *) { saveTreeExpansion(); });

    connect(m_propertyEditor, &PropertyEditor::activeChanged,
            this, &ConfigurationTab::onComponentActiveChanged);

    // Refresh the toolbar Status button + tree dot when the selected component's
    // status changes.
    connect(m_propertyEditor, &PropertyEditor::statusChanged,
            this, &ConfigurationTab::onComponentStatusChanged);
}

ConfigurationTab::~ConfigurationTab()
{
    // Release any stored ref-counted component pointers
    for (int i = 0; i < m_deviceTree->topLevelItemCount(); ++i)
        releaseTreeItem(m_deviceTree->topLevelItem(i));
}

void ConfigurationTab::setDevicesTab(DevicesTab *devicesTab)
{
    m_devicesTab = devicesTab;
    connect(devicesTab, &DevicesTab::devicesChanged,
            this, &ConfigurationTab::onDevicesChanged);
    connect(devicesTab, &DevicesTab::selectionChanged,
            this, &ConfigurationTab::onExternalSelectionChanged,
            Qt::UniqueConnection);
}

void ConfigurationTab::onTabActivated()
{
    LOG("ConfigurationTab::onTabActivated");
    refreshTree();
    LOG("ConfigurationTab::onTabActivated done");
}

void ConfigurationTab::onDevicesChanged()
{
    refreshTree();
}

// Recompute the dot icon (status severity, else active/inactive) of every tree
// item that maps to the given component.
void ConfigurationTab::updateTreeIconsFor(const daq::ComponentPtr &component)
{
    if (!component.assigned()) return;
    auto *targetIface = static_cast<daq::IComponent *>(component);
    std::function<void(QTreeWidgetItem *)> update = [&](QTreeWidgetItem *item) {
        void *raw = item->data(0, COMP_ROLE).value<void *>();
        if (raw && static_cast<daq::IComponent *>(raw) == targetIface)
            item->setIcon(0, statusDotIcon(component));
        for (int i = 0; i < item->childCount(); ++i)
            update(item->child(i));
    };
    for (int i = 0; i < m_deviceTree->topLevelItemCount(); ++i)
        update(m_deviceTree->topLevelItem(i));
}

void ConfigurationTab::onComponentActiveChanged(daq::ComponentPtr component, bool active)
{
    if (!component.assigned()) return;

    updateTreeIconsFor(component);

    // Update any preview panel currently showing this component
    for (auto *panel : m_instancePanels)
        panel->notifyActiveChanged(component, active);

    // Keep the toolbar Active button in sync (e.g. external client toggled it).
    updateToolbarState();
}

void ConfigurationTab::onComponentStatusChanged(daq::ComponentPtr component)
{
    updateTreeIconsFor(component);
    updateToolbarState();
}

// ─── Tree building ────────────────────────────────────────────────────────────

void ConfigurationTab::refreshTree()
{
    LOG("ConfigurationTab::refreshTree start");
    if (!m_devicesTab) { LOG("refreshTree: no devicesTab"); return; }

    // Ignore expand/collapse signals fired by the programmatic setExpanded() calls
    // during rebuild so they don't overwrite the persisted state.
    m_restoringTree = true;

    // Release old component refs before clearing
    LOG("refreshTree: releasing tree items");
    for (int i = 0; i < m_deviceTree->topLevelItemCount(); ++i)
        releaseTreeItem(m_deviceTree->topLevelItem(i));
    LOG("refreshTree: deviceTree->clear");
    m_deviceTree->clear();
    LOG("refreshTree: propertyEditor->clear");
    m_propertyEditor->clear();
    LOG("refreshTree: previewPanel->stopAll");
    clearInstancePanels();
    LOG("refreshTree: connectedDevices");
    auto connected = m_devicesTab->connectedDevices();
    LOG("refreshTree: connected count=" << connected.size());
    for (const auto &pair : connected) {
        const daq::DevicePtr &dev = pair.second;
        if (!dev.assigned()) continue;

        auto *devItem = new QTreeWidgetItem(m_deviceTree);
        storeComponent(devItem, dev, pair.first);
        devItem->setData(0, Qt::UserRole + 3, QString("device"));

        QString devName;
        try {
            devName = QString::fromStdString(dev.getInfo().getName());
            if (devName.contains("PseudoDevice", Qt::CaseInsensitive) ||
                devName.contains("NativeStreaming", Qt::CaseInsensitive)) {
                QString model = QString::fromStdString(dev.getInfo().getModel());
                devName = model.isEmpty() ? pair.first : model;
            }
        } catch (...) { devName = pair.first; }

        devItem->setText(0, QString("\U0001F5A5  %1").arg(devName));
        QFont bf = devItem->font(0); bf.setBold(true);
        devItem->setFont(0, bf);
        devItem->setForeground(0, Theme::deviceItemFg());

        addIoFolderToTree(devItem, dev.getInputsOutputsFolder(), pair.first);
        addFunctionBlocksToTree(devItem, dev, pair.first);
        addSubDevicesToTree(devItem, dev, pair.first);

        // Fallback for native streaming pseudo-devices: no channels/sub-devices,
        // but signals are directly accessible.
        if (devItem->childCount() == 0) {
            try {
                auto sigs = dev.getSignals(daq::search::Recursive(daq::search::Visible()));
                if (sigs.getCount() == 0) sigs = dev.getSignals();
                if (sigs.getCount() > 0) {
                    auto *folder = new QTreeWidgetItem(devItem);
                    folder->setText(0, "\U0001F4C1  Signals");
                    folder->setData(0, Qt::UserRole + 1, QVariant::fromValue<void *>(nullptr));
                    folder->setData(0, Qt::UserRole + 2, pair.first);
                    folder->setForeground(0, Theme::folderItemFg());
                    for (const auto &sig : sigs) {
                        try { if (!sig.getDescriptor().assigned()) continue; } catch (...) {}
                        auto *sigItem = new QTreeWidgetItem(folder);
                        storeComponent(sigItem, sig, pair.first);
                        sigItem->setData(0, Qt::UserRole + 3, QString("signal"));
                        QString sigName;
                        try { sigName = QString::fromStdString(sig.getName()); }
                        catch (...) { sigName = "Signal"; }
                        sigItem->setText(0, QString("\U0001F4F6  %1").arg(sigName));
                    }
                    if (folder->childCount() == 0) {
                        devItem->removeChild(folder);
                        delete folder;
                    } else {
                        folder->setExpanded(true);
                    }
                }
            } catch (...) {}
        }

        devItem->setExpanded(true);
    }
    LOG("ConfigurationTab::refreshTree done");

    // Restore persisted expanded/collapsed state, then the last selection.
    applyTreeExpansion();
    restoreTreeSelection();

    m_restoringTree = false;
}

// Recursively walk an IO folder (or sub-folder) and add channels/sub-folders to the tree.
// Creates a "📁  Channels" wrapper node when called from the top level (parent is the device item).
void ConfigurationTab::addIoFolderToTree(QTreeWidgetItem *parent,
                                          const daq::FolderPtr &folder,
                                          const QString &connStr)
{
    if (!folder.assigned()) return;

    daq::ListPtr<daq::IComponent> items;
    try { items = folder.getItems(); } catch (...) { return; }
    if (!items.assigned() || items.getCount() == 0) return;

    // Wrap in a header node only at the top level (parent is a device item)
    QString parentType = parent->data(0, Qt::UserRole + 3).toString();
    bool isTopLevel = (parentType == "device");
    QTreeWidgetItem *container = parent;
    if (isTopLevel) {
        container = new QTreeWidgetItem(parent);
        container->setText(0, "\U0001F4C1  Channels");
        container->setData(0, Qt::UserRole + 1, QVariant::fromValue<void *>(nullptr));
        container->setData(0, Qt::UserRole + 2, connStr);
        container->setForeground(0, Theme::folderItemFg());
        container->setExpanded(true);
    }

    for (const auto &comp : items) {
        // Try channel first
        daq::ChannelPtr ch;
        try { ch = comp.asPtr<daq::IChannel>(); } catch (...) {}
        if (ch.assigned()) {
            auto *chItem = new QTreeWidgetItem(container);
            storeComponent(chItem, ch, connStr);
            chItem->setData(0, Qt::UserRole + 3, QString("channel"));
            QString name;
            try { name = QString::fromStdString(ch.getName()); } catch (...) { name = "Channel"; }
            chItem->setText(0, name);
            chItem->setIcon(0, statusDotIcon(ch));
            // Function blocks on the channel (recurse into nested instances)
            try {
                for (const auto &fb : ch.getFunctionBlocks())
                    addFunctionBlockNode(chItem, fb, connStr);
            } catch (...) {}
            continue;
        }

        // Try sub-folder (IO folder organising channels into groups)
        daq::FolderPtr sub;
        try { sub = comp.asPtr<daq::IFolder>(); } catch (...) {}
        if (sub.assigned()) {
            QString subName;
            try { subName = QString::fromStdString(sub.getName()); } catch (...) { subName = "Group"; }
            auto *subItem = new QTreeWidgetItem(container);
            storeComponent(subItem, sub, connStr);
            subItem->setData(0, Qt::UserRole + 3, QString("folder"));
            subItem->setText(0, QString("\U0001F4C1  %1").arg(subName));
            subItem->setForeground(0, Theme::folderItemFg());
            subItem->setExpanded(true);
            addIoFolderToTree(subItem, sub, connStr);
        }
    }

    // Clean up empty wrapper
    if (isTopLevel && container->childCount() == 0) {
        parent->removeChild(container);
        delete container;
    }
}

void ConfigurationTab::addFunctionBlocksToTree(QTreeWidgetItem *parent,
                                                const daq::DevicePtr &dev,
                                                const QString &connStr)
{
    QList<daq::FunctionBlockPtr> fbs;
    try {
        auto fbList = dev.getFunctionBlocks();
        for (const auto &fb : fbList) fbs.append(fb);
    } catch (...) { return; }

    if (fbs.isEmpty()) return;

    auto *folderItem = new QTreeWidgetItem(parent);
    folderItem->setText(0, "\U0001F4C1  Function Blocks");
    folderItem->setData(0, Qt::UserRole + 1, QVariant::fromValue<void *>(nullptr));
    folderItem->setData(0, Qt::UserRole + 2, connStr);
    folderItem->setForeground(0, Theme::folderItemFg());
    folderItem->setExpanded(true);

    for (const auto &fb : fbs)
        addFunctionBlockNode(folderItem, fb, connStr);
}

void ConfigurationTab::addSubDevicesToTree(QTreeWidgetItem *parent,
                                            const daq::DevicePtr &dev,
                                            const QString &connStr)
{
    try {
        auto devices = dev.getDevices();
        for (const auto &sub : devices) {
            auto *subItem = new QTreeWidgetItem(parent);
            storeComponent(subItem, sub, connStr);
            subItem->setData(0, Qt::UserRole + 3, QString("device"));
            QString name;
            try {
                name = QString::fromStdString(sub.getInfo().getName());
                if (name.contains("PseudoDevice", Qt::CaseInsensitive) ||
                    name.contains("NativeStreaming", Qt::CaseInsensitive)) {
                    QString model = QString::fromStdString(sub.getInfo().getModel());
                    name = model.isEmpty() ? connStr : model;
                }
            } catch (...) { name = "SubDevice"; }
            subItem->setText(0, QString("\U0001F5A5  %1").arg(name));
            subItem->setForeground(0, Theme::deviceItemFg());

            addIoFolderToTree(subItem, sub.getInputsOutputsFolder(), connStr);
            addFunctionBlocksToTree(subItem, sub, connStr);
            addSubDevicesToTree(subItem, sub, connStr);
        }
    } catch (...) {}
}

// ─── Tree selection ───────────────────────────────────────────────────────────

// Strip leading icon + spaces from tree item display text to get the bare name
static QString itemBareName(const QString &text)
{
    // Items are formatted as "\uXXXX  Name" — strip up to and including first double-space
    int idx = text.indexOf("  ");
    return (idx >= 0) ? text.mid(idx + 2) : text;
}

static QTreeWidgetItem *findItemByName(QTreeWidgetItem *root, const QString &name)
{
    if (!root) return nullptr;
    if (itemBareName(root->text(0)) == name) return root;
    for (int i = 0; i < root->childCount(); ++i) {
        auto *found = findItemByName(root->child(i), name);
        if (found) return found;
    }
    return nullptr;
}

void ConfigurationTab::restoreTreeSelection()
{
    if (!m_devicesTab) return;
    QString name = m_devicesTab->lastSelectedName();
    if (name.isEmpty()) return;

    for (int i = 0; i < m_deviceTree->topLevelItemCount(); ++i) {
        auto *found = findItemByName(m_deviceTree->topLevelItem(i), name);
        if (found) {
            m_blockExternalSync = true;
            m_deviceTree->setCurrentItem(found);
            m_blockExternalSync = false;
            // Trigger property + preview load manually (setCurrentItem emits currentItemChanged)
            return;
        }
    }
}

// Stable key for a tree node across restarts: the path of item texts from the
// root, joined by a unit-separator (names include their emoji prefix, so devices,
// folders, channels and function blocks all get distinct, stable keys).
static QString treeItemPath(QTreeWidgetItem *item)
{
    QStringList parts;
    for (QTreeWidgetItem *it = item; it; it = it->parent())
        parts.prepend(it->text(0));
    return parts.join(QChar(0x1F));
}

void ConfigurationTab::saveTreeExpansion()
{
    if (m_restoringTree) return;   // don't persist state mid-rebuild
    QStringList expanded, collapsed;
    std::function<void(QTreeWidgetItem *)> walk = [&](QTreeWidgetItem *item) {
        if (item->childCount() > 0)
            (item->isExpanded() ? expanded : collapsed) << treeItemPath(item);
        for (int i = 0; i < item->childCount(); ++i)
            walk(item->child(i));
    };
    for (int i = 0; i < m_deviceTree->topLevelItemCount(); ++i)
        walk(m_deviceTree->topLevelItem(i));

    QSettings s("OpenDAQ", "openDAQExplorer");
    s.setValue("configTreeExpanded", expanded);
    s.setValue("configTreeCollapsed", collapsed);
}

void ConfigurationTab::applyTreeExpansion()
{
    QSettings s("OpenDAQ", "openDAQExplorer");
    const QStringList expanded  = s.value("configTreeExpanded").toStringList();
    const QStringList collapsed = s.value("configTreeCollapsed").toStringList();
    if (expanded.isEmpty() && collapsed.isEmpty()) return;  // no saved state → keep defaults

    const QSet<QString> exp(expanded.begin(), expanded.end());
    const QSet<QString> col(collapsed.begin(), collapsed.end());
    std::function<void(QTreeWidgetItem *)> walk = [&](QTreeWidgetItem *item) {
        if (item->childCount() > 0) {
            const QString key = treeItemPath(item);
            if (col.contains(key))      item->setExpanded(false);
            else if (exp.contains(key)) item->setExpanded(true);
            // else: leave the default expansion set during build
        }
        for (int i = 0; i < item->childCount(); ++i)
            walk(item->child(i));
    };
    for (int i = 0; i < m_deviceTree->topLevelItemCount(); ++i)
        walk(m_deviceTree->topLevelItem(i));
}

void ConfigurationTab::onExternalSelectionChanged(const QString &name)
{
    if (m_blockExternalSync) return;
    if (name.isEmpty()) return;
    for (int i = 0; i < m_deviceTree->topLevelItemCount(); ++i) {
        auto *found = findItemByName(m_deviceTree->topLevelItem(i), name);
        if (found) {
            m_blockExternalSync = true;
            m_deviceTree->setCurrentItem(found);
            m_blockExternalSync = false;
            return;
        }
    }
}

void ConfigurationTab::onTreeSelectionChanged()
{
    auto *item = m_deviceTree->currentItem();
    if (!item) {
        m_selComponent = nullptr;
        m_selDevice    = nullptr;
        m_selType.clear();
        updateToolbarState();
        m_propertyEditor->clear();
        rebuildPreviewColumn(nullptr);
        return;
    }

    daq::ComponentPtr comp = loadComponent(item);
    QString connStr = item->data(0, Qt::UserRole + 2).toString();

    // Remember selection for the toolbar
    m_selComponent = comp;
    m_selType      = item->data(0, COMPTYPE_ROLE).toString();
    m_selDevice    = deviceFromTreeItem(item);  // owning device (incl. folder nodes)
    updateToolbarState();

    // view-only if not a "real" component (folder nodes have null component)
    bool forceReadonly = !comp.assigned();

    m_propertyEditor->load(comp, forceReadonly);

    connect(m_propertyEditor, &PropertyEditor::propertyWritten,
            this, &ConfigurationTab::onPropertyWritten,
            Qt::UniqueConnection);

    rebuildPreviewColumn(comp);

    // Save selection name for cross-tab sync and persistence
    if (!m_blockExternalSync && comp.assigned()) {
        QString bareName = itemBareName(item->text(0));
        if (m_devicesTab) m_devicesTab->setLastSelectedName(bareName);
    }
}

void ConfigurationTab::onPropertyWritten(daq::ComponentPtr /*component*/)
{
    // Save group expand state BEFORE deferring reload (form still alive now)
    m_propertyEditor->saveGroupState();
    // Defer reload so the widget that emitted propertyWritten is not destroyed
    // while its signal handler is still on the call stack.
    QTimer::singleShot(0, this, [this]() {
        auto *item = m_deviceTree->currentItem();
        if (!item) return;
        daq::ComponentPtr comp = loadComponent(item);
        if (!comp.assigned()) return;
        m_propertyEditor->load(comp, false);
        // A property change can alter the function block's input ports and output
        // signals (and a host's child instances), so rebuild the whole column.
        rebuildPreviewColumn(comp);
    });
}

// Gather every signal in the system that could be connected to an input port —
// all signals of every connected device, recursively.
QVector<daq::SignalPtr> ConfigurationTab::collectConnectableSignals() const
{
    QVector<daq::SignalPtr> out;
    QSet<QString> seen;  // dedupe by global id
    if (!m_devicesTab) return out;

    auto connected = m_devicesTab->connectedDevices();
    for (const auto &pair : connected) {
        const daq::DevicePtr &dev = pair.second;
        if (!dev.assigned()) continue;
        daq::ListPtr<daq::ISignal> sigs;
        try { sigs = dev.getSignalsRecursive(); }
        catch (...) {
            try { sigs = dev.getSignals(daq::search::Recursive(daq::search::Any())); }
            catch (...) { continue; }
        }
        if (!sigs.assigned()) continue;
        for (const auto &s : sigs) {
            try {
                // Skip domain (time) signals — you connect data signals to inputs.
                if (!s.getDomainSignal().assigned()) continue;
                QString gid = QString::fromStdString(s.getGlobalId());
                if (seen.contains(gid)) continue;
                seen.insert(gid);
                out.append(s);
            } catch (...) {}
        }
    }
    return out;
}

// A function-block input port was (dis)connected — refresh property editor and
// the whole preview column (deferred so the emitting combo isn't destroyed
// mid-callback).
void ConfigurationTab::onInputPortConnectionChanged()
{
    QTimer::singleShot(0, this, [this]() {
        auto *item = m_deviceTree->currentItem();
        if (!item) return;
        daq::ComponentPtr comp = loadComponent(item);
        if (!comp.assigned()) return;
        m_propertyEditor->load(comp, false);
        rebuildPreviewColumn(comp);
    });
}

// ── Column 3 dispatch ──────────────────────────────────────────────────────────

// Function-block hosting helpers (defined further below, in the toolbar section).
static daq::DictPtr<daq::IString, daq::IFunctionBlockType>
availableFbTypes(const daq::ComponentPtr &c);
static daq::FunctionBlockPtr addFbTo(const daq::ComponentPtr &c, const daq::StringPtr &typeId);
static void removeFbFrom(const daq::ComponentPtr &container, const daq::FunctionBlockPtr &fb);

bool ConfigurationTab::isInstanceHost(const daq::ComponentPtr &component) const
{
    if (!component.assigned()) return false;
    // A channel IS-A function block in openDAQ, but it is a signal source — show a
    // plain preview of its output signals, never the instance manager.
    if (component.asPtrOrNull<daq::IChannel>().assigned()) return false;
    auto fb = component.asPtrOrNull<daq::IFunctionBlock>();
    if (!fb.assigned()) return false;
    try { if (fb.getFunctionBlocks().getCount() > 0) return true; } catch (...) {}
    auto types = availableFbTypes(component);
    return types.assigned() && types.getCount() > 0;
}

void ConfigurationTab::clearInstancePanels()
{
    for (auto *panel : m_instancePanels) {
        panel->stopAll();
        delete panel;
    }
    m_instancePanels.clear();
}

SignalPreviewPanel *ConfigurationTab::addInstancePanel()
{
    auto *panel = new SignalPreviewPanel(m_instanceSplitter);
    connect(panel, &SignalPreviewPanel::inputPortConnectionChanged,
            this, &ConfigurationTab::onInputPortConnectionChanged);
    m_instanceSplitter->addWidget(panel);
    m_instancePanels.append(panel);
    return panel;
}

// Create one child instance on `host` (first available FB type) and connect its
// first input port to the first available signal so it produces data immediately.
// Returns true if an instance was added.
static bool autoCreateInstance(const daq::ComponentPtr &host,
                               const QVector<daq::SignalPtr> &avail)
{
    auto types = availableFbTypes(host);
    if (!types.assigned() || types.getCount() == 0) return false;
    daq::FunctionBlockPtr created;
    try {
        auto firstType = types.getKeyList().getItemAt(0);
        created = addFbTo(host, firstType);
    } catch (...) { return false; }
    if (!created.assigned()) return false;
    if (!avail.isEmpty()) {
        try {
            auto ports = created.getInputPorts();
            if (ports.assigned() && ports.getCount() > 0)
                ports.getItemAt(0).connect(avail.first());
        } catch (...) {}
    }
    return true;
}

void ConfigurationTab::applyPreviewColumnTheme()
{
    if (m_previewTopBar)
        m_previewTopBar->setStyleSheet(QString("background: %1;").arg(Theme::panelHeader().name()));
    if (m_instTitle)
        m_instTitle->setStyleSheet(QString("color: %1; font-weight: bold; font-size: 11pt;"
                                           " background: transparent;")
                                       .arg(Theme::accentColor().name()));
    if (m_addInstanceBtn)
        m_addInstanceBtn->setStyleSheet(
            QString("QToolButton { background: %1; color: %2; border: 1px solid %3;"
                    " border-radius: 4px; padding: 3px 10px; }"
                    "QToolButton:hover { border-color: %4; }")
                .arg(Theme::containerBg().name(), Theme::textColor().name(),
                     Theme::panelBorder().name(), Theme::accentColor().name()));
}

// Builds column 3 for the current selection: an instance-manager view (one panel
// per child function block, + Add Instance) when the selection hosts instances,
// otherwise a single preview panel for the component itself.
void ConfigurationTab::rebuildPreviewColumn(const daq::ComponentPtr &component)
{
    clearInstancePanels();

    const bool host = isInstanceHost(component);
    m_addInstanceBtn->setVisible(host);

    if (!component.assigned()) {
        m_instTitle->setText("Preview");
        addInstancePanel();  // empty placeholder panel
        return;
    }

    const QVector<daq::SignalPtr> avail = collectConnectableSignals();

    if (host) {
        m_instTitle->setText("Instances & Previews");

        daq::ListPtr<daq::IFunctionBlock> children;
        try { children = component.asPtr<daq::IFunctionBlock>().getFunctionBlocks(); } catch (...) {}
        const int childCount = children.assigned() ? (int)children.getCount() : 0;

        // A host must always have at least one instance: if it has none, create one
        // automatically and wire its first input to the first available signal so
        // it works immediately, then rebuild.
        if (childCount == 0) {
            if (autoCreateInstance(component, avail)) {
                rebuildPreviewColumn(component);
                return;
            }
            auto *panel = addInstancePanel();
            panel->setTitle("No instances available");
            panel->showComponent(nullptr);
            return;
        }

        // ✕ remove is offered only when more than one instance exists — the last
        // instance cannot be removed.
        const bool allowRemove = childCount > 1;
        for (const auto &child : children) {
            auto *panel = addInstancePanel();
            QString name;
            try { name = QString::fromStdString(child.getName()); } catch (...) {}
            panel->setTitle(name.isEmpty() ? QStringLiteral("Instance") : name);
            panel->setRemovable(allowRemove);
            const daq::FunctionBlockPtr captured = child;
            connect(panel, &SignalPreviewPanel::removeRequested, this,
                    [this, captured, component]() {
                        // Guard: never remove the last remaining instance.
                        try {
                            if (component.asPtr<daq::IFunctionBlock>().getFunctionBlocks().getCount() <= 1)
                                return;
                        } catch (...) {}
                        if (QMessageBox::question(this, "Remove Instance",
                                QString("Remove instance \"%1\"?")
                                    .arg(QString::fromStdString(captured.getName())))
                            != QMessageBox::Yes)
                            return;
                        try { removeFbFrom(component, captured); }
                        catch (const std::exception &e) {
                            QMessageBox::warning(this, "Remove instance", e.what()); return; }
                        rebuildPreviewColumn(loadComponent(m_deviceTree->currentItem()));
                    });
            panel->setAvailableSignals(avail);
            panel->showComponent(child);
        }
        return;
    }

    // Non-host: single preview of the selected component (existing behaviour).
    QString name;
    try { name = QString::fromStdString(component.getName()); } catch (...) {}
    auto *panel = addInstancePanel();
    panel->setTitle(name.isEmpty() ? QStringLiteral("Preview") : name);
    panel->setAvailableSignals(avail);
    panel->showComponent(component);
    m_instTitle->setText("Preview");
}

// + Add Instance: add a child function block to the selected host, then rebuild.
void ConfigurationTab::onAddInstance()
{
    daq::ComponentPtr host = m_selComponent;
    if (!isInstanceHost(host)) return;

    QStringList ids, labels;
    try {
        auto types = availableFbTypes(host);
        auto keys = types.getKeyList();
        for (daq::SizeT i = 0; i < keys.getCount(); ++i) {
            auto key = keys.getItemAt(i);
            QString id = QString::fromStdString(key.toString());
            QString name = id;
            try {
                QString n = QString::fromStdString(types.get(key).getName());
                if (!n.trimmed().isEmpty()) name = n;
            } catch (...) {}
            ids << id;
            labels << name;
        }
    } catch (const std::exception &e) { QMessageBox::warning(this, "Add instance", e.what()); return; }
    if (ids.isEmpty()) return;

    QString chosenId;
    if (ids.size() == 1) {
        chosenId = ids.first();
    } else {
        QDialog dlg(this);
        dlg.setWindowTitle("Add Instance");
        dlg.resize(440, 340);
        auto *v = new QVBoxLayout(&dlg);
        v->addWidget(new QLabel(QString("Add an instance to \"%1\":")
                        .arg(QString::fromStdString(host.getName())), &dlg));
        auto *list = new QListWidget(&dlg);
        list->addItems(labels);
        list->setCurrentRow(0);
        v->addWidget(list);
        auto *btns = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
        connect(btns, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
        connect(btns, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
        connect(list, &QListWidget::itemDoubleClicked, &dlg, &QDialog::accept);
        v->addWidget(btns);
        if (dlg.exec() != QDialog::Accepted) return;
        int row = list->currentRow();
        if (row < 0 || row >= ids.size()) return;
        chosenId = ids[row];
    }

    try { addFbTo(host, daq::String(chosenId.toUtf8().constData())); }
    catch (const std::exception &e) { QMessageBox::warning(this, "Add instance", e.what()); return; }
    rebuildPreviewColumn(host);
}

// ─────────────────────────────────────────────────────────────────────────────
// Toolbar (device actions + component status)
// ─────────────────────────────────────────────────────────────────────────────

static QString toolbarSS()
{
    return QString(
        "QWidget#ConfigToolBar { background: %1; border-bottom: 1px solid %4; }"
        "QToolButton { background: %2; color: %5; border: 1px solid %4;"
        "  border-radius: 4px; padding: 4px 10px; }"
        "QToolButton:hover:enabled { border-color: %3; }"
        "QToolButton:checked { background: %3; color: #FFFFFF; border-color: %3; }"
        "QToolButton:disabled { color: %6; border-color: %4; }"
    ).arg(Theme::panelBg().name(),      // %1 toolbar background
          Theme::containerBg().name(),  // %2 button background
          Theme::accentColor().name(),  // %3 accent (hover/checked)
          Theme::panelBorder().name(),  // %4 borders
          Theme::textColor().name(),    // %5 button text
          Theme::mutedText().name());   // %6 disabled text
}

static QToolButton *makeToolButton(const QString &text, const QString &tip, bool checkable = false)
{
    auto *b = new QToolButton();
    b->setText(text);
    b->setToolTip(tip);
    b->setCheckable(checkable);
    b->setToolButtonStyle(Qt::ToolButtonTextOnly);
    b->setCursor(Qt::PointingHandCursor);
    return b;
}

static QFrame *toolbarSep()
{
    auto *line = new QFrame();
    line->setObjectName("ConfigToolBarSep");
    line->setFrameShape(QFrame::VLine);
    line->setStyleSheet(QString("color:%1;").arg(Theme::panelBorder().name()));
    return line;
}

static void toolbarError(QWidget *parent, const QString &title, const QString &msg)
{
    QMessageBox box(QMessageBox::Warning, title, msg, QMessageBox::Ok, parent);
    box.exec();
}

// Display names differ from the SDK enum (per spec):
//   enum 2 (SDK "Operation")      → shown as "Configuration"  (device unlocked)
//   enum 3 (SDK "Safe Operation") → shown as "Operation"      (device locked)
static QString opModeName(int v)
{
    switch (v) {
        case 0: return "Unknown";
        case 1: return "Idle";
        case 2: return "Configuration";
        case 3: return "Operation";
        default: return QString("Mode %1").arg(v);
    }
}

// The "Operation" display mode (SDK enum 3) locks the device; all others unlock.
static bool opModeLocks(int v) { return v == 3; }

// ── Function-block hosting: both IDevice and IFunctionBlock can host FBs ──
static bool canHostFb(const daq::ComponentPtr &c)
{
    return c.assigned() && (c.asPtrOrNull<daq::IDevice>().assigned() ||
                            c.asPtrOrNull<daq::IFunctionBlock>().assigned());
}

static daq::DictPtr<daq::IString, daq::IFunctionBlockType>
availableFbTypes(const daq::ComponentPtr &c)
{
    if (c.assigned()) {
        if (auto d = c.asPtrOrNull<daq::IDevice>(); d.assigned())
            { try { return d.getAvailableFunctionBlockTypes(); } catch (...) {} }
        else if (auto fb = c.asPtrOrNull<daq::IFunctionBlock>(); fb.assigned())
            { try { return fb.getAvailableFunctionBlockTypes(); } catch (...) {} }
    }
    return {};
}

static daq::FunctionBlockPtr addFbTo(const daq::ComponentPtr &c, const daq::StringPtr &typeId)
{
    if (auto d = c.asPtrOrNull<daq::IDevice>(); d.assigned())
        return d.addFunctionBlock(typeId);
    if (auto fb = c.asPtrOrNull<daq::IFunctionBlock>(); fb.assigned())
        return fb.addFunctionBlock(typeId);
    return {};
}

static void removeFbFrom(const daq::ComponentPtr &container, const daq::FunctionBlockPtr &fb)
{
    if (auto d = container.asPtrOrNull<daq::IDevice>(); d.assigned())        { d.removeFunctionBlock(fb); return; }
    if (auto f = container.asPtrOrNull<daq::IFunctionBlock>(); f.assigned())   f.removeFunctionBlock(fb);
}

// Nearest FB-hosting ancestor ABOVE the given tree item (the selected FB's container).
static daq::ComponentPtr fbContainerFromTreeItem(QTreeWidgetItem *item)
{
    for (QTreeWidgetItem *it = item ? item->parent() : nullptr; it; it = it->parent()) {
        daq::ComponentPtr c = loadComponent(it);
        if (canHostFb(c)) return c;
    }
    return {};
}

// Run a blocking task behind a small modal "busy" popup + wait cursor.
static void runWithBusyPopup(QWidget *parent, const QString &message,
                             const std::function<void()> &work)
{
    QApplication::setOverrideCursor(Qt::WaitCursor);
    QDialog dlg(parent, Qt::Dialog | Qt::FramelessWindowHint);
    dlg.setModal(true);
    dlg.setStyleSheet(QString("QDialog{background:%1;border:1px solid %2;}"
                              "QLabel{color:#EEEEEE;font-size:11pt;}")
                          .arg(Theme::panelBg().name(), Theme::accentColor().name()));
    auto *v = new QVBoxLayout(&dlg);
    v->setContentsMargins(28, 20, 28, 20);
    v->addWidget(new QLabel(message, &dlg));
    dlg.show();
    QApplication::processEvents();
    try { work(); }
    catch (...) { dlg.close(); QApplication::restoreOverrideCursor(); throw; }
    dlg.close();
    QApplication::restoreOverrideCursor();
}

void ConfigurationTab::buildToolbar(QBoxLayout *outer)
{
    m_toolbar = new QWidget(this);
    m_toolbar->setObjectName("ConfigToolBar");
    m_toolbar->setStyleSheet(toolbarSS());
    // Keep the toolbar at its natural height so the splitter fills the rest.
    m_toolbar->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);

    auto *lay = new QHBoxLayout(m_toolbar);
    lay->setContentsMargins(8, 5, 8, 5);
    lay->setSpacing(6);

    // ── Device actions ──
    m_opModeLabel = new QLabel("Mode:", m_toolbar);
    m_opModeLabel->setStyleSheet(QString("color:%1;").arg(Theme::subtleText().name()));
    m_opModeCombo = new ArrowComboBox();
    m_opModeCombo->setMinimumWidth(130);
    connect(m_opModeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &ConfigurationTab::onOpModeChanged);

    m_addFbBtn = makeToolButton("\xE2\x9E\x95 Add FB", "Add a function block to the device");
    connect(m_addFbBtn, &QToolButton::clicked, this, &ConfigurationTab::onAddFunctionBlock);

    m_removeFbBtn = makeToolButton("\xE2\x9E\x96 Remove FB", "Remove the selected function block");
    connect(m_removeFbBtn, &QToolButton::clicked, this, &ConfigurationTab::onRemoveFunctionBlock);

    m_loadCfgBtn = makeToolButton("\xF0\x9F\x93\x82 Load", "Load device configuration (.ods)");
    connect(m_loadCfgBtn, &QToolButton::clicked, this, &ConfigurationTab::onLoadConfig);

    m_saveCfgBtn = makeToolButton("\xF0\x9F\x92\xBE Save", "Save device configuration (.ods)");
    connect(m_saveCfgBtn, &QToolButton::clicked, this, &ConfigurationTab::onSaveConfig);

    // ── Component status ──
    m_tbActiveBtn = makeToolButton("Active", "Toggle component active state", true);
    connect(m_tbActiveBtn, &QToolButton::clicked, this, &ConfigurationTab::onToggleActive);

    m_attrBtn = makeToolButton("\xE2\x98\xB0 Attributes", "Show component attributes");
    connect(m_attrBtn, &QToolButton::clicked, this, &ConfigurationTab::onShowAttributes);

    m_statusBtn = makeToolButton("\xE2\x97\x86 Status", "Show status table");
    connect(m_statusBtn, &QToolButton::clicked, this, &ConfigurationTab::onShowStatus);

    lay->addWidget(m_opModeLabel);
    lay->addWidget(m_opModeCombo);
    lay->addWidget(toolbarSep());
    lay->addWidget(m_addFbBtn);
    lay->addWidget(m_removeFbBtn);
    lay->addWidget(toolbarSep());
    lay->addWidget(m_loadCfgBtn);
    lay->addWidget(m_saveCfgBtn);
    lay->addWidget(toolbarSep());
    lay->addWidget(m_tbActiveBtn);
    lay->addWidget(m_attrBtn);
    lay->addWidget(m_statusBtn);
    lay->addStretch(1);

    outer->addWidget(m_toolbar);
}

void ConfigurationTab::changeEvent(QEvent *e)
{
    QWidget::changeEvent(e);
    if ((e->type() == QEvent::StyleChange || e->type() == QEvent::PaletteChange) && m_toolbar) {
        m_toolbar->setStyleSheet(toolbarSS());
        if (m_opModeLabel)
            m_opModeLabel->setStyleSheet(QString("color:%1;").arg(Theme::subtleText().name()));
        for (auto *sep : m_toolbar->findChildren<QFrame *>())
            sep->setStyleSheet(QString("color:%1;").arg(Theme::panelBorder().name()));
        updateToolbarState();   // re-applies the dynamic Active / Status button styles

        applyPreviewColumnTheme();   // column-3 top bar (title + Add Instance)

        // Re-tint the tree selection (branch fill via palette; edge repaints itself).
        if (m_deviceTree) {
            QPalette pal = m_deviceTree->palette();
            pal.setColor(QPalette::Highlight, Theme::treeSelBody());
            pal.setColor(QPalette::HighlightedText, QColor("#FFFFFF"));
            m_deviceTree->setPalette(pal);
            m_deviceTree->viewport()->update();
        }
    }
}

daq::DevicePtr ConfigurationTab::deviceForSelection() const
{
    // Resolved from the tree hierarchy in onTreeSelectionChanged so that folder
    // nodes and any child item map to their owning device.
    return m_selDevice;
}

daq::ComponentPtr ConfigurationTab::addFbTarget() const
{
    // If the selected component can itself host function blocks (a device or a
    // function block that supports nested FBs), add into it; otherwise fall back
    // to the owning device.
    if (m_selComponent.assigned()) {
        auto t = availableFbTypes(m_selComponent);
        if (t.assigned() && t.getCount() > 0)
            return m_selComponent;
    }
    return deviceForSelection();
}

void ConfigurationTab::updateToolbarState()
{
    if (!m_toolbar) return;
    m_updatingToolbar = true;

    daq::DevicePtr dev = deviceForSelection();
    const bool hasDev  = dev.assigned();
    const bool hasComp = m_selComponent.assigned();

    bool locked = false;
    if (hasDev) { try { locked = dev.isLocked(); } catch (...) {} }

    // Operation mode
    QList<int> modes;
    int curMode = -1;
    if (hasDev) {
        try {
            auto avail = dev.getAvailableOperationModes();
            if (avail.assigned())
                for (daq::SizeT i = 0; i < avail.getCount(); ++i)
                    try { modes << static_cast<int>(avail.getItemAt(i).asPtr<daq::IInteger>()); }
                    catch (...) {}
        } catch (...) {}
        try { curMode = static_cast<int>(dev.getOperationMode()); } catch (...) {}
    }
    const bool hasModes = !modes.isEmpty();
    m_opModeLabel->setVisible(hasModes);
    m_opModeCombo->setVisible(hasModes);
    if (hasModes) {
        m_opModeCombo->blockSignals(true);
        m_opModeCombo->clear();
        int sel = -1;
        for (int i = 0; i < modes.size(); ++i) {
            m_opModeCombo->addItem(opModeName(modes[i]), modes[i]);
            if (modes[i] == curMode) sel = i;
        }
        if (sel >= 0) m_opModeCombo->setCurrentIndex(sel);
        // Always enabled — switching mode is how the device is (un)locked.
        m_opModeCombo->setEnabled(true);
        m_opModeCombo->blockSignals(false);
    }

    // Add / remove function block — target is the selected component if it can
    // host FBs, otherwise the owning device.
    bool canAddFb = false;
    if (!locked) {
        auto types = availableFbTypes(addFbTarget());
        canAddFb = types.assigned() && types.getCount() > 0;
    }
    m_addFbBtn->setEnabled(canAddFb);
    m_removeFbBtn->setEnabled(hasDev && !locked && m_selType == "fb");

    // Load / save config
    m_loadCfgBtn->setEnabled(hasDev && !locked);
    m_saveCfgBtn->setEnabled(hasDev);

    // Active — light-green border + text when active; default styling when inactive.
    bool active = false, activeOk = false;
    if (hasComp) { try { active = m_selComponent.getActive(); activeOk = true; } catch (...) {} }
    m_tbActiveBtn->setEnabled(hasComp && activeOk && !locked);
    m_tbActiveBtn->setChecked(active);
    m_tbActiveBtn->setText(active ? "Active" : "Inactive");
    if (active)
        m_tbActiveBtn->setStyleSheet(
            "QToolButton { background:#12331E; color:#3DDC6B; border:1px solid #3DDC6B;"
            " border-radius:4px; padding:4px 10px; font-weight:bold; }");
    else
        m_tbActiveBtn->setStyleSheet(QString());  // default toolbar styling

    // Attributes — available for any selected component
    m_attrBtn->setEnabled(hasComp);

    // Status — label "Status" + description; colour by value (Ok/Warning/Error).
    // Light/vivid shade for border + text, darker shade of the same base for body.
    QString statusText  = "Status";
    QString statusValue;
    QString statusLight, statusDark;   // empty → default toolbar styling
    bool    hasStatus = false;
    if (hasComp) {
        try {
            auto sc = m_selComponent.getStatusContainer();
            if (sc.assigned()) {
                auto statuses = sc.getStatuses();
                auto keys = statuses.getKeyList();
                if (keys.getCount() > 0) {
                    hasStatus = true;
                    auto k = keys.getItemAt(0);
                    statusValue = QString::fromStdString(sc.getStatus(k).toString());
                    QString desc;
                    try { desc = QString::fromStdString(sc.getStatusMessage(k)); } catch (...) {}
                    if (desc.trimmed().isEmpty()) desc = statusValue;
                    statusText = QString("Status: %1").arg(desc);

                    const QString v = statusValue.toLower();
                    if      (v.contains("ok"))    { statusLight = "#3DDC6B"; statusDark = "#12331E"; } // green
                    else if (v.contains("warn"))  { statusLight = "#FFD21A"; statusDark = "#332B08"; } // yellow
                    else if (v.contains("error")) { statusLight = "#FF6157"; statusDark = "#331311"; } // red
                }
            }
        } catch (...) {}
    }
    m_statusBtn->setEnabled(hasStatus);
    m_statusBtn->setText(statusText);
    m_statusBtn->setToolTip(hasStatus ? statusValue : QString());
    if (statusLight.isEmpty()) {
        m_statusBtn->setStyleSheet(QString());  // fall back to toolbar stylesheet
    } else {
        m_statusBtn->setStyleSheet(
            QString("QToolButton { background:%1; color:%2; border:1px solid %2;"
                    " border-radius:4px; padding:4px 10px; font-weight:bold; }")
                .arg(statusDark, statusLight));
    }

    m_updatingToolbar = false;
}

void ConfigurationTab::onOpModeChanged(int index)
{
    if (m_updatingToolbar || index < 0) return;
    daq::DevicePtr dev = deviceForSelection();
    if (!dev.assigned()) return;
    const int mode = m_opModeCombo->itemData(index).toInt();
    try {
        dev.setOperationMode(static_cast<daq::OperationModeType>(mode));
        // The operation mode drives the lock: "Operation" locks, others unlock.
        if (opModeLocks(mode)) { if (!dev.isLocked()) dev.lock(); }
        else                   { if (dev.isLocked())  dev.unlock(); }
    }
    catch (const std::exception &e) { toolbarError(this, "Operation mode", e.what()); }

    updateToolbarState();
    // Lock state changes read-only-ness; reload the property editor to reflect it.
    if (m_selComponent.assigned())
        m_propertyEditor->load(m_selComponent, opModeLocks(mode));
}

void ConfigurationTab::onAddFunctionBlock()
{
    daq::ComponentPtr target = addFbTarget();
    if (!target.assigned()) return;

    QStringList ids, labels;
    try {
        auto types = availableFbTypes(target);
        auto keys = types.getKeyList();
        for (daq::SizeT i = 0; i < keys.getCount(); ++i) {
            auto key = keys.getItemAt(i);
            QString id = QString::fromStdString(key.toString());
            QString name = id;
            try {
                QString n = QString::fromStdString(types.get(key).getName());
                if (!n.trimmed().isEmpty()) name = n;
            } catch (...) {}
            ids << id;               // typeId — used for addFunctionBlock()
            labels << name;          // show only the human-readable name
        }
    } catch (const std::exception &e) { toolbarError(this, "Add function block", e.what()); return; }
    if (ids.isEmpty()) return;

    QDialog dlg(this);
    dlg.setWindowTitle("Add Function Block");
    dlg.resize(440, 340);
    auto *v = new QVBoxLayout(&dlg);
    v->addWidget(new QLabel(QString("Add a function block to \"%1\":")
                    .arg(QString::fromStdString(target.getName())), &dlg));
    auto *list = new QListWidget(&dlg);
    list->addItems(labels);
    list->setCurrentRow(0);
    v->addWidget(list);
    auto *btns = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    connect(btns, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(btns, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    connect(list, &QListWidget::itemDoubleClicked, &dlg, &QDialog::accept);
    v->addWidget(btns);
    if (dlg.exec() != QDialog::Accepted) return;

    int row = list->currentRow();
    if (row < 0 || row >= ids.size()) return;
    try { addFbTo(target, daq::String(ids[row].toUtf8().constData())); }
    catch (const std::exception &e) { toolbarError(this, "Add function block", e.what()); return; }
    refreshTree();
}

void ConfigurationTab::onRemoveFunctionBlock()
{
    if (m_selType != "fb" || !m_selComponent.assigned()) return;
    auto fb = m_selComponent.asPtrOrNull<daq::IFunctionBlock>();
    if (!fb.assigned()) return;

    // Remove from the FB's actual container (a device OR a parent function block).
    daq::ComponentPtr container = fbContainerFromTreeItem(m_deviceTree->currentItem());
    if (!container.assigned()) container = deviceForSelection();
    if (!container.assigned()) return;

    if (QMessageBox::question(this, "Remove Function Block",
            QString("Remove function block \"%1\"?")
                .arg(QString::fromStdString(m_selComponent.getName()))) != QMessageBox::Yes)
        return;
    try { removeFbFrom(container, fb); }
    catch (const std::exception &e) { toolbarError(this, "Remove function block", e.what()); return; }
    refreshTree();
}

void ConfigurationTab::onSaveConfig()
{
    daq::DevicePtr dev = deviceForSelection();
    if (!dev.assigned()) return;
    QString fn = QFileDialog::getSaveFileName(this, "Save Configuration", QString(),
                    "openDAQ setup (*.ods);;All files (*.*)");
    if (fn.isEmpty()) return;
    if (!fn.contains('.')) fn += ".ods";
    try {
        runWithBusyPopup(this, "Saving setup file\xE2\x80\xA6", [&]() {
            QString cfg = QString::fromStdString(dev.saveConfiguration());
            QFile f(fn);
            if (!f.open(QIODevice::WriteOnly | QIODevice::Text))
                throw std::runtime_error(("Cannot open file for writing:\n" + fn).toStdString());
            f.write(cfg.toUtf8());
            f.close();
        });
    } catch (const std::exception &e) { toolbarError(this, "Save configuration", e.what()); }
}

void ConfigurationTab::onLoadConfig()
{
    daq::DevicePtr dev = deviceForSelection();
    if (!dev.assigned()) return;
    QString fn = QFileDialog::getOpenFileName(this, "Load Configuration", QString(),
                    "openDAQ setup (*.ods);;All files (*.*)");
    if (fn.isEmpty()) return;
    QFile f(fn);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        toolbarError(this, "Load configuration", "Cannot open file:\n" + fn);
        return;
    }
    QString text = QString::fromUtf8(f.readAll());
    f.close();
    try {
        runWithBusyPopup(this, "Loading setup file\xE2\x80\xA6", [&]() {
            dev.loadConfiguration(daq::String(text.toUtf8().constData()));
        });
    }
    catch (const std::exception &e) { toolbarError(this, "Load configuration", e.what()); return; }
    refreshTree();
}

void ConfigurationTab::onToggleActive()
{
    if (!m_selComponent.assigned()) { updateToolbarState(); return; }
    bool want = m_tbActiveBtn->isChecked();
    try { m_selComponent.setActive(want); }
    catch (const std::exception &e) { toolbarError(this, "Active", e.what()); }
    bool now = want;
    try { now = m_selComponent.getActive(); } catch (...) {}
    onComponentActiveChanged(m_selComponent, now);  // update tree icon + preview
    updateToolbarState();
}

void ConfigurationTab::onShowAttributes()
{
    if (!m_selComponent.assigned()) return;

    struct Row { QString name, value; bool locked = false; };
    QVector<Row> rows;

    // Names of read-only (locked) attributes, lower-cased for matching.
    QSet<QString> lockedNames;
    try {
        auto la = m_selComponent.getLockedAttributes();
        if (la.assigned())
            for (daq::SizeT i = 0; i < la.getCount(); ++i)
                lockedNames.insert(QString::fromStdString(la.getItemAt(i).toString()).toLower());
    } catch (...) {}

    auto add = [&](const QString &n, const QString &v) {
        rows.push_back({ n, v, lockedNames.contains(n.toLower()) });
    };
    try { add("Name",        QString::fromStdString(m_selComponent.getName())); }        catch (...) {}
    try { add("Local Id",    QString::fromStdString(m_selComponent.getLocalId())); }     catch (...) {}
    try { add("Global Id",   QString::fromStdString(m_selComponent.getGlobalId())); }    catch (...) {}
    try { add("Description", QString::fromStdString(m_selComponent.getDescription())); } catch (...) {}
    try { add("Active",      m_selComponent.getActive()  ? "true" : "false"); }          catch (...) {}
    try { add("Visible",     m_selComponent.getVisible() ? "true" : "false"); }          catch (...) {}
    try {
        auto t = m_selComponent.getTags();
        QStringList tg;
        if (t.assigned()) {
            auto l = t.getList();
            for (daq::SizeT i = 0; i < l.getCount(); ++i)
                tg << QString::fromStdString(l.getItemAt(i).toString());
        }
        add("Tags", tg.join(", "));
    } catch (...) {}

    QDialog dlg(this);
    dlg.setWindowTitle("Attributes");
    dlg.resize(520, 340);
    auto *v = new QVBoxLayout(&dlg);
    v->addWidget(new QLabel(QString("Attributes of \"%1\":")
                    .arg(QString::fromStdString(m_selComponent.getName())), &dlg));
    auto *table = new QTableWidget(rows.size(), 3, &dlg);
    table->setHorizontalHeaderLabels({"Attribute", "Value", "Locked"});
    table->horizontalHeader()->setStretchLastSection(false);
    table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    table->verticalHeader()->setVisible(false);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionMode(QAbstractItemView::NoSelection);
    for (int i = 0; i < rows.size(); ++i) {
        table->setItem(i, 0, new QTableWidgetItem(rows[i].name));
        table->setItem(i, 1, new QTableWidgetItem(rows[i].value));
        table->setItem(i, 2, new QTableWidgetItem(rows[i].locked ? "yes" : ""));
    }
    table->resizeColumnsToContents();
    table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    v->addWidget(table);
    auto *btns = new QDialogButtonBox(QDialogButtonBox::Ok, &dlg);
    connect(btns, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    v->addWidget(btns);
    dlg.exec();
}

void ConfigurationTab::onShowStatus()
{
    if (!m_selComponent.assigned()) return;
    struct Row { QString name, value, message; };
    QVector<Row> rows;
    try {
        auto sc = m_selComponent.getStatusContainer();
        if (sc.assigned()) {
            auto statuses = sc.getStatuses();
            auto keys = statuses.getKeyList();
            for (daq::SizeT i = 0; i < keys.getCount(); ++i) {
                auto k = keys.getItemAt(i);
                Row r;
                r.name = QString::fromStdString(k.toString());
                try { r.value   = QString::fromStdString(sc.getStatus(k).toString()); } catch (...) {}
                try { r.message = QString::fromStdString(sc.getStatusMessage(k)); }      catch (...) {}
                rows << r;
            }
        }
    } catch (const std::exception &e) { toolbarError(this, "Status", e.what()); return; }

    QDialog dlg(this);
    dlg.setWindowTitle("Status");
    dlg.resize(500, 320);
    auto *v = new QVBoxLayout(&dlg);
    auto *table = new QTableWidget(rows.size(), 3, &dlg);
    table->setHorizontalHeaderLabels({"Status", "Value", "Message"});
    table->horizontalHeader()->setStretchLastSection(true);
    table->verticalHeader()->setVisible(false);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionMode(QAbstractItemView::NoSelection);
    for (int i = 0; i < rows.size(); ++i) {
        table->setItem(i, 0, new QTableWidgetItem(rows[i].name));
        table->setItem(i, 1, new QTableWidgetItem(rows[i].value));
        table->setItem(i, 2, new QTableWidgetItem(rows[i].message));
    }
    table->resizeColumnsToContents();
    v->addWidget(table);
    auto *btns = new QDialogButtonBox(QDialogButtonBox::Ok, &dlg);
    connect(btns, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    v->addWidget(btns);
    dlg.exec();
}

// ─────────────────────────────────────────────────────────────────────────────
// PropertyEditor
// ─────────────────────────────────────────────────────────────────────────────

PropertyEditor::PropertyEditor(QWidget *parent)
    : QWidget(parent)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    // Header row: "Properties" label + Active toggle button
    auto *headerRow = new QWidget(this);
    m_headerRow = headerRow;
    headerRow->setStyleSheet(propHeaderSS());
    auto *headerLayout = new QHBoxLayout(headerRow);
    headerLayout->setContentsMargins(12, 6, 8, 6);
    headerLayout->setSpacing(8);

    m_header = new QLabel("Properties", headerRow);
    m_header->setStyleSheet(propTitleSS());
    headerLayout->addWidget(m_header, 1);
    // Active toggle lives in the Configuration-tab toolbar, not here.

    root->addWidget(headerRow);

    m_errorBar = new QLabel(this);
    m_errorBar->setWordWrap(true);
    m_errorBar->setStyleSheet(propErrorBarSS());
    m_errorBar->setVisible(false);
    root->addWidget(m_errorBar);

    m_scroll = new QScrollArea(this);
    m_scroll->setWidgetResizable(true);
    root->addWidget(m_scroll, 1);

    m_formContainer = new QWidget();
    m_scroll->setWidget(m_formContainer);

    auto *placeholderLayout = new QVBoxLayout(m_formContainer);
    placeholderLayout->setAlignment(Qt::AlignCenter);
    auto *ph = new QLabel("Select a component to view properties", m_formContainer);
    ph->setAlignment(Qt::AlignCenter);
    placeholderLayout->addWidget(ph);
}

PropertyEditor::~PropertyEditor()
{
    if (m_propChangeEvent.assigned() && m_propChangeHandler.assigned()) {
        try { m_propChangeEvent.removeHandler(m_propChangeHandler); } catch (...) {}
    }
}

void PropertyEditor::applyThemeStyles()
{
    if (m_headerRow)  m_headerRow->setStyleSheet(propHeaderSS());
    if (m_header)     m_header->setStyleSheet(propTitleSS());
    if (m_errorBar)   m_errorBar->setStyleSheet(propErrorBarSS());
}

void PropertyEditor::changeEvent(QEvent *e)
{
    QWidget::changeEvent(e);
    if (e->type() == QEvent::StyleChange) {
        applyThemeStyles();
        if (m_component.assigned() && !m_pendingThemeReload) {
            m_pendingThemeReload = true;
            QTimer::singleShot(0, this, [this]() {
                m_pendingThemeReload = false;
                if (m_component.assigned())
                    load(m_component, m_forceReadonly);
            });
        }
    }
}

void PropertyEditor::saveGroupState()
{
    if (!m_formContainer) return;
    for (auto *w : m_formContainer->findChildren<QWidget *>()) {
        if (w->property("isGroup").toBool()) {
            QString title = w->property("groupTitle").toString();
            if (!title.isEmpty())
                m_groupState[title] = w->property("groupExpanded").toBool();
        }
    }
}

void PropertyEditor::clear()
{
    // Unsubscribe from current component
    if (m_propChangeEvent.assigned() && m_propChangeHandler.assigned()) {
        try { m_propChangeEvent.removeHandler(m_propChangeHandler); } catch (...) {}
        m_propChangeEvent = nullptr;
        m_propChangeHandler = nullptr;
    }

    m_component = {};
    m_header->setText("Properties");

    auto *newContainer = new QWidget();
    auto *pl = new QVBoxLayout(newContainer);
    pl->setAlignment(Qt::AlignCenter);
    auto *ph = new QLabel("Select a component to view properties", newContainer);
    ph->setAlignment(Qt::AlignCenter);
    pl->addWidget(ph);

    m_scroll->setWidget(newContainer);
    m_formContainer = newContainer;
}

void PropertyEditor::load(const daq::ComponentPtr &component, bool forceReadonly)
{
    LOG("PropertyEditor::load forceReadonly=" << forceReadonly << " comp.assigned=" << component.assigned());
    const bool componentChanged = [&]() -> bool {
        if (m_component.assigned() != component.assigned()) return true;
        if (!component.assigned()) return false;
        // Compare raw interface pointers
        return static_cast<daq::IComponent*>(m_component) != static_cast<daq::IComponent*>(component);
    }();

    // Only touch the subscription when the component actually changes.
    // Self-triggered reloads (from CoreEvent callback) keep the existing handler alive,
    // preventing any window where changes could be missed.
    if (componentChanged) {
        if (m_propChangeEvent.assigned() && m_propChangeHandler.assigned()) {
            try { m_propChangeEvent.removeHandler(m_propChangeHandler); } catch (...) {}
            m_propChangeEvent = {};
            m_propChangeHandler = {};
        }
    }

    m_component    = component;
    m_forceReadonly = forceReadonly;

    if (forceReadonly)
        m_header->setText("Properties \xe2\x80\x94 Connected as view only");
    else
        m_header->setText("Properties");

    auto *newContainer = new QWidget();
    auto *outerLayout = new QVBoxLayout(newContainer);
    outerLayout->setContentsMargins(8, 8, 8, 8);
    outerLayout->setSpacing(6);

    if (!component.assigned()) {
        auto *ph = new QLabel("No properties available", newContainer);
        ph->setAlignment(Qt::AlignCenter);
        outerLayout->addWidget(ph);
        outerLayout->addStretch();
        m_scroll->setWidget(newContainer);
        m_formContainer = newContainer;
        return;
    }

    auto *form = new QFormLayout();
    form->setLabelAlignment(Qt::AlignRight | Qt::AlignVCenter);
    form->setFormAlignment(Qt::AlignLeft | Qt::AlignTop);
    form->setRowWrapPolicy(QFormLayout::DontWrapRows);
    form->setHorizontalSpacing(12);
    form->setVerticalSpacing(6);
    outerLayout->addLayout(form);
    outerLayout->addStretch();

    try {
        daq::PropertyObjectPtr propObj = component.template asPtr<daq::IPropertyObject>();
        // Auto-enable UseLvl4 silently before rendering the form
        try {
            auto val = propObj.getPropertyValue("UseLvl4");
            if (val.assigned() && !(bool)val) {
                propObj.setPropertyValue("UseLvl4", daq::Boolean(true));
                LOG("PropertyEditor::load: auto-set UseLvl4=true");
            }
        } catch (...) {}
        buildForm(component, forceReadonly, newContainer, form);
    } catch (...) {}

    if (form->rowCount() == 0) {
        auto *ph = new QLabel("No visible properties", newContainer);
        ph->setAlignment(Qt::AlignCenter);
        outerLayout->insertWidget(0, ph);
    }

    m_scroll->setWidget(newContainer);
    m_formContainer = newContainer;

    // Subscribe only when switching to a new component (not on self-triggered reloads)
    if (componentChanged && component.assigned()) {
        try {
            using HandlerImpl = daq::EventHandlerImpl<daq::ComponentPtr, daq::CoreEventArgsPtr>;
            using Sub = delegate<void(daq::ComponentPtr&, daq::CoreEventArgsPtr&)>;
            QPointer<PropertyEditor> weakSelf(this);
            Sub sub = [weakSelf](daq::ComponentPtr&, daq::CoreEventArgsPtr& args) {
                const daq::Int eventId = args.getEventId();

                // Active attribute changed from an external client
                if (eventId == static_cast<daq::Int>(daq::CoreEventId::AttributeChanged)) {
                    try {
                        auto params = args.getParameters();
                        auto nameVal = params.get("AttributeName");
                        if (!nameVal.assigned()) return;
                        if (static_cast<daq::StringPtr>(nameVal).toStdString() != "Active") return;
                    } catch (...) { return; }
                    QMetaObject::invokeMethod(qApp, [weakSelf]() {
                        if (!weakSelf || !weakSelf->m_component.assigned()) return;
                        bool newActive = false;
                        try { newActive = (bool)weakSelf->m_component.getActive(); } catch (...) { return; }
                        // Toolbar Active button reflects this via the signal below.
                        emit weakSelf->activeChanged(weakSelf->m_component, newActive);
                    }, Qt::QueuedConnection);
                    return;
                }

                // Component status changed — let the toolbar Status button refresh.
                if (eventId == static_cast<daq::Int>(daq::CoreEventId::StatusChanged)) {
                    QMetaObject::invokeMethod(qApp, [weakSelf]() {
                        if (!weakSelf || !weakSelf->m_component.assigned()) return;
                        emit weakSelf->statusChanged(weakSelf->m_component);
                    }, Qt::QueuedConnection);
                    return;
                }

                // Only reload on property-value changes; ignore structural events
                if (eventId != static_cast<daq::Int>(daq::CoreEventId::PropertyValueChanged) &&
                    eventId != static_cast<daq::Int>(daq::CoreEventId::PropertyObjectUpdateEnd))
                    return;
                QMetaObject::invokeMethod(qApp, [weakSelf]() {
                    if (weakSelf)
                        weakSelf->load(weakSelf->m_component, weakSelf->m_forceReadonly);
                }, Qt::QueuedConnection);
            };
            daq::EventHandlerPtr<daq::ComponentPtr, daq::CoreEventArgsPtr> handler;
            daq::createObjectForwarding<daq::IEventHandler, HandlerImpl>(&handler, std::move(sub));
            auto coreEvent = component.getOnComponentCoreEvent();
            coreEvent.getEventPtr().addHandler(handler);
            m_propChangeEvent = coreEvent.getEventPtr();
            m_propChangeHandler = handler;
        } catch (...) {}
    }
}

static QString propTypeToString(daq::CoreType ct)
{
    switch (ct) {
        case daq::CoreType::ctBool:   return "Bool";
        case daq::CoreType::ctInt:    return "Int";
        case daq::CoreType::ctFloat:  return "Float";
        case daq::CoreType::ctString: return "String";
        case daq::CoreType::ctList:   return "List";
        case daq::CoreType::ctDict:   return "Dict";
        case daq::CoreType::ctObject: return "Object";
        case daq::CoreType::ctProc:   return "Proc";
        case daq::CoreType::ctFunc:   return "Func";
        default: return "Unknown";
    }
}

static void addMetadataToMenu(QMenu *menu,
                               const daq::PropertyPtr &prop,
                               const daq::PropertyObjectPtr &obj)
{
    menu->addSeparator();

    auto addInfo = [&](const QString &label, const QString &value) {
        auto *act = menu->addAction(QString("%1:  %2").arg(label, value));
        act->setEnabled(false);
    };

    try {
        addInfo("Name",      QString::fromStdString(prop.getName()));
        addInfo("Type",      propTypeToString(prop.getValueType()));

        try {
            auto val = obj.getPropertyValue(prop.getName());
            addInfo("Value", QString::fromStdString(val.toString()));
        } catch (...) { addInfo("Value", "<unavailable>"); }

        try {
            auto defVal = prop.getDefaultValue();
            if (defVal.assigned())
                addInfo("Default", QString::fromStdString(defVal.toString()));
        } catch (...) {}

        addInfo("Read Only", prop.getReadOnly() ? "Yes" : "No");
        addInfo("Visible",   prop.getVisible()  ? "Yes" : "No");

        try {
            auto unit = prop.getUnit();
            if (unit.assigned())
                addInfo("Unit", QString::fromStdString(unit.getSymbol()));
        } catch (...) {}

        try {
            auto minVal = prop.getMinValue();
            if (minVal.assigned())
                addInfo("Min", QString::fromStdString(minVal.toString()));
        } catch (...) {}

        try {
            auto maxVal = prop.getMaxValue();
            if (maxVal.assigned())
                addInfo("Max", QString::fromStdString(maxVal.toString()));
        } catch (...) {}

        try {
            auto sugVals = prop.getSuggestedValues();
            if (sugVals.assigned() && sugVals.getCount() > 0) {
                QStringList entries;
                for (const auto &v : sugVals)
                    entries << QString::fromStdString(v.toString());
                addInfo("Suggested Values", entries.join(", "));
            }
        } catch (...) {}

        try {
            auto selVals = prop.getSelectionValues();
            if (selVals.assigned()) {
                try {
                    auto lst = selVals.template asPtr<daq::IList>();
                    QStringList entries;
                    for (daq::SizeT i = 0; i < lst.getCount(); ++i)
                        entries << QString::fromStdString(lst.getItemAt(i).toString());
                    addInfo("Selection Values", entries.join(", "));
                } catch (...) {
                    addInfo("Selection Values", QString::fromStdString(selVals.toString()));
                }
            }
        } catch (...) {}

        try {
            auto refProp = prop.getReferencedProperty();
            if (refProp.assigned())
                addInfo("Referenced Property", QString::fromStdString(refProp.getName()));
        } catch (...) {}

        try {
            if (prop.getCoercer().assigned())
                addInfo("Coercer", "defined");
        } catch (...) {}

        try {
            if (prop.getValidator().assigned())
                addInfo("Validator", "defined");
        } catch (...) {}

        try {
            auto desc = prop.getDescription();
            QString ds = QString::fromStdString(desc);
            if (!ds.isEmpty()) addInfo("Description", ds);
        } catch (...) {}

    } catch (...) {}
}

void PropertyEditor::showMetadataDialog(const daq::PropertyPtr &prop,
                                        const daq::PropertyObjectPtr &obj)
{
    QDialog dlg(this);
    dlg.setWindowTitle("Property Metadata");
    dlg.resize(480, 380);
    auto *layout = new QVBoxLayout(&dlg);

    auto *edit = new QTextEdit(&dlg);
    edit->setReadOnly(true);
    edit->setFont(QFont("Consolas", 9));

    QString info;
    try {
        info += QString("Name:              %1\n").arg(
            QString::fromStdString(prop.getName()));
        info += QString("Description:       %1\n").arg(
            QString::fromStdString(prop.getDescription()));
        info += QString("Value Type:        %1\n").arg(
            propTypeToString(prop.getValueType()));

        try {
            auto val = obj.getPropertyValue(prop.getName());
            info += QString("Current Value:     %1\n").arg(
                QString::fromStdString(val.toString()));
        } catch (...) { info += "Current Value:     <unavailable>\n"; }

        try {
            auto defVal = prop.getDefaultValue();
            info += QString("Default Value:     %1\n").arg(
                QString::fromStdString(defVal.toString()));
        } catch (...) {}

        info += QString("Read Only:         %1\n").arg(
            prop.getReadOnly() ? "Yes" : "No");
        info += QString("Visible:           %1\n").arg(
            prop.getVisible() ? "Yes" : "No");

        try {
            auto unit = prop.getUnit();
            if (unit.assigned())
                info += QString("Unit:              %1\n").arg(
                    QString::fromStdString(unit.getSymbol()));
        } catch (...) {}

        try {
            auto minVal = prop.getMinValue();
            if (minVal.assigned())
                info += QString("Min Value:         %1\n").arg(
                    QString::fromStdString(minVal.toString()));
        } catch (...) {}
        try {
            auto maxVal = prop.getMaxValue();
            if (maxVal.assigned())
                info += QString("Max Value:         %1\n").arg(
                    QString::fromStdString(maxVal.toString()));
        } catch (...) {}

        try {
            auto selVals = prop.getSelectionValues();
            if (selVals.assigned()) {
                info += "Selection Values:  ";
                // selVals is a BaseObjectPtr; try to iterate as IList
                try {
                    auto lst = selVals.template asPtr<daq::IList>();
                    QStringList entries;
                    for (daq::SizeT i = 0; i < lst.getCount(); ++i) {
                        entries << QString::fromStdString(
                            lst.getItemAt(i).toString());
                    }
                    info += entries.join(", ") + "\n";
                } catch (...) {
                    info += QString::fromStdString(selVals.toString()) + "\n";
                }
            }
        } catch (...) {}

        try {
            auto refProp = prop.getReferencedProperty();
            if (refProp.assigned())
                info += QString("Referenced Property: %1\n").arg(
                    QString::fromStdString(refProp.getName()));
        } catch (...) {}

        try {
            auto coercer = prop.getCoercer();
            if (coercer.assigned())
                info += "Coercer:           (defined)\n";
        } catch (...) {}

        try {
            auto validator = prop.getValidator();
            if (validator.assigned())
                info += "Validator:         (defined)\n";
        } catch (...) {}

    } catch (...) {
        info = "Could not read property metadata.";
    }

    edit->setPlainText(info);
    layout->addWidget(edit);
    auto *btns = new QDialogButtonBox(QDialogButtonBox::Ok, &dlg);
    connect(btns, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    layout->addWidget(btns);
    dlg.exec();
}

void PropertyEditor::buildForm(const daq::ComponentPtr &component, bool forceReadonly,
                               QWidget * /*container*/, QFormLayout *form)
{
    daq::PropertyObjectPtr obj;
    try {
        obj = component.template asPtr<daq::IPropertyObject>();
    } catch (...) { LOG("buildForm: asPtr<IPropertyObject> threw"); return; }

    daq::ListPtr<daq::IProperty> props;
    try { props = obj.getVisibleProperties(); } catch (...) { LOG("buildForm: getVisibleProperties threw"); }
    LOG("buildForm: visibleProps=" << (props.assigned() ? (int)props.getCount() : -1));
    if (!props.assigned() || props.getCount() == 0) {
        try { props = obj.getAllProperties(); } catch (...) { LOG("buildForm: getAllProperties threw"); }
        LOG("buildForm: allProps=" << (props.assigned() ? (int)props.getCount() : -1));
    }
    if (!props.assigned()) return;

    LOG("buildForm: forceReadonly=" << forceReadonly);
    for (const auto &prop : props) {
        try {
            std::string pn = "<?>"; bool pRO = false;
            try { pn = prop.getName().toStdString(); } catch (...) {}
            try { pRO = (bool)prop.getReadOnly(); } catch (...) {}
            LOG("buildForm: prop=" << pn << " propReadOnly=" << pRO << " effectiveRO=" << (forceReadonly || pRO));
            addPropertyRow(prop, obj, forceReadonly, nullptr, form);
        } catch (...) { try { LOG("buildForm: addPropertyRow threw for " << prop.getName()); } catch(...){} }
    }
    LOG("buildForm: done, form rows=" << form->rowCount());
}

// ─── A collapsible group for nested Object properties ────────────────────────
class CollapsibleGroup : public QWidget
{
public:
    CollapsibleGroup(const QString &title, bool startExpanded = true, QWidget *parent = nullptr)
        : QWidget(parent), m_title(title)
    {
        // Tag for saveGroupState() to find groups by dynamic property scan
        setProperty("isGroup", true);
        setProperty("groupTitle", title);
        setProperty("groupExpanded", startExpanded);

        auto *vl = new QVBoxLayout(this);
        vl->setContentsMargins(0, 2, 0, 2);
        vl->setSpacing(0);

        m_toggle = new QPushButton(QString("%1  %2").arg(startExpanded ? "▼" : "▶").arg(title), this);
        m_toggle->setCheckable(true);
        m_toggle->setChecked(startExpanded);
        m_toggle->setStyleSheet(collapsibleToggleSS());
        vl->addWidget(m_toggle);

        m_body = new QWidget(this);
        m_body->setVisible(startExpanded);
        m_body->setStyleSheet(QString("background: %1;").arg(Theme::panelBg().name()));
        m_bodyLayout = new QFormLayout(m_body);
        m_bodyLayout->setContentsMargins(12, 4, 4, 4);
        m_bodyLayout->setVerticalSpacing(4);
        vl->addWidget(m_body);

        connect(m_toggle, &QPushButton::toggled, this, [this](bool checked) {
            m_body->setVisible(checked);
            setProperty("groupExpanded", checked);
            m_toggle->setText(QString("%1  %2").arg(checked ? "▼" : "▶").arg(m_title));
        });
    }

    QFormLayout *bodyLayout() { return m_bodyLayout; }
    QWidget     *body()       { return m_body; }

protected:
    void changeEvent(QEvent *e) override {
        QWidget::changeEvent(e);
        if (e->type() == QEvent::StyleChange) {
            m_toggle->setStyleSheet(collapsibleToggleSS());
            m_body->setStyleSheet(QString("background: %1;").arg(Theme::panelBg().name()));
        }
    }

private:
    QPushButton *m_toggle;
    QWidget     *m_body;
    QFormLayout *m_bodyLayout;
    QString      m_title;
};

// ─── SmartDoubleSpinBox ───────────────────────────────────────────────────────
class SmartDoubleSpinBox : public QDoubleSpinBox
{
public:
    explicit SmartDoubleSpinBox(QWidget *parent = nullptr)
        : QDoubleSpinBox(parent)
    {
        setDecimals(10);
        setButtonSymbols(QAbstractSpinBox::NoButtons);
    }

    QString textFromValue(double value) const override
    {
        // 6 significant digits, strip trailing zeros
        QString s = QString::number(value, 'g', 6);
        return s;
    }
};

// ─── Row builder ─────────────────────────────────────────────────────────────

void PropertyEditor::addPropertyRow(const daq::PropertyPtr &prop,
                                    const daq::PropertyObjectPtr &obj,
                                    bool forceReadonly,
                                    QWidget * /*container*/,
                                    QFormLayout *form,
                                    const QString &inheritedUnit)
{
    QString propName;
    try { propName = QString::fromStdString(prop.getName()); }
    catch (...) { return; }

    // Hidden internal properties — managed programmatically, not shown in the UI
    if (propName == "UseLvl4") return;

    bool isReadOnly = forceReadonly;
    try { isReadOnly = isReadOnly || (bool)prop.getReadOnly(); } catch (...) {}

    auto makeLabelWidget = [&]() -> QLabel * {
        auto *lbl = new QLabel(propName);
        lbl->setStyleSheet(QString("color: %1;").arg(Theme::subtleText().name()));
        return lbl;
    };

    daq::CoreType ct = daq::CoreType::ctUndefined;
    try { ct = prop.getValueType(); } catch (...) {}

    // ── Procedure / Function → button ─────────────────────────────────────
    if (ct == daq::CoreType::ctProc || ct == daq::CoreType::ctFunc) {
        auto *btn = new QPushButton(propName);
        const QString styleNormal = actionBtnNormalSS();
        const QString styleResult = actionBtnResultSS();
        btn->setStyleSheet(styleNormal);
        const bool isFunc = (ct == daq::CoreType::ctFunc);
        connect(btn, &QPushButton::clicked, this, [this, propName, obj, btn, isFunc, styleNormal, styleResult]() {
            QString resultText = "OK";
            try {
                if (isFunc) {
                    auto funcPtr = obj.getPropertyValue(propName.toStdString())
                                     .template asPtr<daq::IFunction>();
                    auto ret = funcPtr();
                    if (ret.assigned())
                        resultText = QString::fromStdString(ret.toString());
                } else {
                    auto procPtr = obj.getPropertyValue(propName.toStdString())
                                     .template asPtr<daq::IProcedure>();
                    procPtr();
                }
            } catch (const std::exception &e) {
                resultText = QString("Error: %1").arg(e.what());
            } catch (...) {
                resultText = "Error";
            }
            btn->setText(resultText);
            btn->setStyleSheet(styleResult);
            QTimer::singleShot(1000, btn, [btn, propName, styleNormal]() {
                if (btn) { btn->setText(propName); btn->setStyleSheet(styleNormal); }
            });
            // Do NOT emit propertyWritten here — the CoreEvent subscription will
            // auto-reload if the call caused a real state change. Emitting it now
            // would immediately rebuild the form and destroy this button before the
            // 1-second result display has a chance to show.
        });
        // No left label — button text already contains the property name
        form->addRow(btn);
        return;
    }

    // ── Object (nested) → collapsible group ───────────────────────────────
    if (ct == daq::CoreType::ctObject) {
        bool startExpanded = m_groupState.value(propName, true);
        auto *group = new CollapsibleGroup(propName, startExpanded);
        daq::PropertyObjectPtr nested;
        try {
            auto val = obj.getPropertyValue(propName.toStdString());
            nested = val.template asPtr<daq::IPropertyObject>();
        } catch (...) {}

        // Inherit unit from parent object property (e.g. Range.lowValue / Range.highValue)
        QString objectUnit;
        try {
            auto unit = prop.getUnit();
            if (unit.assigned()) objectUnit = QString::fromStdString(unit.getSymbol());
        } catch (...) {}
        if (objectUnit.isEmpty()) objectUnit = inheritedUnit;

        if (nested.assigned()) {
            daq::ListPtr<daq::IProperty> nestedProps;
            try { nestedProps = nested.getVisibleProperties(); } catch (...) {}
            if (nestedProps.assigned()) {
                for (const auto &np : nestedProps) {
                    try {
                        // Do NOT inherit the parent property's read-only flag — each child
                        // property reports its own read-only state. Only inherit forceReadonly
                        // from the top-level (e.g. ViewOnly connection).
                        addPropertyRow(np, nested, forceReadonly,
                                       group->body(), group->bodyLayout(), objectUnit);
                    } catch (...) {}
                }
            }
        }
        form->addRow(group);
        return;
    }

    // ── Selection property → QComboBox ────────────────────────────────────
    // selectionValues can be IList or IDict.
    // IList with string items → stored value is the 0-based index
    // IList with integer items → stored value IS the item value (e.g. 2,4,6,8)
    // IDict → keys are the stored values, values are display labels
    bool isSelection   = false;
    QStringList selEntries;
    QList<int>  selKeys;       // IDict: int key; IList-int: item value
    QStringList selKeyStrs;    // IDict: string key
    bool        selIsDict      = false;
    bool        selIsIntValues = false;  // IList whose items are ctInt (value = item, not index)
    try {
        auto selVals = prop.getSelectionValues();
        if (selVals.assigned() && ct != daq::CoreType::ctFloat) {
            auto lst = selVals.asPtrOrNull<daq::IList>();
            if (lst.assigned()) {
                isSelection = true;
                for (daq::SizeT i = 0; i < lst.getCount(); ++i) {
                    auto item = lst.getItemAt(i);
                    selEntries << QString::fromStdString(item.toString());
                    if (item.getCoreType() == daq::CoreType::ctInt) {
                        selIsIntValues = true;
                        selKeys << static_cast<int>(item);
                    }
                }
            } else {
                auto dct = selVals.asPtrOrNull<daq::IDict>();
                if (dct.assigned()) {
                    isSelection = true;
                    selIsDict   = true;
                    auto keys = dct.getKeyList();
                    for (daq::SizeT i = 0; i < keys.getCount(); ++i) {
                        auto key = keys.getItemAt(i);
                        auto val = dct.get(key);
                        selKeys    << static_cast<int>(key);
                        selKeyStrs << QString::fromStdString(key.toString());
                        selEntries << QString::fromStdString(val.toString());
                    }
                }
            }
        }
    } catch (...) {}

    if (isSelection) {
        // Single-option selection → show a read-only label instead of a combo
        if (selEntries.size() <= 1) {
            QString displayVal = selEntries.isEmpty() ? QString() : selEntries.first();
            auto *lbl = new QLabel(displayVal);
            lbl->setStyleSheet(QString("color: %1; padding: 2px 4px;").arg(Theme::subtleText().name()));
            form->addRow(makeLabelWidget(), lbl);
            return;
        }

        bool selIsString = (ct == daq::CoreType::ctString);

        auto *combo = new ArrowComboBox();
        combo->addItems(selEntries);

        // Determine current index
        try {
            auto cur = obj.getPropertyValue(propName.toStdString());
            if (selIsString) {
                QString curStr = QString::fromStdString(cur.toString());
                int idx = selEntries.indexOf(curStr);
                if (idx >= 0) combo->setCurrentIndex(idx);
            } else if (selIsDict) {
                QString curStr = QString::fromStdString(cur.toString());
                int idx = selKeyStrs.indexOf(curStr);
                if (idx < 0) {
                    try { idx = selKeys.indexOf(static_cast<int>(cur)); } catch (...) {}
                }
                if (idx >= 0) combo->setCurrentIndex(idx);
            } else if (selIsIntValues) {
                int curVal = static_cast<int>(cur);
                int idx = selKeys.indexOf(curVal);
                if (idx >= 0) combo->setCurrentIndex(idx);
            } else {
                int idx = static_cast<int>(cur);
                if (idx >= 0 && idx < combo->count())
                    combo->setCurrentIndex(idx);
            }
        } catch (...) {}

        combo->setEnabled(!isReadOnly);
        // (disabled appearance is handled by the global stylesheet)

        // Context menu
        combo->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(combo, &QComboBox::customContextMenuRequested,
                this, [this, prop, obj, combo](const QPoint &pos) {
                    QPoint gpos = combo->mapToGlobal(pos);
                    QMenu menu;
                    addMetadataToMenu(&menu, prop, obj);
                    menu.exec(gpos);
                });

        if (!isReadOnly) {
            connect(combo, QOverload<int>::of(&QComboBox::currentIndexChanged),
                    this, [this, propName, obj, selEntries, selKeys, selKeyStrs, selIsString, selIsDict, selIsIntValues](int idx) {
                        auto showErr = [this](const QString &msg) {
                            m_errorBar->setText(msg);
                            m_errorBar->setVisible(true);
                            QTimer::singleShot(4000, m_errorBar, [this]() {
                                if (m_errorBar) m_errorBar->setVisible(false);
                            });
                        };
                        try {
                            if (selIsString) {
                                if (idx >= 0 && idx < selEntries.size())
                                    obj.setPropertyValue(propName.toStdString(),
                                                         daq::String(selEntries[idx].toStdString()));
                            } else if (selIsDict) {
                                if (idx >= 0 && idx < selKeyStrs.size())
                                    obj.setPropertyValue(propName.toStdString(),
                                                         daq::String(selKeyStrs[idx].toStdString()));
                            } else if (selIsIntValues) {
                                if (idx >= 0 && idx < selKeys.size())
                                    obj.setPropertyValue(propName.toStdString(),
                                                         daq::Integer(selKeys[idx]));
                            } else {
                                obj.setPropertyValue(propName.toStdString(),
                                                     daq::Integer(idx));
                            }
                        } catch (const std::exception &e) {
                            LOG("setPropertyValue FAILED " << propName.toStdString() << ": " << e.what());
                            showErr(QString("\u26A0 %1: value not accepted by device "
                                            "(may conflict with another setting)")
                                .arg(propName));
                        } catch (...) {
                            LOG("setPropertyValue FAILED " << propName.toStdString() << ": unknown");
                            showErr(QString("\u26A0 %1: value not accepted by device").arg(propName));
                        }
                        Q_EMIT propertyWritten(m_component);
                    });
        }
        form->addRow(makeLabelWidget(), combo);
        return;
    }

    // ── Bool → QCheckBox ──────────────────────────────────────────────────
    if (ct == daq::CoreType::ctBool) {
        auto *cb = new QCheckBox();
        try {
            bool v = (bool)obj.getPropertyValue(propName.toStdString());
            cb->setChecked(v);
        } catch (...) {}
        cb->setEnabled(!isReadOnly);
        // (disabled appearance is handled by the global stylesheet)

        cb->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(cb, &QCheckBox::customContextMenuRequested,
                this, [this, prop, obj, cb](const QPoint &pos) {
                    QPoint gpos = cb->mapToGlobal(pos);
                    QMenu menu;
                    addMetadataToMenu(&menu, prop, obj);
                    menu.exec(gpos);
                });

        if (!isReadOnly) {
            connect(cb, &QCheckBox::checkStateChanged,
                    this, [this, propName, obj](Qt::CheckState state) {
                        try {
                            obj.setPropertyValue(propName.toStdString(),
                                                 daq::Boolean(state == Qt::Checked));
                        } catch (...) {}
                        Q_EMIT propertyWritten(m_component);
                    });
        }
        form->addRow(makeLabelWidget(), cb);
        return;
    }

    // ── Int → QSpinBox ────────────────────────────────────────────────────
    if (ct == daq::CoreType::ctInt) {
        auto *sb = new QSpinBox();
        sb->setButtonSymbols(QAbstractSpinBox::NoButtons);
        sb->setRange(INT_MIN, INT_MAX);
        try {
            auto minV = prop.getMinValue();
            if (minV.assigned()) sb->setMinimum(static_cast<int>(minV));
        } catch (...) {}
        try {
            auto maxV = prop.getMaxValue();
            if (maxV.assigned()) sb->setMaximum(static_cast<int>(maxV));
        } catch (...) {}
        try {
            sb->setValue(static_cast<int>(
                (int64_t)obj.getPropertyValue(propName.toStdString())));
        } catch (...) {}
        sb->setEnabled(!isReadOnly);
        // (disabled appearance is handled by the global stylesheet)

        sb->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(sb, &QSpinBox::customContextMenuRequested,
                this, [this, prop, obj, sb](const QPoint &pos) {
                    QPoint gpos = sb->mapToGlobal(pos);
                    QMenu menu;
                    addMetadataToMenu(&menu, prop, obj);
                    menu.exec(gpos);
                });

        if (!isReadOnly) {
            connect(sb, &QSpinBox::editingFinished,
                    this, [this, propName, obj, sb]() {
                        try {
                            obj.setPropertyValue(propName.toStdString(),
                                                 daq::Integer(sb->value()));
                        } catch (...) {}
                        Q_EMIT propertyWritten(m_component);
                    });
        }

        // Suggested values dropdown (also checks selectionValues for int props)
        QStringList suggestedValsInt;
        try {
            auto sv = prop.getSuggestedValues();
            if (sv.assigned()) {
                for (const auto &v : sv)
                    suggestedValsInt << QString::fromStdString(v.toString());
            }
        } catch (...) {}
        if (suggestedValsInt.isEmpty()) {
            try {
                auto sv = prop.getSelectionValues();
                if (sv.assigned()) {
                    auto lst = sv.template asPtr<daq::IList>();
                    for (daq::SizeT i = 0; i < lst.getCount(); ++i)
                        suggestedValsInt << QString::fromStdString(lst.getItemAt(i).toString());
                }
            } catch (...) {}
        }

        // Unit label for int property
        QString unitSymbolInt;
        try {
            auto unit = prop.getUnit();
            if (unit.assigned()) unitSymbolInt = QString::fromStdString(unit.getSymbol());
        } catch (...) {}
        if (unitSymbolInt.isEmpty()) unitSymbolInt = inheritedUnit;

        QWidget *rowWidgetInt;
        if ((!suggestedValsInt.isEmpty() && !isReadOnly) || !unitSymbolInt.isEmpty()) {
            rowWidgetInt = new QWidget();
            auto *hl = new QHBoxLayout(rowWidgetInt);
            hl->setContentsMargins(0, 0, 0, 0);
            hl->setSpacing(4);
            hl->addWidget(sb, 1);
            if (!unitSymbolInt.isEmpty()) {
                auto *unitLbl = new QLabel(unitSymbolInt, rowWidgetInt);
                unitLbl->setStyleSheet(QString("color: %1; font-size: 10px;").arg(Theme::axisLabel().name()));
                unitLbl->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Preferred);
                hl->addWidget(unitLbl);
            }
            if (!suggestedValsInt.isEmpty() && !isReadOnly) {
                auto *dropBtn = new QToolButton(rowWidgetInt);
                dropBtn->setText("▼");
                auto *menu = new QMenu(dropBtn);
                for (const QString &sv : suggestedValsInt) {
                    auto *act = menu->addAction(sv);
                    connect(act, &QAction::triggered, this, [this, propName, obj, sb, sv]() {
                        bool ok;
                        int ival = sv.toInt(&ok);
                        if (ok) {
                            sb->setValue(ival);
                            try {
                                obj.setPropertyValue(propName.toStdString(), daq::Integer(ival));
                            } catch (...) {}
                            Q_EMIT propertyWritten(m_component);
                        }
                    });
                }
                connect(dropBtn, &QToolButton::clicked, this, [menu, dropBtn]() {
                    menu->exec(dropBtn->mapToGlobal(QPoint(0, dropBtn->height())));
                });
                hl->addWidget(dropBtn);
            }
        } else {
            rowWidgetInt = sb;
        }

        form->addRow(makeLabelWidget(), rowWidgetInt);
        return;
    }

    // ── Float → SmartDoubleSpinBox + optional suggested values ────────────
    if (ct == daq::CoreType::ctFloat) {
        auto *sb = new SmartDoubleSpinBox();
        sb->setRange(-1e300, 1e300);
        try {
            auto minV = prop.getMinValue();
            if (minV.assigned()) sb->setMinimum((double)minV);
        } catch (...) {}
        try {
            auto maxV = prop.getMaxValue();
            if (maxV.assigned()) sb->setMaximum((double)maxV);
        } catch (...) {}
        // Unit (shown as external label, not suffix)
        QString unitSymbolFloat;
        try {
            auto unit = prop.getUnit();
            if (unit.assigned()) unitSymbolFloat = QString::fromStdString(unit.getSymbol());
        } catch (...) {}
        if (unitSymbolFloat.isEmpty()) unitSymbolFloat = inheritedUnit;
        try {
            sb->setValue((double)obj.getPropertyValue(propName.toStdString()));
        } catch (...) {}
        sb->setEnabled(!isReadOnly);
        // (disabled appearance is handled by the global stylesheet)

        sb->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(sb, &SmartDoubleSpinBox::customContextMenuRequested,
                this, [this, prop, obj, sb](const QPoint &pos) {
                    QPoint gpos = sb->mapToGlobal(pos);
                    QMenu menu;
                    addMetadataToMenu(&menu, prop, obj);
                    menu.exec(gpos);
                });

        // Suggested values dropdown (also checks selectionValues for float props)
        QStringList suggestedVals;
        try {
            auto sv = prop.getSuggestedValues();
            if (sv.assigned()) {
                for (const auto &v : sv)
                    suggestedVals << QString::fromStdString(v.toString());
            }
        } catch (...) {}
        if (suggestedVals.isEmpty()) {
            try {
                auto sv = prop.getSelectionValues();
                if (sv.assigned()) {
                    auto lst = sv.template asPtr<daq::IList>();
                    for (daq::SizeT i = 0; i < lst.getCount(); ++i)
                        suggestedVals << QString::fromStdString(lst.getItemAt(i).toString());
                }
            } catch (...) {}
        }

        QWidget *rowWidget;
        if ((!suggestedVals.isEmpty() && !isReadOnly) || !unitSymbolFloat.isEmpty()) {
            rowWidget = new QWidget();
            auto *hl = new QHBoxLayout(rowWidget);
            hl->setContentsMargins(0, 0, 0, 0);
            hl->setSpacing(4);
            hl->addWidget(sb, 1);
            if (!unitSymbolFloat.isEmpty()) {
                auto *unitLbl = new QLabel(unitSymbolFloat, rowWidget);
                unitLbl->setStyleSheet(QString("color: %1; font-size: 10px;").arg(Theme::axisLabel().name()));
                unitLbl->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Preferred);
                hl->addWidget(unitLbl);
            }
            if (!suggestedVals.isEmpty() && !isReadOnly) {
                auto *dropBtn = new QToolButton(rowWidget);
                dropBtn->setText("▼");
                auto *menu = new QMenu(dropBtn);
                for (const QString &sv : suggestedVals) {
                    auto *act = menu->addAction(sv);
                    connect(act, &QAction::triggered, this, [this, propName, obj, sb, sv]() {
                        bool ok;
                        double d = sv.toDouble(&ok);
                        if (ok) {
                            sb->setValue(d);
                            try {
                                obj.setPropertyValue(propName.toStdString(), daq::Floating(d));
                            } catch (...) {}
                            Q_EMIT propertyWritten(m_component);
                        }
                    });
                }
                connect(dropBtn, &QToolButton::clicked, this, [menu, dropBtn]() {
                    menu->exec(dropBtn->mapToGlobal(QPoint(0, dropBtn->height())));
                });
                hl->addWidget(dropBtn);
            }
        } else {
            rowWidget = sb;
        }

        if (!isReadOnly) {
            connect(sb, &SmartDoubleSpinBox::editingFinished,
                    this, [this, propName, obj, sb]() {
                        try {
                            obj.setPropertyValue(propName.toStdString(),
                                                 daq::Floating(sb->value()));
                        } catch (...) {}
                        Q_EMIT propertyWritten(m_component);
                    });
        }
        form->addRow(makeLabelWidget(), rowWidget);
        return;
    }

    // ── List → summary label + "Edit…" button → table dialog ───────────────
    if (ct == daq::CoreType::ctList) {
        auto *summaryLbl = new QLabel();
        summaryLbl->setStyleSheet(QString("color: %1; font-size: 9pt;").arg(Theme::axisLabel().name()));
        summaryLbl->setWordWrap(true);

        auto populateSummary = [](QLabel *lbl, const daq::PropertyObjectPtr &o,
                                  const QString &n) {
            try {
                auto lst = o.getPropertyValue(n.toStdString())
                            .asPtrOrNull<daq::IList>();
                if (lst.assigned() && lst.getCount() > 0) {
                    QStringList parts;
                    for (daq::SizeT i = 0; i < lst.getCount(); ++i)
                        parts << QString::fromStdString(lst.getItemAt(i).toString());
                    lbl->setText(QString("[%1]").arg(parts.join(", ")));
                } else {
                    lbl->setText("(empty)");
                }
            } catch (...) { lbl->setText("(error)"); }
        };
        populateSummary(summaryLbl, obj, propName);

        if (isReadOnly) {
            form->addRow(makeLabelWidget(), summaryLbl);
            return;
        }

        auto *editBtn = new QPushButton("Edit\u2026");
        editBtn->setStyleSheet(listEditBtnSS());
        editBtn->setFixedWidth(64);

        auto *rowWidget = new QWidget();
        auto *hl = new QHBoxLayout(rowWidget);
        hl->setContentsMargins(0, 0, 0, 0);
        hl->setSpacing(6);
        hl->addWidget(summaryLbl, 1);
        hl->addWidget(editBtn, 0);

        QPointer<QLabel> lPtr = summaryLbl;
        connect(editBtn, &QPushButton::clicked, this,
            [this, propName, obj, lPtr, populateSummary]() mutable {
                // Detect int vs float from existing list items
                bool anyInt = false;
                try {
                    auto lst = obj.getPropertyValue(propName.toStdString())
                                   .asPtrOrNull<daq::IList>();
                    if (lst.assigned())
                        for (daq::SizeT i = 0; i < lst.getCount(); ++i)
                            if (lst.getItemAt(i).getCoreType() == daq::CoreType::ctInt)
                                { anyInt = true; break; }
                } catch (...) {}

                auto *dlg = new QDialog(this);
                dlg->setWindowTitle(propName);
                dlg->setMinimumWidth(300);
                dlg->resize(300, 360);
                dlg->setStyleSheet(dlgSS());

                auto *vl = new QVBoxLayout(dlg);
                vl->setSpacing(6);
                vl->setContentsMargins(10, 10, 10, 10);

                auto *table = new QTableWidget(0, 1, dlg);
                table->setHorizontalHeaderLabels({"Value"});
                table->horizontalHeader()->setStretchLastSection(true);
                table->verticalHeader()->setDefaultSectionSize(24);
                table->setSelectionBehavior(QAbstractItemView::SelectRows);
                table->setSelectionMode(QAbstractItemView::SingleSelection);
                table->setEditTriggers(QAbstractItemView::DoubleClicked
                                     | QAbstractItemView::SelectedClicked
                                     | QAbstractItemView::AnyKeyPressed);

                // Populate table with current values
                try {
                    auto lst = obj.getPropertyValue(propName.toStdString())
                                   .asPtrOrNull<daq::IList>();
                    if (lst.assigned()) {
                        for (daq::SizeT i = 0; i < lst.getCount(); ++i) {
                            auto item = lst.getItemAt(i);
                            double d = 0.0;
                            try {
                                d = (item.getCoreType() == daq::CoreType::ctInt)
                                    ? static_cast<double>(static_cast<int64_t>(item))
                                    : static_cast<double>(item);
                            } catch (...) {}
                            int r = table->rowCount();
                            table->insertRow(r);
                            auto *ti = new QTableWidgetItem(QString::number(d, 'g', 12));
                            ti->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
                            table->setItem(r, 0, ti);
                        }
                    }
                } catch (...) {}

                vl->addWidget(table, 1);

                // Add / Remove buttons
                auto *btnRow2 = new QWidget(dlg);
                auto *bhl = new QHBoxLayout(btnRow2);
                bhl->setContentsMargins(0, 0, 0, 0);
                bhl->setSpacing(6);
                auto *addBtn2    = new QPushButton("Add",    btnRow2);
                auto *removeBtn2 = new QPushButton("Remove", btnRow2);
                addBtn2->setFixedWidth(70);
                removeBtn2->setFixedWidth(70);
                bhl->addWidget(addBtn2);
                bhl->addWidget(removeBtn2);
                bhl->addStretch();
                vl->addWidget(btnRow2);

                connect(addBtn2, &QPushButton::clicked, dlg, [table]() {
                    int r = table->rowCount();
                    table->insertRow(r);
                    auto *ti = new QTableWidgetItem("0");
                    ti->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
                    table->setItem(r, 0, ti);
                    table->setCurrentCell(r, 0);
                    table->editItem(ti);
                });
                connect(removeBtn2, &QPushButton::clicked, dlg, [table]() {
                    int r = table->currentRow();
                    if (r >= 0) table->removeRow(r);
                });

                auto *bb = new QDialogButtonBox(
                    QDialogButtonBox::Ok | QDialogButtonBox::Cancel, dlg);
                bb->button(QDialogButtonBox::Ok)->setObjectName("ok");
                vl->addWidget(bb);
                connect(bb, &QDialogButtonBox::accepted, dlg, &QDialog::accept);
                connect(bb, &QDialogButtonBox::rejected, dlg, &QDialog::reject);

                if (dlg->exec() == QDialog::Accepted) {
                    try {
                        auto newList = daq::List<daq::IBaseObject>();
                        for (int r = 0; r < table->rowCount(); ++r) {
                            auto *ti = table->item(r, 0);
                            if (!ti) continue;
                            bool ok2;
                            double d = ti->text().toDouble(&ok2);
                            if (!ok2) continue;
                            if (anyInt)
                                newList.pushBack(
                                    daq::Integer(static_cast<int64_t>(std::round(d))));
                            else
                                newList.pushBack(daq::Floating(d));
                        }
                        obj.setPropertyValue(propName.toStdString(), newList);
                        if (lPtr) populateSummary(lPtr.data(), obj, propName);
                        Q_EMIT propertyWritten(m_component);
                    } catch (const std::exception &ex) {
                        m_errorBar->setText(
                            QString("\u26A0 %1: %2")
                                .arg(propName, QString::fromUtf8(ex.what())));
                        m_errorBar->setVisible(true);
                        QTimer::singleShot(4000, m_errorBar, [this]() {
                            if (m_errorBar) m_errorBar->setVisible(false);
                        });
                    } catch (...) {
                        m_errorBar->setText(
                            QString("\u26A0 %1: write failed").arg(propName));
                        m_errorBar->setVisible(true);
                        QTimer::singleShot(4000, m_errorBar, [this]() {
                            if (m_errorBar) m_errorBar->setVisible(false);
                        });
                    }
                }
                dlg->deleteLater();
            });

        form->addRow(makeLabelWidget(), rowWidget);
        return;
    }

    // ── String / other → QLineEdit + optional suggested values ────────────
    {
        QString curVal;
        try {
            curVal = QString::fromStdString(
                obj.getPropertyValue(propName.toStdString()).toString());
        } catch (...) {}

        auto *le = new QLineEdit(curVal);
        le->setReadOnly(isReadOnly);
        // (disabled/read-only appearance handled by global stylesheet)

        le->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(le, &QLineEdit::customContextMenuRequested,
                this, [this, prop, obj, le](const QPoint &pos) {
                    QPoint gpos = le->mapToGlobal(pos);
                    QMenu menu;
                    addMetadataToMenu(&menu, prop, obj);
                    menu.exec(gpos);
                });

        // Unit label for string/other property
        QString unitSymbolStr;
        try {
            auto unit = prop.getUnit();
            if (unit.assigned()) unitSymbolStr = QString::fromStdString(unit.getSymbol());
        } catch (...) {}
        if (unitSymbolStr.isEmpty()) unitSymbolStr = inheritedUnit;

        QStringList suggestedVals;
        try {
            auto sv = prop.getSuggestedValues();
            if (sv.assigned())
                for (const auto &v : sv)
                    suggestedVals << QString::fromStdString(v.toString());
        } catch (...) {}

        QWidget *rowWidget;
        if ((!suggestedVals.isEmpty() && !isReadOnly) || !unitSymbolStr.isEmpty()) {
            rowWidget = new QWidget();
            auto *hl = new QHBoxLayout(rowWidget);
            hl->setContentsMargins(0, 0, 0, 0);
            hl->setSpacing(4);
            hl->addWidget(le, 1);
            if (!unitSymbolStr.isEmpty()) {
                auto *unitLbl = new QLabel(unitSymbolStr, rowWidget);
                unitLbl->setStyleSheet(QString("color: %1; font-size: 10px;").arg(Theme::axisLabel().name()));
                unitLbl->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Preferred);
                hl->addWidget(unitLbl);
            }
            if (!suggestedVals.isEmpty() && !isReadOnly) {
                auto *dropBtn = new QToolButton(rowWidget);
                dropBtn->setText("▼");
                auto *menu = new QMenu(dropBtn);
                for (const QString &sv : suggestedVals) {
                    auto *act = menu->addAction(sv);
                    connect(act, &QAction::triggered, this, [this, propName, obj, le, sv]() {
                        le->setText(sv);
                        try {
                            obj.setPropertyValue(propName.toStdString(),
                                                 daq::String(sv.toStdString()));
                        } catch (...) {}
                        Q_EMIT propertyWritten(m_component);
                    });
                }
                connect(dropBtn, &QToolButton::clicked, this, [menu, dropBtn]() {
                    menu->exec(dropBtn->mapToGlobal(QPoint(0, dropBtn->height())));
                });
                hl->addWidget(dropBtn);
            }
        } else {
            rowWidget = le;
        }

        if (!isReadOnly) {
            connect(le, &QLineEdit::editingFinished,
                    this, [this, propName, obj, le]() {
                        try {
                            obj.setPropertyValue(propName.toStdString(),
                                                 daq::String(le->text().toStdString()));
                        } catch (...) {}
                        Q_EMIT propertyWritten(m_component);
                    });
        }
        form->addRow(makeLabelWidget(), rowWidget);
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// SignalPreviewPanel
// ─────────────────────────────────────────────────────────────────────────────

SignalPreviewPanel::SignalPreviewPanel(QWidget *parent)
    : QWidget(parent)
{
    setAttribute(Qt::WA_OpaquePaintEvent);
    setMinimumWidth(200);

    m_layout = new QVBoxLayout(this);
    m_layout->setContentsMargins(0, 0, 0, 0);
    m_layout->setSpacing(0);

    // Column header — title label + optional remove (✕) button
    m_headerRow = new QWidget(this);
    m_headerRow->setAttribute(Qt::WA_StyledBackground, true);
    m_headerRow->setStyleSheet(previewHeaderSS());
    auto *hdrLayout = new QHBoxLayout(m_headerRow);
    hdrLayout->setContentsMargins(0, 0, 6, 0);
    hdrLayout->setSpacing(4);
    m_header = new QLabel("Preview", m_headerRow);
    m_header->setStyleSheet("background: transparent; border: none;");
    m_removeBtn = new QToolButton(m_headerRow);
    m_removeBtn->setText("\xe2\x9c\x95");  // ✕
    m_removeBtn->setToolTip("Remove this instance");
    m_removeBtn->setCursor(Qt::PointingHandCursor);
    m_removeBtn->setAutoRaise(true);
    m_removeBtn->setStyleSheet("QToolButton { color: #EEEEEE; background: transparent;"
                               " border: none; font-size: 11pt; }"
                               "QToolButton:hover { color: #FF6157; }");
    m_removeBtn->setVisible(false);
    connect(m_removeBtn, &QToolButton::clicked, this, &SignalPreviewPanel::removeRequested);
    hdrLayout->addWidget(m_header, 1);
    hdrLayout->addWidget(m_removeBtn, 0);
    m_layout->addWidget(m_headerRow);

    // Input-signal editor (top of column) — only shown for function blocks.
    m_inputPortsBox = new QWidget(this);
    m_inputPortsBox->setVisible(false);
    m_inputPortsLayout = new QVBoxLayout(m_inputPortsBox);
    m_inputPortsLayout->setContentsMargins(10, 8, 10, 8);
    m_inputPortsLayout->setSpacing(6);
    m_layout->addWidget(m_inputPortsBox, 0);

    // Placeholder
    m_placeholder = new QWidget(this);
    auto *phLayout = new QVBoxLayout(m_placeholder);
    phLayout->setAlignment(Qt::AlignCenter);
    auto *phLabel = new QLabel("\U0001F4C8\nSelect a component to preview signals",
                               m_placeholder);
    phLabel->setAlignment(Qt::AlignCenter);
    QFont f = phLabel->font(); f.setPointSize(13); phLabel->setFont(f);
    phLayout->addWidget(phLabel);
    m_layout->addWidget(m_placeholder);

    m_chartArea = new QWidget(this);
    m_chartArea->setVisible(false);
    auto *caLayout = new QVBoxLayout(m_chartArea);
    caLayout->setContentsMargins(0, 0, 0, 2);
    caLayout->setSpacing(2);
    m_layout->addWidget(m_chartArea, 0);  // no stretch — stays at natural height
    m_layout->addStretch(1);              // absorbs remaining space so m_chartArea doesn't expand

    m_renderTimer = new QTimer(this);
    m_renderTimer->setInterval(33);
    connect(m_renderTimer, &QTimer::timeout, this, &SignalPreviewPanel::onRenderTimer);
}

SignalPreviewPanel::~SignalPreviewPanel()
{
    stopAll();
}

void SignalPreviewPanel::applyThemeStyles()
{
    if (m_headerRow)
        m_headerRow->setStyleSheet(previewHeaderSS());
}

void SignalPreviewPanel::setTitle(const QString &title)
{
    if (m_header) m_header->setText(title);
}

void SignalPreviewPanel::setRemovable(bool removable)
{
    if (m_removeBtn) m_removeBtn->setVisible(removable);
}

void SignalPreviewPanel::changeEvent(QEvent *e)
{
    QWidget::changeEvent(e);
    if (e->type() == QEvent::StyleChange) {
        applyThemeStyles();
        update();  // repaint chart immediately with new colours
        if (m_currentComponent.assigned() && !m_pendingRebuild) {
            m_pendingRebuild = true;
            QTimer::singleShot(0, this, [this]() {
                m_pendingRebuild = false;
                if (m_currentComponent.assigned())
                    showComponent(m_currentComponent);
            });
        }
    }
}

void SignalPreviewPanel::stopAll()
{
    LOG("SignalPreviewPanel::stopAll slots=" << m_slots.size());
    m_renderTimer->stop();
    for (auto *slot : m_slots) {
        if (slot->reader) {
            slot->reader->stop();
            if (!slot->reader->wait(5000)) {
                // Thread didn't stop — terminate it to avoid use-after-free on delete
                LOG("SignalPreviewPanel::stopAll: reader wait timed out, terminating");
                slot->reader->terminate();
                slot->reader->wait(1000);
            }
            delete slot->reader;
            slot->reader = nullptr;
        }
        delete slot;
    }
    m_slots.clear();
    // Remove numeric labels
    while (QLayoutItem *item = m_chartArea->layout()->takeAt(0)) {
        if (item->widget()) delete item->widget();
        delete item;
    }
    // Clear the input-port editor rows
    if (m_inputPortsLayout) {
        m_updatingPorts = true;
        while (QLayoutItem *item = m_inputPortsLayout->takeAt(0)) {
            if (item->widget()) delete item->widget();
            delete item;
        }
        m_updatingPorts = false;
    }
    if (m_inputPortsBox) m_inputPortsBox->setVisible(false);
    m_placeholder->setVisible(true);
    m_chartArea->setVisible(false);
    update();
}

void SignalPreviewPanel::setAvailableSignals(const QVector<daq::SignalPtr> &signals)
{
    m_availableSignals = signals;
}

// One display segment for a component: its name, or local id, else empty.
static QString compSegment(const daq::ComponentPtr &c)
{
    if (!c.assigned()) return {};
    try { QString n = QString::fromStdString(c.getName()); if (!n.isEmpty()) return n; } catch (...) {}
    try { return QString::fromStdString(c.getLocalId()); } catch (...) {}
    return {};
}

// Readable, disambiguating label: walks up to two parents so signals that share a
// name across channels (e.g. every channel's "AI") stay distinguishable, e.g.
// "RefCh1 / AI". Independent of getGlobalId (which can be empty for some signals).
static QString inputSignalLabel(const daq::SignalPtr &sig)
{
    QStringList segs;
    try {
        daq::ComponentPtr c = sig;
        for (int depth = 0; c.assigned() && depth < 3; ++depth) {
            QString seg = compSegment(c);
            if (!seg.isEmpty()) segs.prepend(seg);
            // Stop once we reach a device — its name isn't useful disambiguation here.
            if (c.asPtrOrNull<daq::IDevice>().assigned()) break;
            try { c = c.getParent(); } catch (...) { break; }
        }
    } catch (...) {}
    if (segs.isEmpty()) return QStringLiteral("Signal");
    // Keep the last two segments (signal + its owner) for a compact, unique label.
    if (segs.size() > 2) segs = segs.mid(segs.size() - 2);
    return segs.join(" / ");
}

void SignalPreviewPanel::buildInputPortsSection(const daq::ComponentPtr &component)
{
    if (!m_inputPortsBox || !m_inputPortsLayout) return;
    m_inputPortsBox->setVisible(false);
    if (!component.assigned()) return;

    daq::FunctionBlockPtr fb;
    try { fb = component.asPtrOrNull<daq::IFunctionBlock>(); } catch (...) {}
    if (!fb.assigned()) return;

    daq::ListPtr<daq::IInputPort> ports;
    try { ports = fb.getInputPorts(); } catch (...) { return; }
    if (!ports.assigned() || ports.getCount() == 0) return;

    m_updatingPorts = true;

    for (const auto &port : ports) {
        QString portName;
        bool requiresSignal = false;
        daq::SignalPtr connectedSig;
        try { portName = QString::fromStdString(port.asPtr<daq::IComponent>().getName()); } catch (...) {}
        try { requiresSignal = (bool)port.getRequiresSignal(); } catch (...) {}
        try { connectedSig = port.getSignal(); } catch (...) {}
        auto *connectedIface = connectedSig.assigned()
                                   ? static_cast<daq::ISignal *>(connectedSig) : nullptr;

        auto *row = new QWidget(m_inputPortsBox);
        auto *rl = new QHBoxLayout(row);
        rl->setContentsMargins(0, 0, 0, 0);
        rl->setSpacing(8);

        auto *lbl = new QLabel(portName.isEmpty() ? QStringLiteral("Input") : portName, row);
        const bool unmet = requiresSignal && !connectedSig.assigned();
        lbl->setStyleSheet(QString("color: %1; font-size: 9pt; background: transparent;")
                               .arg(unmet ? Theme::errorFg().name() : Theme::axisLabel().name()));
        lbl->setMinimumWidth(90);
        if (requiresSignal) lbl->setToolTip("This port requires a connected signal");

        auto *combo = new ArrowComboBox(row);
        combo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        // Item data = index into m_availableSignals, or -1 for "not connected".
        combo->addItem(QStringLiteral("\xe2\x80\x94 (not connected)"), -1);
        int selectIdx = 0;
        bool matchedConnected = false;
        for (int i = 0; i < m_availableSignals.size(); ++i) {
            const auto &sig = m_availableSignals[i];
            const QString label = inputSignalLabel(sig);
            combo->addItem(label, i);
            QString gid; try { gid = QString::fromStdString(sig.getGlobalId()); } catch (...) {}
            combo->setItemData(combo->count() - 1, gid.isEmpty() ? label : gid, Qt::ToolTipRole);
            if (connectedIface && static_cast<daq::ISignal *>(sig) == connectedIface) {
                selectIdx = combo->count() - 1;
                matchedConnected = true;
            }
        }
        // Connected to a signal that isn't in the available list — show it so the
        // combo reflects the real state instead of reading "not connected".
        if (connectedSig.assigned() && !matchedConnected) {
            combo->addItem(inputSignalLabel(connectedSig) + QStringLiteral("  (current)"), -1);
            selectIdx = combo->count() - 1;
        }
        combo->setCurrentIndex(selectIdx);

        const daq::InputPortPtr capturedPort = port;
        connect(combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
                [this, capturedPort, combo](int) {
                    if (m_updatingPorts) return;
                    connectInputPort(capturedPort, combo->currentData().toInt());
                });

        rl->addWidget(lbl);
        rl->addWidget(combo, 1);
        m_inputPortsLayout->addWidget(row);
    }

    m_updatingPorts = false;
    m_inputPortsBox->setVisible(true);
}

void SignalPreviewPanel::connectInputPort(const daq::InputPortPtr &port, int signalIndex)
{
    if (!port.assigned()) return;
    try {
        if (signalIndex < 0 || signalIndex >= m_availableSignals.size()) {
            port.disconnect();
        } else {
            port.connect(m_availableSignals[signalIndex]);
        }
        emit inputPortConnectionChanged();
    } catch (const std::exception &e) {
        QMessageBox::warning(this, "Connect signal",
                             QString("Could not connect signal:\n%1")
                                 .arg(QString::fromStdString(e.what())));
        emit inputPortConnectionChanged();  // rebuild to reflect the real state
    } catch (...) {
        QMessageBox::warning(this, "Connect signal", "Could not connect signal (unknown error).");
        emit inputPortConnectionChanged();
    }
}

double SignalPreviewPanel::estimateSampleRate(const daq::SignalPtr &sig)
{
    try {
        auto domSig = sig.getDomainSignal();
        if (!domSig.assigned()) return 0.0;
        auto desc = domSig.getDescriptor();
        if (!desc.assigned()) return 0.0;
        auto rule = desc.getRule();
        if (!rule.assigned()) return 0.0;
        auto params = rule.getParameters();
        if (!params.assigned()) return 0.0;
        // Linear rule has "delta" key
        auto deltaObj = params.get("delta");
        if (!deltaObj.assigned()) return 0.0;
        double delta = (double)deltaObj;
        if (delta <= 0.0) return 0.0;
        auto tickRes = desc.getTickResolution();
        double tickToSec = 1e-9;
        if (tickRes.assigned()) {
            int64_t num = tickRes.getNumerator();
            int64_t den = tickRes.getDenominator();
            if (num > 0 && den > 0)
                tickToSec = static_cast<double>(num) / static_cast<double>(den);
        }
        return 1.0 / (delta * tickToSec);
    } catch (...) {
        return 0.0;
    }
}

void SignalPreviewPanel::collectSignals(const daq::ComponentPtr &component,
                                        QVector<daq::SignalPtr> &out)
{
    // If it is itself a signal
    try {
        auto sig = component.template asPtr<daq::ISignal>();
        if (sig.assigned()) { out.append(sig); return; }
    } catch (...) {}

    // Channels
    try {
        daq::DevicePtr dev = component.template asPtr<daq::IDevice>();
        if (dev.assigned()) {
            auto channels = dev.getChannels(daq::search::Recursive(daq::search::Any()));
            for (const auto &ch : channels) {
                try {
                    auto sigs = ch.getSignals(daq::search::Recursive(daq::search::Any()));
                    for (const auto &s : sigs) {
                        try { if (!s.getDomainSignal().assigned()) continue; }
                        catch (...) { continue; }
                        out.append(s);
                    }
                } catch (...) {}
            }
            return;
        }
    } catch (...) {}

    // Channel itself
    try {
        daq::ChannelPtr ch = component.template asPtr<daq::IChannel>();
        if (ch.assigned()) {
            // Use recursive+any so sub-signals (e.g. SensorStatus) are also collected
            auto sigs = ch.getSignals(daq::search::Recursive(daq::search::Any()));
            for (const auto &s : sigs) {
                try { if (!s.getDomainSignal().assigned()) continue; }
                catch (...) { continue; }
                out.append(s);
            }
            return;
        }
    } catch (...) {}

    // Function block output signals
    try {
        daq::FunctionBlockPtr fb = component.template asPtr<daq::IFunctionBlock>();
        if (fb.assigned()) {
            auto sigs = fb.getSignals();
            for (const auto &s : sigs) {
                out.append(s);
            }
            return;
        }
    } catch (...) {}
}

void SignalPreviewPanel::showComponent(const daq::ComponentPtr &component)
{
    LOG("SignalPreviewPanel::showComponent assigned=" << component.assigned());
    stopAll();
    m_currentComponent = component;
    m_inactive = !componentIsActive(component);
    if (!component.assigned()) return;

    // Function-block input-signal editor at the top of the column.
    buildInputPortsSection(component);

    QVector<daq::SignalPtr> allSignals;
    collectSignals(component, allSignals);

    if (allSignals.isEmpty()) {
        m_placeholder->setVisible(true);
        m_chartArea->setVisible(false);
        return;
    }

    // Categorise by (visible, rate).
    // Hidden hi-rate (e.g. "Electrical value") is only shown when there is no
    // visible hi-rate signal on the same channel — it carries the same data.
    QVector<daq::SignalPtr> visHiRate, visLoRate, hidHiRate;
    for (const auto &sig : allSignals) {
        bool visible = true;
        try { visible = (bool)sig.getVisible(); } catch (...) {}
        double sr = estimateSampleRate(sig);
        std::string sn; try { sn = sig.getName().toStdString(); } catch (...) {}
        if (visible && sr >= 20.0)        visHiRate.append(sig);
        else if (visible && sr < 20.0)    visLoRate.append(sig);
        else if (!visible && sr >= 20.0)  hidHiRate.append(sig);
        // hidden low-rate: skip
    }

    // High-rate signals to display: prefer visible; fall back to hidden
    const QVector<daq::SignalPtr> &hiToShow = visHiRate.isEmpty() ? hidHiRate : visHiRate;

    if (hiToShow.isEmpty() && visLoRate.isEmpty()) {
        m_placeholder->setVisible(true);
        m_chartArea->setVisible(false);
        return;
    }

    m_placeholder->setVisible(false);

    // Create slots — hi-rate first (chart), then lo-rate (value rows)
    auto makeSlot = [&](const daq::SignalPtr &sig) {
        auto *slot = new SignalSlot();
        slot->signal = sig;
        double sr = estimateSampleRate(sig);
        slot->isHighRate = (sr >= 20.0);

        if (!slot->isHighRate) {
            // Name/value row in m_chartArea
            QString sigName;
            try { sigName = QString::fromStdString(sig.getName()); } catch (...) {}
            // Strip path prefix (e.g. "Sound/SensorStatus" → "SensorStatus")
            int slash = sigName.lastIndexOf('/');
            if (slash >= 0) sigName = sigName.mid(slash + 1);

            QString unitStr;
            try {
                auto unit = sig.getDescriptor().getUnit();
                if (unit.assigned()) {
                    auto sym = unit.getSymbol();
                    if (sym.assigned() && sym.getLength() > 0)
                        unitStr = QString::fromStdString(sym.toStdString());
                }
            } catch (...) {}

            auto *container = new QWidget(m_chartArea);
            container->setStyleSheet(
                QString("background: %1; border-radius: 4px;").arg(Theme::rowAltBg().name()));
            auto *hl = new QHBoxLayout(container);
            hl->setContentsMargins(8, 4, 8, 4);
            auto *nameLabel = new QLabel(sigName, container);
            nameLabel->setStyleSheet(
                QString("color: %1; font-size: 9pt;").arg(Theme::axisLabel().name()));
            slot->numLabel = new QLabel("\xe2\x80\x94", container);  // em-dash
            slot->numLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
            slot->numLabel->setStyleSheet(
                QString("color: %1; font-size: 20pt; font-weight: bold;").arg(Theme::accentColor().name()));
            hl->addWidget(nameLabel);
            hl->addStretch();
            hl->addWidget(slot->numLabel);
            if (!unitStr.isEmpty()) {
                auto *unitLabel = new QLabel(unitStr, container);
                unitLabel->setStyleSheet(
                    QString("color: %1; font-size: 9pt; margin-left: 4px;").arg(Theme::subtleText().name()));
                unitLabel->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
                hl->addWidget(unitLabel);
            }
            m_chartArea->layout()->addWidget(container);
        }

        slot->reader = new ReaderThread(sig.getObject(), this);
        if (!m_inactive)
            slot->reader->start();
        m_slots.append(slot);
    };

    for (const auto &sig : hiToShow)  makeSlot(sig);
    for (const auto &sig : visLoRate) makeSlot(sig);

    // Low-rate rows live in m_chartArea (top); charts paint below them via paintEvent
    m_chartArea->setVisible(!visLoRate.isEmpty());

    // Short delay to let data accumulate before first render
    if (!m_inactive) {
        QTimer::singleShot(150, this, [this]() {
            m_renderTimer->start();
            update();
        });
    } else {
        update();
    }
}

void SignalPreviewPanel::refreshRanges()
{
    // Re-read val_range / AC coupling info — for now just mark y dirty
    for (auto *slot : m_slots)
        slot->yDirty = true;
}

void SignalPreviewPanel::notifyActiveChanged(const daq::ComponentPtr &component, bool active)
{
    if (!m_currentComponent.assigned() || !component.assigned()) return;
    if (static_cast<daq::IComponent *>(m_currentComponent) !=
        static_cast<daq::IComponent *>(component))
        return;

    if (active == !m_inactive) return; // no change

    if (active) {
        // Restart fully — re-enters showComponent which stops old readers and creates new ones
        showComponent(m_currentComponent);
    } else {
        // Stop readers; keep slots so axes are still visible
        m_renderTimer->stop();
        for (auto *slot : m_slots) {
            if (slot->reader) {
                slot->reader->stop();
                slot->reader->wait(3000);
                delete slot->reader;
                slot->reader = nullptr;
            }
        }
        m_inactive = true;
        update();
    }
}

void SignalPreviewPanel::onRenderTimer()
{
    bool hasHighRate = false;
    for (auto *slot : m_slots) {
        if (!slot->reader) continue;
        auto newSamples = slot->reader->drainSamples();

        if (!slot->isHighRate) {
            // Numeric mode — just show latest value
            if (!newSamples.isEmpty()) {
                double v = newSamples.last().value;
                if (slot->numLabel)
                    slot->numLabel->setText(QString::number(v, 'g', 6));
            }
            continue;
        }

        hasHighRate = true;
        if (!newSamples.isEmpty()) {
            for (const auto &sp : newSamples) {
                if (sp.value < slot->yMin) slot->yMin = sp.value;
                if (sp.value > slot->yMax) slot->yMax = sp.value;
            }
            slot->window.append(newSamples);
        }

        const int total = slot->window.size();
        if (total == 0) continue;

        double tCutoff = slot->window.last().time - HISTORY_SECS;
        int lo = slot->windowHead, hi = total;
        while (lo < hi) {
            int mid = (lo + hi) / 2;
            if (slot->window[mid].time < tCutoff) lo = mid + 1;
            else hi = mid;
        }
        if (lo > slot->windowHead) {
            if (!slot->yDirty) {
                for (int i = slot->windowHead; i < lo; ++i) {
                    double v = slot->window[i].value;
                    if (v <= slot->yMin || v >= slot->yMax) { slot->yDirty = true; break; }
                }
            }
            slot->windowHead = lo;
        }
        if (slot->windowHead > slot->window.size() / 2) {
            slot->window.remove(0, slot->windowHead);
            slot->windowHead = 0;
        }
    }

    if (hasHighRate)
        update();
}

void SignalPreviewPanel::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);

    QRectF widgetRect = rect();
    // Fill only the area below the header (header paints itself via Qt) and below
    // the input-ports editor when it is shown.
    int headerBottom = m_headerRow->geometry().bottom();
    if (m_inputPortsBox && m_inputPortsBox->isVisible())
        headerBottom = qMax(headerBottom, m_inputPortsBox->geometry().bottom());
    QRectF contentRect(widgetRect.left(), headerBottom + 1,
                       widgetRect.width(), widgetRect.height() - headerBottom - 1);
    p.fillRect(contentRect, Theme::containerBg());

    // Collect high-rate slots
    QVector<SignalSlot *> highRateSlots;
    for (auto *slot : m_slots)
        if (slot->isHighRate) highRateSlots.append(slot);

    if (highRateSlots.isEmpty()) return;

    // Chart area starts below the header and (if visible) the low-rate rows.
    // m_chartArea bottom already sits below both the header and value rows.
    QRectF chartRect = widgetRect;
    {
        // Use whichever of the layout widgets sits lower
        int topBound = m_headerRow->geometry().bottom();
        if (m_inputPortsBox && m_inputPortsBox->isVisible())
            topBound = qMax(topBound, m_inputPortsBox->geometry().bottom());
        if (m_chartArea->isVisible())
            topBound = qMax(topBound, m_chartArea->geometry().bottom());
        chartRect.setTop(topBound + 1);
        if (chartRect.height() < 40) return;
    }

    const int n = highRateSlots.size();
    const int PAD_TOP = 8, PAD_BOT = 8;
    double totalH = chartRect.height() - PAD_TOP - PAD_BOT;
    if (totalH <= 0) return;
    double slotH = totalH / n;

    for (int i = 0; i < n; ++i) {
        auto *slot = highRateSlots[i];
        QString sigName;
        try { sigName = QString::fromStdString(slot->signal.getName()); } catch (...) {}
        QRectF slotRect(chartRect.left(), chartRect.top() + PAD_TOP + i * slotH,
                        chartRect.width(), slotH);
        paintChart(p, slotRect, *slot, sigName);
    }

    // "INACTIVE" overlay — drawn after charts so it sits on top
    if (m_inactive) {
        p.fillRect(chartRect, QColor(0, 0, 0, 140));
        p.setPen(QColor(200, 200, 200, 200));
        p.setFont(QFont("Segoe UI", 36, QFont::Bold));
        p.drawText(chartRect, Qt::AlignCenter, "INACTIVE");
    }
}

void SignalPreviewPanel::paintChart(QPainter &p, const QRectF &slotRect,
                                    SignalSlot &slot, const QString &label)
{
    const int PAD_L = 56, PAD_R = 12, PAD_T = 18, PAD_B = 28;
    QRectF plotRect(slotRect.left() + PAD_L, slotRect.top() + PAD_T,
                    slotRect.width() - PAD_L - PAD_R,
                    slotRect.height() - PAD_T - PAD_B);
    if (plotRect.width() < 10 || plotRect.height() < 10) return;

    p.fillRect(slotRect, Theme::containerBg());
    p.fillRect(plotRect, Theme::plotArea());
    p.setPen(QPen(Theme::plotBorder(), 1));
    p.drawRect(plotRect);

    // Signal label
    p.setPen(Theme::axisLabel());
    p.setFont(QFont("Segoe UI", 8));
    p.drawText(QRectF(plotRect.left(), slotRect.top(), plotRect.width(), PAD_T - 2),
               Qt::AlignLeft | Qt::AlignVCenter, label);

    const int wHead = slot.windowHead;
    const int wSize = slot.window.size();
    const bool hasData = (wHead < wSize);

    // Y range — use live data when available; fall back to ±1 placeholder axes
    double yMin = -1.0, yMax = 1.0;
    if (hasData) {
        if (slot.yDirty) {
            slot.yMin = slot.window[wHead].value;
            slot.yMax = slot.window[wHead].value;
            for (int i = wHead + 1; i < wSize; ++i) {
                double v = slot.window[i].value;
                if (v < slot.yMin) slot.yMin = v;
                if (v > slot.yMax) slot.yMax = v;
            }
            slot.yDirty = false;
        }
        double absMax = std::max(std::abs(slot.yMin), std::abs(slot.yMax));
        double fsRange = (slot.yMax - slot.yMin);
        double yFloor = std::max(fsRange * Y_FLOOR_FRAC, 1e-10);
        if (absMax < 1e-10) { yMin = -0.1; yMax = 0.1; }
        else {
            absMax = std::max(absMax * (1.0 + Y_MARGIN), absMax + yFloor);
            yMin = -absMax; yMax = absMax;
        }
    }

    // Grid lines — major (always drawn so axes are visible even when inactive)
    p.setPen(QPen(Theme::gridMajor(), 1));
    for (int gi = 0; gi <= 4; ++gi) {
        double frac = gi / 4.0;
        double y = plotRect.bottom() - frac * plotRect.height();
        p.drawLine(QPointF(plotRect.left(), y), QPointF(plotRect.right(), y));
    }
    p.setPen(QPen(Theme::gridMinor(), 1));
    for (int gi = 1; gi < 8; ++gi) {
        if (gi % 2 == 0) continue;
        double frac = gi / 8.0;
        double y = plotRect.bottom() - frac * plotRect.height();
        p.drawLine(QPointF(plotRect.left(), y), QPointF(plotRect.right(), y));
    }

    // Y axis labels (always drawn)
    p.setPen(Theme::subtleText());
    p.setFont(QFont("Segoe UI", 7));
    for (int gi = 0; gi <= 4; ++gi) {
        double frac = gi / 4.0;
        double yVal = yMin + frac * (yMax - yMin);
        double y = plotRect.bottom() - frac * plotRect.height();
        p.drawText(QRectF(slotRect.left(), y - 8, PAD_L - 4, 16),
                   Qt::AlignRight | Qt::AlignVCenter,
                   QString::number(yVal, 'g', 4));
    }

    // X axis labels (always drawn)
    p.setPen(Theme::subtleText());
    p.setFont(QFont("Segoe UI", 7));
    p.drawText(QRectF(plotRect.left(), plotRect.bottom() + 4, plotRect.width(), PAD_B - 4),
               Qt::AlignLeft | Qt::AlignVCenter, "-0.5s");
    p.drawText(QRectF(plotRect.left(), plotRect.bottom() + 4, plotRect.width(), PAD_B - 4),
               Qt::AlignRight | Qt::AlignVCenter, "0s");

    if (!hasData) return;

    // Signal line — min-max decimation (same as Live View)
    const int n = wSize - wHead;
    if (n < 2) return;

    double tMax = slot.window[wSize - 1].time;
    double tMin = tMax - HISTORY_SECS;

    auto toX = [&](double t) {
        return plotRect.left() + (t - tMin) / HISTORY_SECS * plotRect.width();
    };
    auto toY = [&](double v) {
        return plotRect.bottom() - (v - yMin) / (yMax - yMin) * plotRect.height();
    };

    const int pixelWidth = static_cast<int>(plotRect.width());
    const int maxPoints  = std::max(2, pixelWidth * 2);

    p.setClipRect(plotRect);
    p.setRenderHint(QPainter::Antialiasing, false);
    p.setPen(QPen(Theme::accentColor(), 1));

    if (n <= maxPoints) {
        QPolygonF poly;
        poly.reserve(n);
        for (int i = wHead; i < wSize; ++i)
            poly.append(QPointF(toX(slot.window[i].time), toY(slot.window[i].value)));
        p.drawPolyline(poly);
    } else {
        QVector<QLineF> lines;
        lines.reserve(pixelWidth);
        for (int col = 0; col < pixelWidth; ++col) {
            int iStart = wHead + (col * n) / pixelWidth;
            int iEnd   = wHead + ((col + 1) * n) / pixelWidth;
            if (iEnd > wSize) iEnd = wSize;
            if (iStart >= iEnd) continue;
            double vMin = slot.window[iStart].value;
            double vMax = slot.window[iStart].value;
            for (int k = iStart + 1; k < iEnd; ++k) {
                double v = slot.window[k].value;
                if (v < vMin) vMin = v;
                if (v > vMax) vMax = v;
            }
            double cx = plotRect.left() + col + 0.5;
            double y0 = toY(vMax);
            double y1 = toY(vMin);
            if (y1 < y0 + 1.0) y1 = y0 + 1.0;
            lines.append(QLineF(cx, y0, cx, y1));
        }
        p.drawLines(lines);
    }

    p.setRenderHint(QPainter::Antialiasing, true);
    p.setClipping(false);
}
