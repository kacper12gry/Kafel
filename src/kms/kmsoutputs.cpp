#include "kmsoutputs.h"
#include "kms.h"

#include <QDBusConnection>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QPointer>
#include <QScreen>

KmsOutputs::KmsOutputs(QObject *parent) : QObject(parent)
{
    m_check.setInterval(100);
    connect(&m_check, &QTimer::timeout, this, &KmsOutputs::check);
    m_revert.setSingleShot(true);
    m_revert.setInterval(20000);
    connect(&m_revert, &QTimer::timeout, this, &KmsOutputs::Revert);
    connect(qApp, &QGuiApplication::screenAdded, this, [this](QScreen *s) {
        // po oknie nowego ekranu (Main.qml tworzy je w odpowiedzi na ten sam sygnał)
        QTimer::singleShot(1500, this, [this, s = QPointer<QScreen>(s)] { if (s) replugged(s); });
    });
}

bool KmsOutputs::start()
{
    auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) return false;
    bus.registerService(QStringLiteral("org.kafel.Shell"));
    bus.registerObject(QStringLiteral("/org/kafel/Output"), this, QDBusConnection::ExportAllSlots | QDBusConnection::ExportAllSignals);
    return true;
}

QString KmsOutputs::Describe() const
{
    return QString::fromUtf8(QJsonDocument(Kms::describeOutputs()).toJson(QJsonDocument::Compact));
}

bool KmsOutputs::SetMode(const QString &head, int width, int height, double hz, bool)
{
    if (head.isEmpty() || width <= 0 || height <= 0) return false;
    if (m_check.isActive()) return false;                       // poprzednia zmiana jeszcze trwa
    if (m_revert.isActive()) Confirm();                         // nowy wybór = poprzedni przyjęty
    QScreen *screen = Kms::software() ? nullptr : Kms::screenNamed(head);
    if (!screen) {
        qInfo("kafel: KMS: tryb %s %dx%d@%.2f zapisany – zostanie użyty po ponownym zalogowaniu", qPrintable(head), width, height, hz);
        emit modeConfirmed(head, width, height, hz);            // zapis w system.json (main)
        return true;
    }
    const int mode = Kms::findMode(screen, width, height, hz);
    if (mode < 0 || !Kms::showing()) return false;
    m_previous = Kms::currentMode(screen);
    if (mode == m_previous) return true;
    qInfo("kafel: KMS: zmiana trybu %s na %dx%d@%.2f", qPrintable(head), width, height, hz);
    m_head = head;
    m_new = { width, height, hz };
    if (calledFromDBus()) { m_request = message(); setDelayedReply(true); }
    if (!Kms::setMode(screen, mode)) { m_head.clear(); answer(false); return false; }
    m_checks = 0;
    m_check.start();
    return true;
}

void KmsOutputs::answer(bool ok)
{
    if (m_request.type() != QDBusMessage::InvalidMessage) QDBusConnection::sessionBus().send(m_request.createReply(ok));
    m_request = QDBusMessage();
}

void KmsOutputs::check()
{
    QScreen *screen = Kms::screenNamed(m_head);
    if (screen && Kms::showing() && Kms::modeOnScreen(screen)) {
        m_check.stop();
        qInfo("kafel: KMS: %s pokazuje %dx%d@%.2f – czekam na potwierdzenie", qPrintable(m_head), m_new.w, m_new.h, m_new.hz);
        m_revert.start();
        answer(true);
    } else if (!screen || ++m_checks >= 30) {
        m_check.stop();
        qWarning("kafel: KMS: karta nie przyjęła trybu %s %dx%d@%.2f – wraca poprzedni", qPrintable(m_head), m_new.w, m_new.h, m_new.hz);
        Revert();
        answer(false);
    }
}

void KmsOutputs::Confirm()
{
    if (!m_revert.isActive()) return;
    m_revert.stop();
    m_confirmed.insert(m_head, m_new);
    emit modeConfirmed(m_head, m_new.w, m_new.h, m_new.hz);
    m_head.clear();
}

void KmsOutputs::Revert()
{
    if (m_head.isEmpty()) return;
    m_revert.stop();
    if (m_check.isActive()) { m_check.stop(); answer(false); }
    QScreen *screen = Kms::screenNamed(m_head);                  // monitor mógł zostać w tym czasie odłączony
    if (screen && m_previous >= 0 && Kms::currentMode(screen) != m_previous) {
        qInfo("kafel: KMS: przywracam poprzedni tryb %s", qPrintable(m_head));
        Kms::setMode(screen, m_previous);
    }
    m_head.clear();
}

void KmsOutputs::replugged(QScreen *screen)
{
    for (auto it = m_confirmed.cbegin(); it != m_confirmed.cend(); ++it) {
        if (Kms::screenNamed(it.key()) != screen || m_head == it.key()) continue;
        const int mode = Kms::findMode(screen, it->w, it->h, it->hz);
        if (mode >= 0 && mode != Kms::currentMode(screen)) Kms::setMode(screen, mode);
    }
}
