#include "DevicesTab.h"
#include "Theme.h"
#include "Log.h"
#include "StartupTrace.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QListWidgetItem>
#include <QLabel>
#include <QFont>
#include <QApplication>
#include <QMessageBox>
#include <QDialog>
#include <QTextEdit>
#include <QDialogButtonBox>
#include <QVBoxLayout>
#include <opendaq/opendaq.h>

static void showCopyableError(QWidget *parent, const QString &title, const QString &text)
{
    QDialog dlg(parent);
    dlg.setWindowTitle(title);
    dlg.resize(540, 240);
    auto *layout = new QVBoxLayout(&dlg);
    auto *edit   = new QTextEdit(&dlg);
    edit->setReadOnly(true);
    edit->setPlainText(text);
    edit->setFont(QFont("Consolas", 9));
    auto *btns = new QDialogButtonBox(QDialogButtonBox::Ok, &dlg);
    QObject::connect(btns, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    layout->addWidget(edit);
    layout->addWidget(btns);
    dlg.exec();
}
#include <coretypes/bb_exception.h>
#include <opendaq/client_type.h>

// Unicode symbols used as icon proxies (no qtawesome in C++)
static const QString ICON_DISCONNECTED = "\u26AB"; // grey medium circle
static const QString ICON_CONNECTED    = "\u2705"; // orange check (approximated)

DevicesTab::DevicesTab(QWidget *parent)
    : QWidget(parent)
    , m_settings("OpenDAQ", "openDAQExplorer")
{
    LOG("DevicesTab: creating openDAQ instance");
    try {
        m_instance = daq::Instance();
        LOG("DevicesTab: openDAQ instance created OK");
    } catch (const std::exception &ex) {
        LOG("DevicesTab: EXCEPTION creating instance: " << ex.what());
        throw;
    } catch (...) {
        LOG("DevicesTab: UNKNOWN EXCEPTION creating instance");
        throw;
    }

    // ── Diagnostic: dump createDefaultAddDeviceConfig() structure once ──
    try {
        LOG("=== createDefaultAddDeviceConfig() dump ===");
        auto cfg = m_instance.createDefaultAddDeviceConfig();
        std::function<void(const daq::PropertyObjectPtr&, int)> dumpObj;
        dumpObj = [&](const daq::PropertyObjectPtr& obj, int depth) {
            if (!obj.assigned() || depth > 5) return;
            try {
                auto props = obj.getAllProperties();
                for (const auto &p : props) {
                    std::string nm;
                    try { nm = p.getName().toStdString(); } catch (...) { continue; }
                    daq::CoreType ct = daq::CoreType::ctUndefined;
                    try { ct = p.getValueType(); } catch (...) {}
                    std::string indent(depth * 4, ' ');
                    try {
                        auto val = obj.getPropertyValue(nm);
                        LOG(indent << nm << " [type=" << (int)ct << "] = " << val.toString());
                        if (ct == daq::CoreType::ctObject) {
                            auto sub = val.asPtrOrNull<daq::IPropertyObject>();
                            if (sub.assigned()) dumpObj(sub, depth + 1);
                        }
                    } catch (const std::exception &e2) {
                        LOG(indent << nm << " = <error: " << e2.what() << ">");
                    }
                }
            } catch (...) {}
        };
        dumpObj(cfg, 0);
        LOG("=== end config dump ===");
    } catch (const std::exception &e) {
        LOG("createDefaultAddDeviceConfig dump failed: " << e.what());
    } catch (...) {
        LOG("createDefaultAddDeviceConfig dump failed: unknown");
    }
    // ── End diagnostic ──

    // --- Main layout ---
    auto *rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(0, 0, 0, 0);

    // Title
    auto *titleLabel = new QLabel("\U0001F4E1  Devices", this);
    QFont titleFont = titleLabel->font();
    titleFont.setPointSize(14);
    titleFont.setBold(true);
    titleLabel->setFont(titleFont);
    titleLabel->setContentsMargins(12, 10, 12, 4);
    rootLayout->addWidget(titleLabel);

    // Separator line hint via stylesheet handled in theme

    // Stack: list + scanning overlay
    m_stack = new QStackedWidget(this);

    // Device list
    m_listWidget = new QListWidget(this);
    m_listWidget->setFont(QFont("Segoe UI", 11));
    m_listWidget->setSpacing(4);
    m_stack->addWidget(m_listWidget);

    // Scanning overlay
    m_overlay = new QWidget(this);
    m_overlay->setStyleSheet("background: #1A1A1A;");
    auto *overlayLayout = new QVBoxLayout(m_overlay);
    overlayLayout->setAlignment(Qt::AlignCenter);
    m_scanLabel = new QLabel("\U0001F4E1\nScanning for devices\u2026", m_overlay);
    m_scanLabel->setAlignment(Qt::AlignCenter);
    QFont scanFont = m_scanLabel->font();
    scanFont.setPointSize(16);
    m_scanLabel->setFont(scanFont);
    overlayLayout->addWidget(m_scanLabel);
    m_stack->addWidget(m_overlay);

    rootLayout->addWidget(m_stack, 1);  // stretch to fill tab

    // Connect list click
    connect(m_listWidget, &QListWidget::itemClicked, this, &DevicesTab::onItemClicked);

    // Show overlay while scan not yet done
    m_stack->setCurrentWidget(m_overlay);

    LOG("DevicesTab: constructor layout done, starting reconnect");
    TRACE("DevicesTab: layout done");
    TRACE("DevicesTab: before read lastSelectedName");
    m_lastSelectedName = m_settings.value("lastSelectedName").toString();
    TRACE("DevicesTab: after read lastSelectedName");
    // Reconnect previously connected devices in background
    startReconnect();
    TRACE("DevicesTab: after startReconnect()");
    LOG("DevicesTab: constructor complete");
}

DevicesTab::~DevicesTab()
{
    if (m_workerThread) {
        m_workerThread->quit();
        m_workerThread->wait(3000);
    }
}

void DevicesTab::onTabActivated()
{
    if (!m_scanDone) {
        startScan();
    }
}

void DevicesTab::startScan()
{
    LOG("DevicesTab: startScan");
    m_stack->setCurrentWidget(m_overlay);

    if (m_workerThread) {
        m_workerThread->quit();
        m_workerThread->wait(1000);
        m_workerThread->deleteLater();
    }

    m_workerThread   = new QThread(this);
    auto *scanWorker = new ScanWorker(m_instance);
    scanWorker->moveToThread(m_workerThread);

    connect(m_workerThread, &QThread::started,   scanWorker, &ScanWorker::run);
    connect(scanWorker, &ScanWorker::scanFinished, this, &DevicesTab::onScanFinished);
    connect(scanWorker, &ScanWorker::errorOccurred, this, &DevicesTab::onScanError);
    connect(scanWorker, &ScanWorker::scanFinished, m_workerThread, &QThread::quit);
    connect(scanWorker, &ScanWorker::errorOccurred, m_workerThread, &QThread::quit);
    connect(m_workerThread, &QThread::finished, scanWorker, &QObject::deleteLater);

    m_workerThread->start();
}

void DevicesTab::startReconnect()
{
    TRACE("startReconnect: enter");
    QStringList discoveryList = m_settings.value("connectedDevices").toStringList();
    TRACE("startReconnect: read connectedDevices");
    if (discoveryList.isEmpty()) {
        TRACE("startReconnect: discoveryList empty, return");
        return;
    }
    QStringList resolvedList = m_settings.value("resolvedEndpoints").toStringList();
    TRACE("startReconnect: read resolvedEndpoints");

    // Helper: given any connection string, build a scheme-swapped OPC-UA variant.
    // e.g. daq://host -> daq.opcua://host
    //      daq.ns://host:port -> daq.opcua://host:port
    auto toOpcua = [](const QString &cs) -> QString {
        static const QStringList streamingSchemes = {
            "daq://", "daq.ns://", "daq.nsd://"
        };
        for (const QString &scheme : streamingSchemes) {
            if (cs.startsWith(scheme)) {
                return "daq.opcua://" + cs.mid(scheme.length());
            }
        }
        return {};
    };

    QList<ReconnectEntry> entries;
    for (int i = 0; i < discoveryList.size(); ++i) {
        const QString &disc     = discoveryList[i];
        const QString  resolved = (i < resolvedList.size()) ? resolvedList[i] : disc;

        ReconnectEntry entry;
        entry.discoveryString = disc;

        // Always try OPC-UA first (full config), then the saved/resolved endpoint,
        // then the discovery string as final fallback.
        QStringList &cands = entry.candidates;

        // 1. OPC-UA swap of the resolved/saved endpoint (most specific address)
        if (!resolved.startsWith("daq.opcua://")) {
            QString oc = toOpcua(resolved);
            if (!oc.isEmpty()) cands << oc;
        }

        // 2. OPC-UA swap of the discovery string (in case resolved != discovery)
        if (!disc.startsWith("daq.opcua://")) {
            QString oc = toOpcua(disc);
            if (!oc.isEmpty() && !cands.contains(oc)) cands << oc;
        }

        // 3. The explicitly saved resolved endpoint (if it's OPC-UA or we have nothing)
        if (!cands.contains(resolved))
            cands << resolved;

        // 4. Discovery string as final fallback
        if (!cands.contains(disc))
            cands << disc;

        LOG("startReconnect: " << disc.toStdString() << " candidates: " << cands.size());
        for (const auto &c : cands) LOG("  " << c.toStdString());
        entries.append(entry);
    }

    TRACE("startReconnect: candidates built, creating worker thread");
    auto *thread          = new QThread(this);
    auto *reconnectWorker = new ReconnectWorker(m_instance, entries);
    reconnectWorker->moveToThread(thread);

    connect(thread, &QThread::started, reconnectWorker, &ReconnectWorker::run);
    connect(reconnectWorker, &ReconnectWorker::deviceReconnected,
            this, &DevicesTab::onReconnectDeviceResult);
    connect(reconnectWorker, &ReconnectWorker::finished, this, &DevicesTab::onReconnectFinished);
    connect(reconnectWorker, &ReconnectWorker::finished, thread, &QThread::quit);
    connect(thread, &QThread::finished, reconnectWorker, &QObject::deleteLater);
    connect(thread, &QThread::finished, thread, &QObject::deleteLater);

    thread->start();
    TRACE("startReconnect: thread started");
}

void DevicesTab::onScanFinished(QList<DeviceInfo> devices)
{
    LOG("DevicesTab: scan finished, " << devices.size() << " device(s)");
    m_scanDone = true;
    m_listWidget->clear();
    m_itemConnStr.clear();

    for (const auto &di : devices) {
        auto *item = new QListWidgetItem(m_listWidget);
        bool connected = m_deviceMap.contains(di.connectionString)
                         && m_deviceMap[di.connectionString] != nullptr;
        item->setText(
            QString("%1  %2\n      %3")
                .arg(connected ? ICON_CONNECTED : ICON_DISCONNECTED)
                .arg(di.name)
                .arg(di.connectionString)
        );
        item->setData(Qt::UserRole, di.connectionString);
        item->setData(Qt::UserRole + 1, di.name);
        item->setForeground(connected ? QColor("#F97316") : QColor("#AAAAAA"));
        m_itemConnStr[item] = di.connectionString;
    }

    m_stack->setCurrentWidget(m_listWidget);

    // Always ensure the local native device entry is present
    static const QString kLocalNd = "daq.nd://127.0.0.1";
    bool hasLocal = false;
    for (const auto &di : devices) {
        if (di.connectionString == kLocalNd) { hasLocal = true; break; }
    }
    if (!hasLocal) {
        bool connected = m_deviceMap.contains(kLocalNd)
                         && m_deviceMap[kLocalNd] != nullptr;
        auto *item = new QListWidgetItem(m_listWidget);
        item->setText(
            QString("%1  %2\n      %3")
                .arg(connected ? ICON_CONNECTED : ICON_DISCONNECTED)
                .arg("Local Native Device")
                .arg(kLocalNd)
        );
        item->setData(Qt::UserRole, kLocalNd);
        item->setData(Qt::UserRole + 1, QString("Local Native Device"));
        item->setForeground(connected ? QColor("#F97316") : QColor("#AAAAAA"));
        m_itemConnStr[item] = kLocalNd;
    }

    emit devicesChanged();
}

void DevicesTab::onScanError(QString message)
{
    LOG("DevicesTab: scan ERROR: " << message.toStdString());
    m_scanDone = true;
    m_scanLabel->setText(QString("\u26A0 Scan error:\n%1").arg(message));
    m_stack->setCurrentWidget(m_overlay);
}

void DevicesTab::onItemClicked(QListWidgetItem *item)
{
    QString connStr = m_itemConnStr.value(item);
    if (connStr.isEmpty()) return;
    toggleConnection(connStr);
}

void DevicesTab::toggleConnection(const QString &connectionString)
{
    bool isConnected = m_deviceMap.contains(connectionString)
                       && m_deviceMap[connectionString] != nullptr;

    if (isConnected) {
        // Disconnect
        try {
            m_instance.removeDevice(m_deviceMap[connectionString]);
        } catch (...) {}
        m_deviceMap[connectionString] = nullptr;
    } else {
        // Build ordered list of connection strings to try.
        // Always prefer daq.opcua:// (full config + streaming) over daq.ns:// (streaming-only).
        // Capability lookup matches by host so it works for any input scheme
        // (daq://, daq.ns://, daq.opcua://, etc.).
        //   Priority: daq.opcua:// IPv4 → daq.opcua:// IPv6 → other non-ns → original → daq.ns://
        QStringList candidates;
        {
            // Extract bare host from any "scheme://host[:port][/path]" URL
            auto extractHost = [](const QString &cs) -> QString {
                int p = cs.indexOf("://");
                if (p < 0) return cs.toLower();
                QString rest = cs.mid(p + 3).toLower().remove('[').remove(']');
                int end = rest.size();
                if (int c = rest.indexOf(':'); c >= 0) end = qMin(end, c);
                if (int s = rest.indexOf('/'); s >= 0) end = qMin(end, s);
                return rest.left(end);
            };
            QString targetHost = extractHost(connectionString);

            QStringList ndIpv4, opcuaIpv4, ndIpv6, opcuaIpv6, otherNonStream, nsIpv4;
            // Skip capability lookup if we already have an explicit config address
            if (!connectionString.startsWith("daq.opcua://") &&
                !connectionString.startsWith("daq.nd://")) {
                try {
                    auto availDevices = m_instance.getAvailableDevices();
                    for (const auto &info : availDevices) {
                        QString infoCs = QString::fromStdString(info.getConnectionString());
                        // Match by exact connection string OR by bare host (handles scheme mismatch)
                        if (infoCs == connectionString || extractHost(infoCs) == targetHost) {
                            for (const auto &cap : info.getServerCapabilities()) {
                                QString cs = QString::fromStdString(cap.getConnectionString());
                                if (cs.startsWith("daq.nd://") && !cs.contains("["))
                                    ndIpv4.append(cs);
                                else if (cs.startsWith("daq.nd://"))
                                    ndIpv6.append(cs);
                                else if (cs.startsWith("daq.opcua://") && !cs.contains("["))
                                    opcuaIpv4.append(cs);
                                else if (cs.startsWith("daq.opcua://"))
                                    opcuaIpv6.append(cs);
                                else if (cs.startsWith("daq.ns://") && !cs.contains("["))
                                    nsIpv4.append(cs);
                                else if (!cs.contains("["))
                                    otherNonStream.append(cs);
                            }
                            break;
                        }
                    }
                } catch (...) {}
            }
            LOG("onConnectDevice: caps nd4=" << ndIpv4.size()
                << " opcua4=" << opcuaIpv4.size()
                << " ns4=" << nsIpv4.size()
                << " other=" << otherNonStream.size());
            // Priority: daq.nd:// (native config, no cert) → daq.opcua:// → other → original → daq.ns:// last
            candidates = ndIpv4 + opcuaIpv4 + ndIpv6 + opcuaIpv6 + otherNonStream;
            for (const auto &c : candidates) LOG("  candidate: " << c.toStdString());
            if (!candidates.contains(connectionString))
                candidates.append(connectionString);
            for (const QString &ns : nsIpv4)
                if (!candidates.contains(ns)) candidates.append(ns);
        }
        // For daq.nd:// also try explicit port 7420 and daq.ns:// fallback
        if (connectionString.startsWith("daq.nd://") && !connectionString.contains(":7420")) {
            QString withPort = connectionString;
            int slashAfterHost = connectionString.indexOf('/', 9); // skip "daq.nd://"
            if (slashAfterHost < 0)
                withPort = connectionString + ":7420";
            else
                withPort = connectionString.left(slashAfterHost) + ":7420" + connectionString.mid(slashAfterHost);
            if (!candidates.contains(withPort)) candidates.append(withPort);
            QString nsBase = withPort; nsBase.replace("daq.nd://", "daq.ns://");
            if (!candidates.contains(nsBase)) candidates.append(nsBase);
            QString nsNoPort = connectionString; nsNoPort.replace("daq.nd://", "daq.ns://");
            if (!candidates.contains(nsNoPort)) candidates.append(nsNoPort);
        }

        QString lastError;
        int     lastCode = 0;

        auto tryOne = [&](const QString &cs) -> bool {
            LOG("onConnectDevice: trying " << cs.toStdString());
            try {
                m_deviceMap[connectionString] =
                    m_instance.addDevice(daq::String(cs.toStdString()));
                LOG("onConnectDevice: SUCCEEDED with " << cs.toStdString());
                return true;
            } catch (const daq::DaqException &ex) {
                lastError = QString("Tried: %1\n%2").arg(cs).arg(QString::fromUtf8(ex.what()));
                lastCode  = static_cast<int>(ex.getErrCode());
                LOG("onConnectDevice: FAILED " << cs.toStdString() << " code=" << lastCode << " " << ex.what());
            } catch (const std::exception &ex) {
                lastError = QString("Tried: %1\n%2").arg(cs).arg(QString::fromUtf8(ex.what()));
                lastCode  = 0;
                LOG("onConnectDevice: FAILED " << cs.toStdString() << " " << ex.what());
            } catch (...) {
                lastError = QString("Tried: %1\nUnknown error").arg(cs);
                lastCode  = 0;
                LOG("onConnectDevice: FAILED " << cs.toStdString() << " unknown exception");
            }
            return false;
        };

        bool connected = false;
        for (const QString &cs : candidates) {
            if (tryOne(cs)) {
                connected = true;
                // Remember the endpoint that actually worked for persistent reconnect
                m_resolvedEndpoints[connectionString] = cs;
                break;
            }
        }

        if (!connected) {
            m_deviceMap[connectionString] = nullptr;
            showCopyableError(this, "Connection failed",
                QString("Connection string:\n%1\n\nopenDAQ error [%2]:\n%3")
                    .arg(connectionString)
                    .arg(lastCode)
                    .arg(lastError));
        }
    }

    // Update UI item
    for (auto it = m_itemConnStr.begin(); it != m_itemConnStr.end(); ++it) {
        if (it.value() == connectionString) {
            updateItemIcon(it.key(), m_deviceMap.value(connectionString) != nullptr);
        }
    }

    saveConnectedDevices();
    emit devicesChanged();
}

void DevicesTab::updateItemIcon(QListWidgetItem *item, bool connected)
{
    QString connStr = m_itemConnStr.value(item);
    QString name    = item->data(Qt::UserRole + 1).toString();
    item->setText(
        QString("%1  %2\n      %3")
            .arg(connected ? ICON_CONNECTED : ICON_DISCONNECTED)
            .arg(name)
            .arg(connStr)
    );
    item->setForeground(connected ? QColor("#F97316") : QColor("#AAAAAA"));
}

void DevicesTab::onReconnectDeviceResult(QString connectionString, bool success, QString workedEndpoint)
{
    if (success) {
        // The device was added via one of the candidates; its info.getConnectionString()
        // may not match the discovery string, so take the most-recently-added device.
        try {
            auto devices = m_instance.getDevices();
            if (devices.getCount() > 0) {
                // Walk all devices; prefer exact match, otherwise take last
                daq::DevicePtr matched;
                for (const auto &dev : devices) {
                    try {
                        QString cs = QString::fromStdString(dev.getInfo().getConnectionString());
                        if (cs == connectionString) { matched = dev; break; }
                        matched = dev; // keep updating — last one wins if no exact match
                    } catch (...) {}
                }
                if (matched.assigned()) {
                    m_deviceMap[connectionString] = matched;
                    // Save the endpoint that actually worked so future reconnects are correct
                    if (!workedEndpoint.isEmpty())
                        m_resolvedEndpoints[connectionString] = workedEndpoint;
                    else {
                        try {
                            QString cs = QString::fromStdString(
                                matched.getInfo().getConnectionString());
                            if (!cs.isEmpty()) m_resolvedEndpoints[connectionString] = cs;
                        } catch (...) {}
                    }
                    LOG("onReconnectDeviceResult: " << connectionString.toStdString()
                        << " -> resolved as " << m_resolvedEndpoints.value(connectionString).toStdString());
                }
            }
        } catch (...) {}
    }
}

void DevicesTab::onReconnectFinished()
{
    // Trigger scan now that reconnect is done (if tab is active, scan will have
    // already started; otherwise it will start on first visit)
    emit devicesChanged();
}

void DevicesTab::setLastSelectedName(const QString &name)
{
    if (name == m_lastSelectedName) return;
    m_lastSelectedName = name;
    m_settings.setValue("lastSelectedName", name);
    emit selectionChanged(name);
}

void DevicesTab::showScanning(bool show)
{
    m_stack->setCurrentWidget(show ? (QWidget*)m_overlay : (QWidget*)m_listWidget);
}

void DevicesTab::saveConnectedDevices()
{
    QStringList discoveryList;
    QStringList resolvedList;
    for (auto it = m_deviceMap.begin(); it != m_deviceMap.end(); ++it) {
        if (it.value() != nullptr) {
            const QString &disc = it.key();
            QString resolved    = m_resolvedEndpoints.value(disc, disc);
            discoveryList.append(disc);
            resolvedList.append(resolved);
        }
    }
    m_settings.setValue("connectedDevices", discoveryList);
    m_settings.setValue("resolvedEndpoints", resolvedList);
}

QList<QPair<QString, daq::DevicePtr>> DevicesTab::connectedDevices() const
{
    QList<QPair<QString, daq::DevicePtr>> result;
    for (auto it = m_deviceMap.begin(); it != m_deviceMap.end(); ++it) {
        if (it.value().assigned()) {
            result.append({it.key(), it.value()});
        }
    }
    return result;
}
