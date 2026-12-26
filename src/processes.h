#pragma once

#include <QAbstractListModel>
#include <QElapsedTimer>
#include <QHash>
#include <QSet>
#include <QTimer>
#include <QVariantMap>

#include <atomic>
#include <memory>

// Procesy i zużycie komputera dla menedżera zadań, wprost z /proc. Odczyt w osobnym wątku i tylko wtedy, gdy okno jest
// otwarte (active) – zamknięte nic nie kosztuje. Pamięć procesu to pamięć własna (bez wspólnych bibliotek).
class Processes : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)
    Q_PROPERTY(QString filter READ filter WRITE setFilter NOTIFY orderChanged)
    Q_PROPERTY(QString sortKey READ sortKey NOTIFY orderChanged)            // name | pid | user | cpu | memory
    Q_PROPERTY(bool descending READ descending NOTIFY orderChanged)
    Q_PROPERTY(int count READ count NOTIFY sampled)
    // { cpu: 0..1, memory, memoryTotal, swap, swapTotal, diskRead, diskWrite, netDown, netUp (B/s), processes, threads }
    Q_PROPERTY(QVariantMap totals READ totals NOTIFY sampled)
    // ostatnie próbki, od najstarszej: { cpu, memory (0..1), diskRead, diskWrite, netDown, netUp }
    Q_PROPERTY(QVariantMap history READ history NOTIFY sampled)
public:
    enum Roles { PidRole = Qt::UserRole + 1, NameRole, CommandRole, UserRole, CpuRole, MemoryRole, OwnRole, StartRole };
    static constexpr int Interval = 2000, Points = 60;

    struct Process {
        int pid = 0, parent = 0;
        quint64 start = 0, ticks = 0;                   // start: rozróżnia procesy o tym samym numerze
        qint64 memory = 0;
        int threads = 0;
        uint uid = 0;
        double cpu = 0;                                 // 0..1 całego komputera
        QString name, command, user, group;             // group: jednostka systemd programu, wspólna dla jego procesów
    };
    struct Counters { quint64 busy = 0, all = 0, read = 0, written = 0, down = 0, up = 0; };
    struct Sample {
        QHash<int, Process> list;
        Counters counters;
        qint64 at = 0;                                  // ms
        qint64 memory = 0, memoryTotal = 0, swap = 0, swapTotal = 0;
    };

    explicit Processes(QObject *parent = nullptr);
    ~Processes() override;

    int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : int(m_rows.size()); }
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    bool active() const { return m_active; }
    void setActive(bool on);
    QString filter() const { return m_filter; }
    void setFilter(const QString &text);
    QString sortKey() const { return m_sortKey; }
    bool descending() const { return m_descending; }
    int count() const { return int(m_rows.size()); }
    QVariantMap totals() const { return m_totals; }
    QVariantMap history() const { return m_history; }

    Q_INVOKABLE void sortBy(const QString &key);        // ten sam klucz drugi raz: odwrotnie
    // Program okna: jego proces, potomne i wszystkie z tej samej jednostki; { cpu, memory, count }
    Q_INVOKABLE QVariantMap usage(int pid) const;
    // Zakończenie własnego procesu: prośba (SIGTERM) albo natychmiast. start musi się zgadzać – numer mógł już dostać kto inny.
    Q_INVOKABLE bool end(int pid, double start, bool force);
    Q_INVOKABLE bool alive(int pid, double start) const;

    // --- odczyt (testy: tests/tst_processes.cpp) ---
    static bool parseStat(const QByteArray &line, Process *p);
    static void parseCpu(const QByteArray &stat, Counters *c);
    static void parseMemory(const QByteArray &meminfo, Sample *s);
    static void parseDisks(const QByteArray &diskstats, const QSet<QByteArray> &disks, Counters *c);
    static void parseNetwork(const QByteArray &dev, const QSet<QByteArray> &cards, Counters *c);
    static QString groupOf(const QByteArray &cgroup);   // „app-….scope/service” albo ""
    static QSet<int> family(const QHash<int, Process> &list, int pid);

signals:
    void activeChanged();
    void orderChanged();
    void sampled();

private:
    static Sample read(const QHash<int, Process> &known);
    void request();
    void take(Sample now);
    void arrange();

    bool m_active = false, m_descending = true;
    QString m_filter, m_sortKey = QStringLiteral("cpu");
    Sample m_last;
    QVector<Process> m_rows;
    QVariantMap m_totals, m_history;
    QTimer m_timer;
    std::shared_ptr<std::atomic<bool>> m_alive;
    bool m_reading = false;
    int m_round = 0;                                    // odpowiedź sprzed zamknięcia okna się nie liczy
};
