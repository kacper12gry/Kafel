#include "kmsoutputs.h"
#include "kms.h"
#include "../displays.h"

#include <QDBusConnection>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QPointer>
#include <QScreen>

#include <algorithm>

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
    if (ActiveScreens::isOff(screen)) {                          // zgaszony: nie ma czego sprawdzać, tryb zadziała po włączeniu
        if (const int m = Kms::findMode(screen, width, height, hz); m >= 0 && Kms::setMode(screen, m)) { emit modeConfirmed(head, width, height, hz); return true; }
        return false;
    }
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
    if (m_layoutPending) {
        m_layoutPending = false;
        emit layoutConfirmed(m_layout.order, m_layout.primary, m_layout.off, m_layout.mirror);
        return;
    }
    m_confirmed.insert(m_head, m_new);
    emit modeConfirmed(m_head, m_new.w, m_new.h, m_new.hz);
    m_head.clear();
}

void KmsOutputs::setLayout(const QStringList &order, const QString &primary, const QStringList &off, const QStringList &mirror)
{
    m_layout = { order, primary, off, mirror };
    if (!Kms::software() && !off.isEmpty()) QTimer::singleShot(1000, this, [] { if (Kms::showing()) Kms::darkenOff(); });
}

KmsOutputs::Layout KmsOutputs::currentLayout()
{
    QList<QScreen *> all = QGuiApplication::screens();
    std::sort(all.begin(), all.end(), [](QScreen *a, QScreen *b) { return a->geometry().x() < b->geometry().x(); });
    Layout l;
    for (QScreen *s : std::as_const(all)) {
        l.order << s->name();
        if (ActiveScreens::isOff(s)) l.off << s->name();
        if (ActiveScreens::isMirror(s)) l.mirror << s->name();
    }
    if (const QScreen *p = QGuiApplication::primaryScreen()) l.primary = p->name();
    return l;
}

void KmsOutputs::apply(const Layout &l)
{
    qInfo("kafel: KMS: układ ekranów: %s, główny %s, wyłączone: %s, kopie: %s", qPrintable(l.order.join(QLatin1Char(' '))), qPrintable(l.primary),
          l.off.isEmpty() ? "brak" : qPrintable(l.off.join(QLatin1Char(' '))),
          l.mirror.isEmpty() ? "brak" : qPrintable(l.mirror.join(QLatin1Char(' '))));
    Kms::holdPointer();
    // kolejno: najpierw włączone (nowy główny musi mieć okno), potem główny, na końcu wyłączone
    QStringList stay;
    for (const QString &n : ActiveScreens::off()) if (l.off.contains(n)) stay << n;
    QStringList copies;
    for (QScreen *s : QGuiApplication::screens())
        if (ActiveScreens::isMirror(s)) {
            if (l.mirror.contains(s->name())) copies << s->name();
            else Kms::abandon(s, true);               // okno kopii znika dopiero później, a ekran ma mieć jedno
        }
    ActiveScreens::setOff(stay);
    ActiveScreens::setMirrors(copies);
    emit screensChanged();
    if (QScreen *p = Kms::screenNamed(l.primary)) Kms::makePrimary(p);
    ActiveScreens::setOff(l.off);
    for (QScreen *s : QGuiApplication::screens())
        if (l.mirror.contains(s->name()) && ActiveScreens::isUsed(s) && s != QGuiApplication::primaryScreen()) Kms::abandon(s, true);
    ActiveScreens::setMirrors(l.mirror);
    emit screensChanged();
    Kms::arrange(l.order);
    Kms::scaleChanged();                        // wskaźnik i kursor sprzętowy na nowych miejscach
    // po usunięciu okna wyłączonego ekranu (deleteLater)
    QTimer::singleShot(200, this, [] { if (Kms::showing()) Kms::darkenOff(); });
}

bool KmsOutputs::SetLayout(const QStringList &order, const QString &primary, const QStringList &off, const QStringList &mirror)
{
    if (Kms::software() || !Kms::showing() || m_check.isActive() || !Kms::screenNamed(primary) || off.contains(primary) || mirror.contains(primary)) return false;
    if (m_revert.isActive()) Confirm();
    m_layoutBefore = currentLayout();
    m_layout = { order, primary, off, mirror };
    apply(m_layout);
    m_layoutPending = true;
    m_revert.start();
    return true;
}

void KmsOutputs::Revert()
{
    if (m_layoutPending) {
        m_layoutPending = false;
        m_revert.stop();
        m_layout = m_layoutBefore;
        apply(m_layout);
        return;
    }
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
    // Qt układa ekrany według konfiguracji z logowania
    if (!m_layout.order.isEmpty()) apply(m_layout);
    else {
        Kms::arrange({});                       // Qt przestawił ekrany bez zgłaszania nowej geometrii
        Kms::scaleChanged();
        if (Kms::showing()) Kms::darkenOff();
    }
}
