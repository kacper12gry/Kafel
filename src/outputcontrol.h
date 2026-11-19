#pragma once

#include <QDBusContext>
#include <QDBusMessage>
#include <QMutex>
#include <QObject>
#include <QTimer>
#include <QVariantMap>

#ifdef KAFEL_HAVE_WLOUTPUT
#include <atomic>
#include <thread>
#include <vector>
struct wl_display;
struct wl_event_queue;
struct zwlr_output_manager_v1;
struct zwlr_output_head_v1;
struct zwlr_output_mode_v1;
struct zwlr_output_configuration_v1;
#endif

// Zmiana rozdzielczości i częstotliwości odświeżania przez zwlr_output_manager_v1 kompozytora, w którym Kafel działa jako klient (np. cage, sway).
// Kafel jest klientem hosta, więc to on zmienia tryb wyjścia; Ustawienia wołają go przez D-Bus (org.kafel.Output).
// Zmiana wymaga potwierdzenia w ciągu 20 s – inaczej wraca poprzedni tryb (ochrona przed czarnym ekranem).
class OutputControl : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kafel.Output")
public:
    explicit OutputControl(QObject *parent = nullptr);
    ~OutputControl() override;

    bool start();                       // true, gdy host udostępnia zarządzanie wyjściami
    bool available() const { return m_available; }
    QString describe() const;           // JSON: [{name, description, enabled, current:{w,h,hz}, modes:[{w,h,hz,preferred}]}]

    // tryb zapisany w ustawieniach – stosowany po starcie
    void setSavedMode(const QVariantMap &mode) { m_saved = mode; }

public slots:                           // interfejs D-Bus
    QString Describe() const { return describe(); }
    bool SetMode(const QString &head, int width, int height, double hz, bool custom);   // odpowiedź po zastosowaniu
    void Confirm();                     // zachowaj nowy tryb
    void Revert();                      // wróć do poprzedniego

signals:
    void changed();
    void modeConfirmed(const QString &head, int width, int height, double hz);

private slots:
    void finishPending(bool ok);
    void onRevertTimeout();
    void applySaved();

private:
    struct Mode { int w = 0, h = 0, hz1000 = 0; bool preferred = false; };
    bool applyMode(const QString &head, int w, int h, double hz, bool custom, bool requireConfirm);

    bool m_available = false;
    QVariantMap m_saved;
    QMutex m_mutex;

    // stan oczekującej zmiany
    QDBusMessage m_pendingMsg;
    bool m_pendingConfirm = false;
    QString m_pendingHead;
    int m_pendingW = 0, m_pendingH = 0;
    double m_pendingHz = 0;
    QString m_lastHead;                 // ostatnia zastosowana zmiana (do zapisu po Confirm)
    int m_lastW = 0, m_lastH = 0;
    double m_lastHz = 0;
    QVariantMap m_prev;                 // {head,w,h,hz} sprzed zmiany
    QTimer m_revertTimer;
    bool m_savedApplied = false;

#ifdef KAFEL_HAVE_WLOUTPUT
public:
    struct ModeInfo { zwlr_output_mode_v1 *mode = nullptr; int w = 0, h = 0, refresh = 0; bool preferred = false; };
    struct HeadInfo {
        OutputControl *owner = nullptr;
        zwlr_output_head_v1 *head = nullptr;
        QString name, description;
        bool enabled = false;
        zwlr_output_mode_v1 *current = nullptr;
        std::vector<ModeInfo *> modes;
        bool finished = false;
    };
    // wywoływane z callbacków Wayland (wątek odczytu); dostęp pod m_mutex
    QList<HeadInfo *> m_heads;
    QMutex &mutex() { return m_mutex; }
    uint32_t m_serial = 0;
    void wlDone(uint32_t serial);
    void wlConfigResult(bool ok);
private:
    void loop();
    wl_display *m_display = nullptr;
    wl_event_queue *m_queue = nullptr;
    zwlr_output_manager_v1 *m_manager = nullptr;
    std::thread m_thread;
    std::atomic<bool> m_run { false };
    bool m_gotDone = false;
#endif
};
