#pragma once

#include <QWidget>
#include <QSplitter>
#include <QTreeWidget>
#include "LivePlotsWidget.h"
#include "DevicesTab.h"

class LiveViewTab : public QWidget
{
    Q_OBJECT

public:
    explicit LiveViewTab(QWidget *parent = nullptr);

    void setDevicesTab(DevicesTab *devicesTab);
    void onTabActivated();

private Q_SLOTS:
    void onChannelSelected(QTreeWidgetItem *item, int column);
    void onDevicesChanged();
    void onExternalSelectionChanged(const QString &name);

private:
    void rebuildChannelTree();
    void restoreChannelSelection();

    QSplitter         *m_splitter;
    QTreeWidget       *m_channelTree;
    LivePlotsWidget   *m_plotWidget;

    DevicesTab        *m_devicesTab = nullptr;
    bool               m_blockExternalSync = false;
};
