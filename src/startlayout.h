#pragma once

#include <QObject>
#include <QVariantMap>

// Trwały stan powłoki: układ ekranu Start + ustawienia (~/.config/kafel/start.json).
class StartLayout : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;

    Q_INVOKABLE QVariantMap load() const;
    Q_INVOKABLE bool save(const QVariantMap &state) const;
    Q_INVOKABLE QString path() const;
};
