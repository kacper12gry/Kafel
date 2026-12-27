#pragma once

#include <QDBusMessage>
#include <QObject>
#include <QVariantMap>
#include <functional>

// Aktualizacje: pakiety systemu przez PackageKit (dnf, apt, zypper, pacman) i programy z Flatpaka jego własnym poleceniem.
// Pakiety tylko pobieramy, a instalują się przy następnym uruchomieniu komputera – podmiana bibliotek pod działającą
// sesją potrafi ją zepsuć. Programy z Flatpaka można podmieniać od razu.
class Updates : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool supported READ supported NOTIFY changed)            // jest PackageKit
    Q_PROPERTY(QString command READ command CONSTANT)                   // gdy go nie ma: polecenie do terminala
    Q_PROPERTY(QString busy READ busy NOTIFY changed)                   // "" | check | download | apps
    Q_PROPERTY(int progress READ progress NOTIFY changed)               // 0..100, -1 = nie wiadomo
    Q_PROPERTY(bool checked READ checked NOTIFY changed)                // lista jest po sprawdzeniu
    Q_PROPERTY(QVariantList packages READ packages NOTIFY changed)      // { id, name, version, summary, security }
    Q_PROPERTY(QVariantList apps READ apps NOTIFY changed)              // { name, version }
    Q_PROPERTY(bool checkingApps READ checkingApps NOTIFY changed)      // pytanie repozytoriów Flatpaka trwa dłużej – pakiety na nie nie czekają
    Q_PROPERTY(bool prepared READ prepared NOTIFY changed)              // pobrane
    Q_PROPERTY(bool scheduled READ scheduled NOTIFY changed)            // zainstalują się przy starcie
    Q_PROPERTY(QString error READ error NOTIFY changed)
    Q_PROPERTY(QVariantMap last READ last NOTIFY changed)               // wynik ostatniej instalacji: { ok, count, text }
public:
    explicit Updates(QObject *parent = nullptr);

    void setBackground(bool on) { m_background = on; }      // bez okna z hasłem, z listą pakietów nie starszą niż doba
    bool supported() const { return m_supported; }
    QString command() const;
    QString busy() const { return m_busy; }
    int progress() const { return m_progress; }
    bool checked() const { return m_checked; }
    QVariantList packages() const { return m_packages; }
    QVariantList apps() const { return m_apps; }
    bool checkingApps() const { return m_checkingApps; }
    bool prepared() const { return m_prepared; }
    bool scheduled() const { return m_scheduled; }
    bool offlineKnown() const { return m_offlineKnown; }     // prepared i scheduled są po ostatnim sprawdzeniu
    QString error() const { return m_error; }
    QVariantMap last() const { return m_last; }

    Q_INVOKABLE void open();                    // stan z poprzednich pobrań, potem sprawdzenie
    Q_INVOKABLE void check();
    Q_INVOKABLE void download();
    Q_INVOKABLE void cancel();                  // przerywa trwające pobieranie
    Q_INVOKABLE void schedule(bool on);
    Q_INVOKABLE void updateApps();
    Q_INVOKABLE void dismissLast();

    static QVariantMap parsePackage(uint info, const QString &id, const QString &summary);     // pusta = do pominięcia
    static QVariantList parseApps(const QString &remoteLs);

signals:
    void changed();

private slots:
    void onTransaction(const QDBusMessage &m);

private:
    using Done = std::function<void(bool ok)>;
    void transaction(const QString &method, const QVariantList &args, Done done);
    void finishTransaction(bool ok, const QString &error = QString());
    void loadOffline();
    void offlineCall(const QString &method, const QVariantList &args, std::function<void(const QDBusMessage &)> done);
    void listApps(std::function<void()> done);
    void setBusy(const QString &what);

    QString m_busy, m_error, m_path, m_transactionError;
    QVariantList m_packages, m_found, m_apps;
    QVariantMap m_last;
    Done m_done;
    int m_progress = -1;
    bool m_supported = true, m_checked = false, m_prepared = false, m_scheduled = false, m_cancelled = false, m_checkingApps = false, m_background = false, m_offlineKnown = false;
};
