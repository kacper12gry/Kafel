#include "fingerprint.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusVariant>

namespace {
const QString kService = QStringLiteral("net.reactivated.Fprint");
const QString kDevice = QStringLiteral("net.reactivated.Fprint.Device");
}

Fingerprint::Fingerprint(QObject *parent) : QObject(parent) { refresh(); }

Fingerprint::~Fingerprint() { stop(); }

QStringList Fingerprint::fingers()
{
    return { QStringLiteral("right-index-finger"), QStringLiteral("left-index-finger"), QStringLiteral("right-thumb"), QStringLiteral("left-thumb"),
             QStringLiteral("right-middle-finger"), QStringLiteral("left-middle-finger"), QStringLiteral("right-ring-finger"), QStringLiteral("left-ring-finger"),
             QStringLiteral("right-little-finger"), QStringLiteral("left-little-finger") };
}

QString Fingerprint::label(const QString &finger)
{
    const QString hand = finger.startsWith(QLatin1String("left")) ? QStringLiteral("lewy") : QStringLiteral("prawy");
    static const std::pair<const char *, const char *> names[] = { { "thumb", "kciuk" }, { "index", "palec wskazujący" }, { "middle", "palec środkowy" },
                                                                    { "ring", "palec serdeczny" }, { "little", "mały palec" } };
    for (const auto &[id, pl] : names)
        if (finger.contains(QLatin1String(id))) return hand + QLatin1Char(' ') + QString::fromUtf8(pl);
    return finger;
}

QString Fingerprint::statusHint(const QString &s)
{
    if (s.endsWith(QLatin1String("stage-passed"))) return QStringLiteral("Dobrze. Unieś palec i przyłóż go jeszcze raz.");
    if (s.endsWith(QLatin1String("swipe-too-short"))) return QStringLiteral("Za krótko. Przesuń palec wolniej, przez cały czytnik.");
    if (s.endsWith(QLatin1String("finger-not-centered"))) return QStringLiteral("Przyłóż środek opuszki palca.");
    if (s.endsWith(QLatin1String("remove-and-retry"))) return QStringLiteral("Unieś palec i spróbuj jeszcze raz.");
    if (s.endsWith(QLatin1String("retry-scan"))) return QStringLiteral("Nie udało się odczytać palca. Spróbuj jeszcze raz.");
    if (s.endsWith(QLatin1String("data-full"))) return QStringLiteral("Pamięć czytnika jest pełna. Usuń dodane odciski i spróbuj ponownie.");
    if (s.endsWith(QLatin1String("duplicate"))) return QStringLiteral("Ten palec jest już dodany.");
    if (s.endsWith(QLatin1String("disconnected"))) return QStringLiteral("Czytnik został odłączony.");
    return QStringLiteral("Czytnik zgłosił błąd. Spróbuj ponownie.");
}

void Fingerprint::call(const QString &method, const QVariantList &args, const std::function<void(const QDBusMessage &)> &ok,
                       const std::function<void(const QString &, const QString &)> &fail)
{
    auto m = QDBusMessage::createMethodCall(kService, m_device, kDevice, method);
    m.setArguments(args);
    m.setInteractiveAuthorizationAllowed(true);
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(m, 5 * 60 * 1000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [ok, fail](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        if (w->isError()) { if (fail) fail(w->error().name(), w->error().message()); }
        else if (ok) ok(w->reply());
    });
}

void Fingerprint::refresh()
{
    auto bus = QDBusConnection::systemBus();
    if (!bus.isConnected()) return;
    // fprintd uruchamia się na żądanie; bez czytnika albo bez pakietu dostajemy błąd
    auto m = QDBusMessage::createMethodCall(kService, QStringLiteral("/net/reactivated/Fprint/Manager"), QStringLiteral("net.reactivated.Fprint.Manager"), QStringLiteral("GetDefaultDevice"));
    auto *w = new QDBusPendingCallWatcher(bus.asyncCall(m), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        const QString dev = w->isError() ? QString() : w->reply().arguments().value(0).value<QDBusObjectPath>().path();
        if (dev.isEmpty()) {
            if (m_device.isEmpty()) return;
            m_device.clear(); m_enrolled.clear();
            emit changed();
            return;
        }
        if (dev != m_device) {
            auto bus = QDBusConnection::systemBus();
            if (!m_device.isEmpty()) {
                bus.disconnect(kService, m_device, kDevice, QStringLiteral("EnrollStatus"), this, SLOT(onEnrollStatus(QString,bool)));
                bus.disconnect(kService, m_device, kDevice, QStringLiteral("VerifyStatus"), this, SLOT(onVerifyStatus(QString,bool)));
            }
            m_device = dev;
            bus.connect(kService, dev, kDevice, QStringLiteral("EnrollStatus"), this, SLOT(onEnrollStatus(QString,bool)));
            bus.connect(kService, dev, kDevice, QStringLiteral("VerifyStatus"), this, SLOT(onVerifyStatus(QString,bool)));
        }
        auto p = QDBusMessage::createMethodCall(kService, dev, QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("Get"));
        p << kDevice << QStringLiteral("name");
        auto *n = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(p), this);
        connect(n, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *n) {
            n->deleteLater();
            if (!n->isError()) { m_name = n->reply().arguments().value(0).value<QDBusVariant>().variant().toString(); emit changed(); }
        });
        loadEnrolled();
    });
}

void Fingerprint::loadEnrolled()
{
    if (m_device.isEmpty()) return;
    const auto set = [this](const QStringList &l) { m_enrolled = l; emit changed(); };
    // brak odcisków to też błąd (NoEnrolledPrints)
    call(QStringLiteral("ListEnrolledFingers"), { QString() }, [set](const QDBusMessage &r) { set(r.arguments().value(0).toStringList()); },
         [set](const QString &, const QString &) { set({}); });
}

void Fingerprint::claim(Mode mode, const std::function<void()> &then)
{
    m_mode = mode;
    const quint64 turn = ++m_turn;
    call(QStringLiteral("Claim"), { QString() }, [this, turn, then](const QDBusMessage &) {
        if (turn != m_turn) { if (m_mode == Idle) call(QStringLiteral("Release"), {}, {}, {}); return; }       // przerwane w międzyczasie
        m_claimed = true;
        then();
    }, [this, turn](const QString &name, const QString &message) {
        if (turn != m_turn) return;
        failed(name.endsWith(QLatin1String("AlreadyInUse")) ? QStringLiteral("Czytnika używa teraz inny program.")
               : name.endsWith(QLatin1String("PermissionDenied")) ? QStringLiteral("Brak zgody na użycie czytnika.") : message);
    });
}

void Fingerprint::release()
{
    if (m_claimed) {
        if (m_started) call(m_mode == Enroll ? QStringLiteral("EnrollStop") : QStringLiteral("VerifyStop"), {}, {}, {});
        call(QStringLiteral("Release"), {}, {}, {});
    }
    const bool was = verifying();
    m_claimed = m_started = false;
    m_mode = Idle;
    ++m_turn;
    if (was) emit verifyingChanged();
}

void Fingerprint::failed(const QString &message)
{
    const Mode mode = m_mode;
    release();
    setHint({});
    if (mode == Enroll) emit enrollFinished(false, message);
    else if (mode == Remove) emit removed(false, message);
    else if (mode == Verify) {
        if (message != m_lastFailure) qInfo("kafel: czytnik palców nie sprawdza: %s", qPrintable(message));
        m_lastFailure = message;
        m_sinceFailure.start();
    }
}

void Fingerprint::stop()
{
    if (m_mode == Idle || m_mode == Remove) return;
    release();
    setHint({});
}

// ---------- dodawanie i usuwanie ----------
void Fingerprint::enroll(const QString &finger)
{
    if (!available() || m_mode != Idle || !fingers().contains(finger)) return;
    m_stage = 0;
    claim(Enroll, [this, finger] {
        const quint64 turn = m_turn;
        auto p = QDBusMessage::createMethodCall(kService, m_device, QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("Get"));
        p << kDevice << QStringLiteral("num-enroll-stages");        // znane dopiero po zajęciu czytnika
        auto *n = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(p), this);
        connect(n, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *n) {
            n->deleteLater();
            const int c = n->isError() ? 0 : n->reply().arguments().value(0).value<QDBusVariant>().variant().toInt();
            if (c > 0) { m_stages = c; emit progressChanged(); }
        });
        call(QStringLiteral("EnrollStart"), { finger }, [this, turn](const QDBusMessage &) {
            if (turn != m_turn) return;
            m_started = true;
            setHint(QStringLiteral("Przyłóż palec do czytnika."));
        }, [this, turn](const QString &, const QString &e) { if (turn == m_turn) failed(e); });
    });
    emit progressChanged();
}

void Fingerprint::onEnrollStatus(const QString &status, bool done)
{
    if (m_mode != Enroll) return;
    if (status == QLatin1String("enroll-completed")) {
        m_stage = m_stages;
        release();
        setHint({});
        loadEnrolled();
        emit enrollFinished(true, {});
        return;
    }
    if (done) { failed(status == QLatin1String("enroll-failed") ? QStringLiteral("Nie udało się dodać odcisku. Spróbuj ponownie.") : statusHint(status)); return; }
    if (status == QLatin1String("enroll-stage-passed")) m_stage = qMin(m_stage + 1, m_stages);
    setHint(statusHint(status));
}

void Fingerprint::removeAll()
{
    if (!available() || m_mode != Idle) return;
    claim(Remove, [this] {
        call(QStringLiteral("DeleteEnrolledFingers2"), {}, [this](const QDBusMessage &) {
            release();
            loadEnrolled();
            emit removed(true, {});
        }, [this](const QString &, const QString &e) { failed(e); });
    });
}

// ---------- odblokowanie ----------
void Fingerprint::verify()
{
    if (!available() || m_enrolled.isEmpty() || m_mode != Idle || (m_sinceFailure.isValid() && m_sinceFailure.elapsed() < 5000)) return;
    claim(Verify, [this] { onVerifyStatus(QString(), true); });
}

void Fingerprint::onVerifyStatus(const QString &status, bool done)
{
    if (m_mode != Verify || !m_claimed) return;
    if (status == QLatin1String("verify-match")) { release(); setHint({}); emit matched(); return; }
    if (status.endsWith(QLatin1String("disconnected"))) { failed(statusHint(status)); return; }
    if (status == QLatin1String("verify-no-match")) emit rejected();
    else if (!status.isEmpty()) setHint(statusHint(status));
    if (!done || m_mode != Verify) return;                   // rejected() mogło zakończyć sprawdzanie
    // następny palec: poprzednie sprawdzanie trzeba zamknąć, zanim zacznie się nowe
    const quint64 turn = m_turn;
    const auto start = [this, turn] {
        if (turn != m_turn) return;
        call(QStringLiteral("VerifyStart"), { QStringLiteral("any") }, [this, turn](const QDBusMessage &) {
            if (turn != m_turn) return;
            const bool was = m_started;
            m_started = true;
            if (!was) emit verifyingChanged();
        }, [this, turn](const QString &, const QString &e) { if (turn == m_turn) failed(e); });
    };
    if (status.isEmpty()) start();
    else call(QStringLiteral("VerifyStop"), {}, [start](const QDBusMessage &) { start(); }, [this, turn](const QString &, const QString &e) { if (turn == m_turn) failed(e); });
}
