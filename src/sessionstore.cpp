#include "sessionstore.h"

#include <QDBusConnection>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>

SessionStore::SessionStore(QObject *parent) : QObject(parent)
{
    QDBusConnection::systemBus().connect(QStringLiteral("org.freedesktop.login1"), QStringLiteral("/org/freedesktop/login1"),
                                         QStringLiteral("org.freedesktop.login1.Manager"), QStringLiteral("PrepareForShutdown"),
                                         this, SLOT(onPrepareForShutdown(bool)));
}

QString SessionStore::path()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation) + QStringLiteral("/kafel/windows.json");
}

QVariantMap SessionStore::take()
{
    QFile f(path());
    if (!f.open(QIODevice::ReadOnly)) return {};
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    f.close();
    // nie da się usunąć – nie przywracamy, bo zabezpieczenie przed pętlą awarii by nie działało
    if (!f.remove()) return {};
    return doc.object().toVariantMap();
}

bool SessionStore::save(const QVariantMap &state) const
{
    QDir().mkpath(QFileInfo(path()).absolutePath());
    QSaveFile f(path());
    if (!f.open(QIODevice::WriteOnly)) return false;
    f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    f.write(QJsonDocument(QJsonObject::fromVariantMap(state)).toJson(QJsonDocument::Indented));
    return f.commit();
}

void SessionStore::clear() const { QFile::remove(path()); }
