#pragma once

#include <QObject>
#include <QVariantMap>

// Otwarte programy i układ ich okien między logowaniami (~/.local/state/kafel/windows.json, tylko dla właściciela).
// Co zapisać i jak ustawić okna, decyduje qml/WindowRestore.qml.
class SessionStore : public QObject
{
    Q_OBJECT
public:
    explicit SessionStore(QObject *parent = nullptr);

    // Zapis z poprzedniej sesji. Plik od razu znika: gdyby któryś z tych programów wywracał Kafla, następne
    // logowanie jest już bez niego.
    Q_INVOKABLE QVariantMap take();
    Q_INVOKABLE bool save(const QVariantMap &state) const;
    Q_INVOKABLE void clear() const;
    static QString path();

signals:
    void shutdownStarting(bool active);      // logind: komputer się wyłącza (false – jednak nie)

private slots:
    void onPrepareForShutdown(bool active) { emit shutdownStarting(active); }
};
