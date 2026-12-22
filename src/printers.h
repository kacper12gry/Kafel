#pragma once

#include "ipp.h"

#include <QObject>
#include <QStringList>
#include <QTimer>
#include <QVariantMap>
#include <functional>

class QProcess;

// Drukarki CUPS dla Ustawień. Stan i kolejka: IPP przez gniazdo (src/ipp.*), co kilka sekund, dopóki strona jest widoczna.
// Zmiany: narzędzia CUPS (lpadmin tworzy też opis drukarki IPP) jako użytkownik – CUPS wpuszcza administratorów – a gdy odmówi,
// przez pkexec, czyli z oknem hasła.
class Printers : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString state READ state NOTIFY changed)                 // "" | missing | stopped | ready
    Q_PROPERTY(QString command READ command CONSTANT)                   // instalacja CUPS
    Q_PROPERTY(QVariantList printers READ printers NOTIFY changed)
    Q_PROPERTY(QVariantList jobs READ jobs NOTIFY changed)
    Q_PROPERTY(QVariantList devices READ devices NOTIFY devicesChanged)
    Q_PROPERTY(QString search READ search NOTIFY devicesChanged)        // "" | running | denied | done
    Q_PROPERTY(QVariantList drivers READ drivers NOTIFY driversChanged)
    Q_PROPERTY(QString busy READ busy NOTIFY busyChanged)               // trwająca zmiana (nazwa jak w finished)
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)
public:
    explicit Printers(QObject *parent = nullptr);

    QString state() const { return m_state; }
    QString command() const;
    QVariantList printers() const { return m_printers; }
    QVariantList jobs() const { return m_jobs; }
    QVariantList devices() const { return m_devices; }
    QString search() const { return m_search; }
    QVariantList drivers() const { return m_drivers; }
    QString busy() const { return m_busy; }
    bool active() const { return m_active; }
    void setActive(bool on);

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void startService();
    Q_INVOKABLE void findDevices(bool asAdmin);
    Q_INVOKABLE void loadDrivers();
    // driver: "" = drukowanie bez sterownika (IPP Everywhere / AirPrint)
    Q_INVOKABLE void add(const QString &uri, const QString &title, const QString &driver);
    Q_INVOKABLE void remove(const QString &name);
    Q_INVOKABLE void setPaused(const QString &name, bool paused);
    Q_INVOKABLE void setDefault(const QString &name);                   // tylko dla tego użytkownika
    Q_INVOKABLE void printTestPage(const QString &name);
    Q_INVOKABLE void cancelJob(int id);
    Q_INVOKABLE static QString uriFor(const QString &address);          // "" = to nie jest adres

    static QVariantList parsePrinters(const Ipp::Reply &r, const QString &defaultName);
    static QVariantList parseJobs(const Ipp::Reply &r, const QString &user);
    static QVariantList parseDevices(const QString &lpinfo);
    static QVariantList parseDrivers(const QString &lpinfo);
    static QString reasonText(const QString &reason);                   // "" = nieistotny
    static QString queueName(const QString &title, const QStringList &used);
    static QString userDefault(const QString &lpoptions);
    static QString errorText(const QString &output);
    static bool denied(const QString &output);
    static QByteArray testPage(const QString &printer);

signals:
    void changed();
    void devicesChanged();
    void driversChanged();
    void busyChanged();
    void activeChanged();
    void finished(const QString &op, bool ok, const QString &message);  // add | remove | pause | resume | default | test | cancel | service

private:
    using Done = std::function<void(int code, const QString &out, const QString &err)>;
    void background(std::function<Ipp::Reply()> work, std::function<void(const Ipp::Reply &)> done);
    void run(const QString &program, const QStringList &args, bool admin, Done done);
    void change(const QString &op, const QString &program, const QStringList &args, const QString &success);
    void finish(const QString &op, bool ok, const QString &message);
    void setBusy(const QString &op);
    QString resource(const QString &name) const;                        // /printers/x albo /classes/x

    QString m_state, m_search, m_busy;
    QVariantList m_printers, m_jobs, m_devices, m_drivers;
    QTimer m_poll;
    bool m_active = false, m_refreshing = false, m_again = false;
};
