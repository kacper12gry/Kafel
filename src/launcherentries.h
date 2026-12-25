#pragma once

// Licznik, postęp i prośba o uwagę na ikonie programu: sygnały D-Bus com.canonical.Unity.LauncherEntry.Update.
// Wysyłają je m.in. programy Qt (QGuiApplication::setBadgeNumber), Chromium i Electron (nieprzeczytane, pobieranie),
// Spectacle (odliczanie do zrzutu). Pokazują je pasek zadań i kafelki (qml/TaskItems.qml → badges).

#include <QDBusContext>
#include <QDBusServiceWatcher>
#include <QMap>
#include <QObject>
#include <QTimer>
#include <QVariantMap>

class LauncherEntries : public QObject, protected QDBusContext
{
    Q_OBJECT
    // [{ app, count (0 = brak), progress (0–1, -1 = brak), urgent }]; app – nazwa pliku .desktop bez rozszerzenia
    Q_PROPERTY(QVariantList entries READ entries NOTIFY changed)
public:
    explicit LauncherEntries(QObject *parent = nullptr);
    QVariantList entries() const;
    // Użytkownik zobaczył program: koniec wyróżnienia, choć program sam go nie cofnął (nowa prośba znów je włączy)
    Q_INVOKABLE void seen(const QString &app);

    static QString appFromUri(const QString &uri);

signals:
    void changed();

private slots:
    void update(const QString &uri, const QVariantMap &properties);

private:
    void ownerGone(const QString &service);

    struct Entry {
        qint64 count = 0;
        double progress = 0;
        bool countVisible = false, progressVisible = false, urgent = false;
    };
    QMap<QString, QMap<QString, Entry>> m_entries;           // program → połączenie D-Bus (kilka procesów) → wpis; znika razem z nim
    QDBusServiceWatcher m_watcher;
    QTimer m_notify;                                         // postęp bywa wysyłany co klatkę
};
