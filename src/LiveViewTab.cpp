#include "LiveViewTab.h"
#include "Theme.h"
#include <QHBoxLayout>
#include <QFont>
#include <functional>
#include <opendaq/opendaq.h>
#include <opendaq/search_filter_factory.h>

// Role used to store ISignal* pointer in the tree item
static const int SIGNAL_ROLE = Qt::UserRole + 100;

LiveViewTab::LiveViewTab(QWidget *parent)
    : QWidget(parent)
{
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    m_splitter = new QSplitter(Qt::Horizontal, this);

    // Channel tree
    m_channelTree = new QTreeWidget(this);
    m_channelTree->setHeaderLabel("Channels");
    m_channelTree->setMinimumWidth(200);
    m_channelTree->setFont(QFont("Segoe UI", 10));

    // Plot widget
    m_plotWidget = new LivePlotsWidget(this);

    m_splitter->addWidget(m_channelTree);
    m_splitter->addWidget(m_plotWidget);
    m_splitter->setSizes({280, 840});
    m_splitter->setStretchFactor(0, 0);
    m_splitter->setStretchFactor(1, 3);

    layout->addWidget(m_splitter);

    connect(m_channelTree, &QTreeWidget::itemClicked,
            this, &LiveViewTab::onChannelSelected);
}

void LiveViewTab::setDevicesTab(DevicesTab *devicesTab)
{
    m_devicesTab = devicesTab;
    connect(devicesTab, &DevicesTab::devicesChanged,
            this, &LiveViewTab::onDevicesChanged);
    connect(devicesTab, &DevicesTab::selectionChanged,
            this, &LiveViewTab::onExternalSelectionChanged,
            Qt::UniqueConnection);
}

void LiveViewTab::onTabActivated()
{
    rebuildChannelTree();
}

void LiveViewTab::onDevicesChanged()
{
    rebuildChannelTree();
}

void LiveViewTab::rebuildChannelTree()
{
    if (!m_devicesTab) return;

    m_channelTree->clear();
    m_plotWidget->stopReading();
    m_plotWidget->showPlaceholder(true);

    auto connected = m_devicesTab->connectedDevices();
    for (const auto &pair : connected) {
        daq::DevicePtr dev = pair.second;
        if (!dev.assigned()) continue;

        // Device node — use model name if getName() returns a pseudo-device internal name
        auto *devItem = new QTreeWidgetItem(m_channelTree);
        QString devName;
        try {
            devName = QString::fromStdString(dev.getInfo().getName());
            if (devName.contains("PseudoDevice", Qt::CaseInsensitive) ||
                devName.contains("NativeStreaming", Qt::CaseInsensitive))
            {
                // Try model / description instead
                QString model = QString::fromStdString(dev.getInfo().getModel());
                if (!model.isEmpty()) devName = model;
                else devName = pair.first;  // fall back to connection string
            }
        } catch (...) {
            devName = pair.first;
        }
        devItem->setText(0, QString("\U0001F4BB  %1").arg(devName));
        QFont boldFont = devItem->font(0);
        boldFont.setBold(true);
        devItem->setFont(0, boldFont);
        devItem->setForeground(0, Theme::deviceItemFg());
        devItem->setData(0, Qt::UserRole, QVariant::fromValue<void*>(nullptr));

        // Try channels first (OPC-UA / config connection); fall back to signals
        // (native streaming pseudo-device has signals but no channels)
        bool addedAny = false;
        try {
            auto channels = dev.getChannelsRecursive();
            for (const auto &ch : channels) {
                QString chName = QString::fromStdString(ch.getName());
                auto *chItem = new QTreeWidgetItem(devItem);
                chItem->setText(0, QString("\U0001F4F6  %1").arg(chName));
                daq::ISignal* sigPtr = nullptr;
                try {
                    auto sigs = ch.getSignals();
                    if (sigs.getCount() > 0) {
                        daq::SignalPtr sig = sigs[0];
                        sigPtr = sig.addRefAndReturn();
                    }
                } catch (...) {}
                chItem->setData(0, SIGNAL_ROLE, QVariant::fromValue<void*>(
                    static_cast<void*>(sigPtr)));
                addedAny = true;
            }
        } catch (...) {}

        if (!addedAny) {
            // Native streaming pseudo-device: iterate signals directly
            try {
                auto sigs = dev.getSignals(daq::search::Recursive(daq::search::Visible()));
                for (const auto &sig : sigs) {
                    // Skip domain signals (no data value)
                    try { if (!sig.getDescriptor().assigned()) continue; } catch (...) {}
                    QString sigName = QString::fromStdString(sig.getName());
                    auto *sigItem = new QTreeWidgetItem(devItem);
                    sigItem->setText(0, QString("\U0001F4F6  %1").arg(sigName));
                    daq::ISignal* sigPtr = sig.addRefAndReturn();
                    sigItem->setData(0, SIGNAL_ROLE, QVariant::fromValue<void*>(
                        static_cast<void*>(sigPtr)));
                }
            } catch (...) {}
        }

        // Function block output signals (incl. nested function blocks) — each
        // function block appears as a node with its output signals as children.
        std::function<void(QTreeWidgetItem *, const daq::FunctionBlockPtr &)> addFbSignals =
            [&](QTreeWidgetItem *parent, const daq::FunctionBlockPtr &fb) {
                QString fbName;
                try { fbName = QString::fromStdString(fb.getName()); } catch (...) { fbName = "FunctionBlock"; }
                auto *fbItem = new QTreeWidgetItem(parent);
                fbItem->setText(0, QString("\xE2\x9A\x99  %1").arg(fbName));  // ⚙
                fbItem->setForeground(0, Theme::folderItemFg());
                fbItem->setData(0, Qt::UserRole, QVariant::fromValue<void *>(nullptr));

                try {
                    for (const auto &sig : fb.getSignals()) {
                        QString sigName;
                        try { sigName = QString::fromStdString(sig.getName()); } catch (...) { sigName = "Signal"; }
                        auto *sigItem = new QTreeWidgetItem(fbItem);
                        sigItem->setText(0, QString("\U0001F4F6  %1").arg(sigName));
                        sigItem->setData(0, SIGNAL_ROLE, QVariant::fromValue<void *>(
                            static_cast<void *>(sig.addRefAndReturn())));
                    }
                } catch (...) {}

                try {
                    for (const auto &nested : fb.getFunctionBlocks())
                        addFbSignals(fbItem, nested);
                } catch (...) {}

                if (fbItem->childCount() == 0)   // no signals and no nested FBs
                    delete fbItem;
                else
                    fbItem->setExpanded(true);
            };
        try {
            for (const auto &fb : dev.getFunctionBlocks())
                addFbSignals(devItem, fb);
        } catch (...) {}

        devItem->setExpanded(true);
    }

    // Restore last-selected channel
    restoreChannelSelection();
}

void LiveViewTab::onChannelSelected(QTreeWidgetItem *item, int /*column*/)
{
    void* raw = item->data(0, SIGNAL_ROLE).value<void*>();
    if (!raw) return;

    auto *sig = static_cast<daq::ISignal*>(raw);
    m_plotWidget->startReading(sig);

    // Save selection for cross-tab sync + persistence
    if (!m_blockExternalSync && m_devicesTab) {
        QString text = item->text(0);
        int idx = text.indexOf("  ");
        QString name = (idx >= 0) ? text.mid(idx + 2) : text;
        m_devicesTab->setLastSelectedName(name);
    }
}

void LiveViewTab::restoreChannelSelection()
{
    if (!m_devicesTab) return;
    QString name = m_devicesTab->lastSelectedName();
    if (name.isEmpty()) return;
    for (int i = 0; i < m_channelTree->topLevelItemCount(); ++i) {
        auto *top = m_channelTree->topLevelItem(i);
        for (int j = 0; j < top->childCount(); ++j) {
            auto *child = top->child(j);
            QString text = child->text(0);
            int idx = text.indexOf("  ");
            QString bareName = (idx >= 0) ? text.mid(idx + 2) : text;
            if (bareName == name) {
                m_blockExternalSync = true;
                m_channelTree->setCurrentItem(child);
                onChannelSelected(child, 0);
                m_blockExternalSync = false;
                return;
            }
        }
    }
}

void LiveViewTab::onExternalSelectionChanged(const QString &name)
{
    if (m_blockExternalSync || name.isEmpty()) return;
    for (int i = 0; i < m_channelTree->topLevelItemCount(); ++i) {
        auto *top = m_channelTree->topLevelItem(i);
        for (int j = 0; j < top->childCount(); ++j) {
            auto *child = top->child(j);
            QString text = child->text(0);
            int idx = text.indexOf("  ");
            QString bareName = (idx >= 0) ? text.mid(idx + 2) : text;
            if (bareName == name) {
                m_blockExternalSync = true;
                m_channelTree->setCurrentItem(child);
                onChannelSelected(child, 0);
                m_blockExternalSync = false;
                return;
            }
        }
    }
}
