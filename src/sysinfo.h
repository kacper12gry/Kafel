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
    // „AMD Barcelo” z bazy pci.ids (vendor i device jak w /sys: „0x1002”); "" – nieznana. file – do testów
    static QString pciName(const QString &vendor, const QString &device, const QString &file = {});
    // „Lenovo IdeaPad Flex 5 14ABR8” z danych BIOS-u; "" – producent ich nie wpisał
    static QString modelName(const QString &vendor, const QString &product, const QString &version);
    // Obrazy do wyboru tapety/tła/awatara: ~/Obrazy (Pictures), tapety systemowe (KDE, /usr/share/backgrounds)
    Q_INVOKABLE QVariantList images() const;
};
