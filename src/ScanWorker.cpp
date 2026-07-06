#include "ScanWorker.h"
#include "Log.h"

ScanWorker::ScanWorker(daq::InstancePtr instance, QObject *parent)
    : QObject(parent), m_instance(std::move(instance))
{}

void ScanWorker::run()
{
    LOG("ScanWorker: getAvailableDevices start");
    try {
        auto availableDevices = m_instance.getAvailableDevices();
        LOG("ScanWorker: found " << availableDevices.getCount() << " device(s)");
        QList<DeviceInfo> result;
        for (const auto& info : availableDevices) {
            DeviceInfo di;
            di.name             = QString::fromStdString(info.getName());
            di.connectionString = QString::fromStdString(info.getConnectionString());
            LOG("ScanWorker: device " << di.name.toStdString() << " @ " << di.connectionString.toStdString());
            result.append(di);
        }
        emit scanFinished(result);
    } catch (const std::exception& ex) {
        LOG("ScanWorker: EXCEPTION: " << ex.what());
        emit errorOccurred(QString::fromUtf8(ex.what()));
    } catch (...) {
        LOG("ScanWorker: UNKNOWN EXCEPTION");
        emit errorOccurred("Unknown error during scan");
    }
}
