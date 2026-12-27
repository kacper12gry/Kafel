#pragma once

#include "updates.h"

#include <QDateTime>
#include <QTimer>

class SystemConfig;

// Raz dziennie sprawdza w tle, czy są aktualizacje, i mówi o nich powłoce. Niczego nie pobiera ani nie instaluje – to
// zostaje w Ustawieniach. Bez pytania o hasło i nie na połączeniu z limitem danych.
class UpdateWatch : public QObject
{
    Q_OBJECT
public:
    // co już było powiedziane (~/.local/state/kafel/updates.json)
    struct Told { QDateTime at; QStringList security; };
    explicit UpdateWatch(SystemConfig *config, QObject *parent = nullptr);
    void start(int delayMs);

    // Pierwszy raz, przy nowych poprawkach bezpieczeństwa i najwyżej raz na tydzień o pozostałych
    static bool worthTelling(const QVariantList &packages, const QVariantList &apps, const Told &told, const QDateTime &now);

signals:
    void available(int packages, int security, int apps);

private:
    void tick();
    void check();
    void report();
    void load();
    void save() const;

    SystemConfig *m_config;
    Updates m_updates;
    QTimer m_timer;
    QDateTime m_checked;
    Told m_told;
    bool m_waiting = false;
};
