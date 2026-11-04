#include "kmsoutputs.h"
#include "kms.h"

#include <QDBusConnection>
#include <QJsonDocument>

KmsOutputs::KmsOutputs(QObject *parent) : QObject(parent) {}

bool KmsOutputs::start()
{
    auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) return false;
    bus.registerService(QStringLiteral("org.kafel.Shell"));
    bus.registerObject(QStringLiteral("/org/kafel/Output"), this, QDBusConnection::ExportAllSlots | QDBusConnection::ExportAllSignals);
    return true;
}

QString KmsOutputs::Describe() const
{
    return QString::fromUtf8(QJsonDocument(Kms::describeOutputs()).toJson(QJsonDocument::Compact));
}

bool KmsOutputs::SetMode(const QString &head, int width, int height, double hz, bool)
{
    if (head.isEmpty() || width <= 0 || height <= 0) return false;
    qInfo("kafel: KMS: tryb %s %dx%d@%.2f zapisany – zostanie użyty po ponownym zalogowaniu", qPrintable(head), width, height, hz);
    emit modeConfirmed(head, width, height, hz);     // zapis w system.json (main)
    return true;
}
