#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <QStringList>

#include <functional>

class QDBusMessage;

// Czytnik linii papilarnych przez fprintd (net.reactivated.Fprint): dodawanie i usuwanie odcisków (Ustawienia) oraz
// odblokowanie ekranu (Kafel). Zajęty czytnik nie działa nikomu innemu, więc trzymamy go tylko na czas dodawania i blokady.
class Fingerprint : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool available READ available NOTIFY changed)               // jest czytnik i fprintd
    Q_PROPERTY(QString deviceName READ deviceName NOTIFY changed)
    Q_PROPERTY(QStringList enrolled READ enrolled NOTIFY changed)          // np. right-index-finger
    Q_PROPERTY(bool enrolling READ enrolling NOTIFY progressChanged)
    Q_PROPERTY(int stage READ stage NOTIFY progressChanged)                // ile przyłożeń już przyjętych
    Q_PROPERTY(int stages READ stages NOTIFY progressChanged)
    Q_PROPERTY(QString hint READ hint NOTIFY progressChanged)              // co zrobić teraz
    Q_PROPERTY(bool verifying READ verifying NOTIFY verifyingChanged)      // czytnik czeka na palec
public:
    explicit Fingerprint(QObject *parent = nullptr);
    ~Fingerprint() override;

    bool available() const { return !m_device.isEmpty(); }
    QString deviceName() const { return m_name; }
    QStringList enrolled() const { return m_enrolled; }
    bool enrolling() const { return m_mode == Enroll; }
    int stage() const { return m_stage; }
    int stages() const { return m_stages; }
    QString hint() const { return m_hint; }
    bool verifying() const { return m_mode == Verify && m_started; }

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void enroll(const QString &finger);
    Q_INVOKABLE void removeAll();
    Q_INVOKABLE void verify();                   // jeden lub więcej palców, aż do matched() albo stop()
    Q_INVOKABLE void stop();
    Q_INVOKABLE static QString label(const QString &finger);
    Q_INVOKABLE static QStringList fingers();    // od najczęściej używanych
    static QString statusHint(const QString &status);

signals:
    void changed();
    void progressChanged();
    void verifyingChanged();
    void enrollFinished(bool ok, const QString &message);
    void removed(bool ok, const QString &message);
    void matched();
    void rejected();                             // palec niepasujący do wzorca

private slots:
    void onEnrollStatus(const QString &status, bool done);
    void onVerifyStatus(const QString &status, bool done);

private:
    enum Mode { Idle, Enroll, Verify, Remove };
    void call(const QString &method, const QVariantList &args, const std::function<void(const QDBusMessage &)> &ok,
              const std::function<void(const QString &, const QString &)> &fail);
    void claim(Mode mode, const std::function<void()> &then);
    void release();
    void loadEnrolled();
    void setHint(const QString &h) { m_hint = h; emit progressChanged(); }
    void failed(const QString &message);

    QString m_device, m_name, m_hint;
    QStringList m_enrolled;
    Mode m_mode = Idle;
    bool m_claimed = false, m_started = false;
    QString m_lastFailure;
    QElapsedTimer m_sinceFailure;                // zajęty czytnik: nie pytamy co chwilę ani nie zaśmiecamy dziennika
    quint64 m_turn = 0;                          // odpowiedzi z przerwanej próby są pomijane
    int m_stage = 0, m_stages = 5;
};
