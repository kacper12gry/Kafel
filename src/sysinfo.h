#pragma once

#include <QObject>
#include <QVariantList>

// Dane dla żywych kafelków i panelu informacji.
class SysInfo : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString userName READ userName CONSTANT)
    Q_PROPERTY(QString fullName READ fullName CONSTANT)
    Q_PROPERTY(QString hostName READ hostName CONSTANT)
    Q_PROPERTY(QString kernel READ kernel CONSTANT)
    Q_PROPERTY(QString osName READ osName CONSTANT)
    Q_PROPERTY(QString version READ version CONSTANT)

public:
    using QObject::QObject;

    QString userName() const;
    QString fullName() const;
    QString hostName() const;
    QString kernel() const;
    QString osName() const;
    QString version() const { return QStringLiteral(KAFEL_VERSION); }

    Q_INVOKABLE double memoryUsage() const;   // 0..1
    Q_INVOKABLE QString memoryText() const;   // "3,1 / 15,6 GB"
    Q_INVOKABLE QString uptimeText() const;   // "2 h 14 min"
    Q_INVOKABLE double cpuLoad() const;       // średnie obciążenie 1 min / liczba rdzeni
    // Obrazy do wyboru tapety/tła/awatara: ~/Obrazy (Pictures), tapety systemowe (KDE, /usr/share/backgrounds)
    Q_INVOKABLE QVariantList images() const;
    // Obraz konta użytkownika (~/.face.icon, ~/.face, AccountsService) albo ""
    Q_INVOKABLE QString avatar() const;
};
