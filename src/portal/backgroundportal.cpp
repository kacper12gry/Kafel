#include "backgroundportal.h"

#include "../securitycontext.h"

#include <QDBusConnection>
#include <QDir>
#include <QFile>
#include <QRegularExpression>
#include <QtWaylandCompositor/QWaylandClient>

#include <algorithm>

namespace {
constexpr int kAnswerMs = 20000;        // powiadomienie znika wcześniej; bez odpowiedzi program działa dalej (Once)

QString readAll(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
}
}

BackgroundPortal::BackgroundPortal(QObject *dbusHost, QObject *parent) : QObject(parent)
{
    // Okno znika też na chwilę (ekran powitalny → główne okno, program właśnie się kończy) – pytanie dopiero po 10 s.
    // Po starcie Kafla, także po awarii, programy dopiero otwierają okna.
    const int test = qEnvironmentVariableIntValue("KAFEL_TEST_BACKGROUND_MS");
    m_grace = test > 0 ? test : 10000;
    m_startup = test > 0 ? test : 60000;
    m_clock.start();
    m_later.setSingleShot(true);
    connect(&m_later, &QTimer::timeout, this, [this] { m_closed.removeIf([this](QHash<QString, qint64>::iterator it) { return m_clock.elapsed() - it.value() >= m_grace; }); changed(); });
    m_later.start(int(m_startup));
    new BackgroundAdaptor(dbusHost, this);
}

QString BackgroundPortal::flatpakFromCgroup(const QString &cgroup)
{
    static const QRegularExpression re(QStringLiteral("/app-flatpak-([^/]+)-\\d+\\.scope"));
    return re.match(cgroup).captured(1).replace(QLatin1String("\\x2d"), QLatin1String("-"));
}

bool BackgroundPortal::mayUseX11(const QString &info)
{
    static const QRegularExpression re(QStringLiteral("^sockets=(.*)$"), QRegularExpression::MultilineOption);
    const QRegularExpressionMatch m = re.match(info);
    if (!m.hasMatch()) return true;                                    // nie wiadomo
    const QStringList sockets = m.captured(1).split(QLatin1Char(';'));
    return sockets.contains(QLatin1String("x11")) || sockets.contains(QLatin1String("fallback-x11"));
}

void BackgroundPortal::setWindows(const QVariantList &clients, int active)
{
    QHash<QString, State> open;
    bool x11 = false;
    for (int i = 0; i < clients.size(); ++i) {
        auto *client = qobject_cast<QWaylandClient *>(clients.at(i).value<QObject *>());
        if (!client) continue;
        SecurityContextManager::Sandbox box;
        QString app;
        if (SecurityContextManager::sandboxed(client->client(), &box)) app = box.appId;
        else {
            // starszy Flatpak bez własnego gniazda; okna X11 należą do xwayland-satellite
            const QString proc = QStringLiteral("/proc/%1/").arg(client->processId());
            app = flatpakFromCgroup(readAll(proc + QStringLiteral("cgroup")));
            x11 = x11 || readAll(proc + QStringLiteral("comm")).startsWith(QLatin1String("xwayland"), Qt::CaseInsensitive);
        }
        if (app.isEmpty()) continue;
        open[app] = std::max(open.value(app, Running), i == active ? Active : Running);
    }
    if (open == m_open && x11 == m_x11) return;
    const qint64 now = m_clock.elapsed();
    bool gone = m_x11 && !x11;
    for (auto it = m_open.cbegin(); it != m_open.cend(); ++it)
        if (!open.contains(it.key())) { m_closed.insert(it.key(), now); gone = true; }
    bool news = false;
    for (auto it = open.cbegin(); it != open.cend(); ++it) {
        m_closed.remove(it.key());
        news = news || m_open.value(it.key(), Background) != it.value();
    }
    m_open = open;
    m_x11 = x11;
    if (gone) m_later.start(int(std::max(m_grace, m_startup - now)) + 50);
    // program znowu ma okno: pytanie bez sensu
    QStringList stale;
    for (auto it = m_questions.cbegin(); it != m_questions.cend(); ++it)
        if (open.contains(it->app)) stale << it.key();
    for (const QString &handle : std::as_const(stale)) answer(handle, Once);
    if (news) changed();
}

void BackgroundPortal::changed() { emit statesChanged(); }

QVariantMap BackgroundPortal::states() const
{
    QVariantMap out;
    const qint64 now = m_clock.elapsed();
    if (m_x11 || now < m_startup) {
        const QDir dir(qEnvironmentVariable("XDG_RUNTIME_DIR") + QStringLiteral("/.flatpak"));
        static const QRegularExpression name(QStringLiteral("^name=(.+)$"), QRegularExpression::MultilineOption);
        for (const QString &id : dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            const QString info = readAll(dir.filePath(id + QStringLiteral("/info")));
            const QString app = name.match(info).captured(1).trimmed();
            if (!app.isEmpty() && (now < m_startup || mayUseX11(info))) out.insert(app, uint(Running));
        }
    }
    for (auto it = m_closed.cbegin(); it != m_closed.cend(); ++it)
        if (now - it.value() < m_grace) out.insert(it.key(), uint(Running));
    for (auto it = m_open.cbegin(); it != m_open.cend(); ++it) out.insert(it.key(), uint(it.value()));
    return out;                                                        // pozostałe portal uważa za działające w tle
}

void BackgroundPortal::ask(const QString &handle, const QString &app, const QString &name, const QDBusMessage &message)
{
    message.setDelayedReply(true);
    m_questions.insert(handle, { app, message });
    auto *host = new QObject(this);
    host->setObjectName(handle);
    new BackgroundRequestAdaptor(host, this, handle);
    QDBusConnection::sessionBus().registerObject(handle, host, QDBusConnection::ExportAdaptors);
    if (m_open.contains(app)) { answer(handle, Once); return; }        // okno otwarte, zanim pytanie doszło
    qInfo("kafel: %s działa bez okna – pytanie", qUtf8Printable(app));
    QTimer::singleShot(kAnswerMs, host, [this, handle] { answer(handle, Once); });
    emit asked(handle, app, name);
}

void BackgroundPortal::answer(const QString &handle, Answer result)
{
    const auto it = m_questions.constFind(handle);
    if (it == m_questions.constEnd()) return;
    const Question q = *it;
    m_questions.erase(it);
    QDBusConnection::sessionBus().send(q.message.createReply({ QVariant(0u), QVariant(QVariantMap { { QStringLiteral("result"), uint(result) } }) }));
    QDBusConnection::sessionBus().unregisterObject(handle);
    if (QObject *host = findChild<QObject *>(handle, Qt::FindDirectChildrenOnly)) host->deleteLater();
    if (result != Once) qInfo("kafel: %s w tle: %s", qUtf8Printable(q.app), result == Allow ? "wolno" : "nie wolno");    // bez tłumaczenia
    emit withdrawn(handle);
}

BackgroundAdaptor::BackgroundAdaptor(QObject *host, BackgroundPortal *portal) : QDBusAbstractAdaptor(host), m_portal(portal)
{
    connect(portal, &BackgroundPortal::statesChanged, this, &BackgroundAdaptor::RunningApplicationsChanged);
}

QVariantMap BackgroundAdaptor::GetAppState() { return m_portal->states(); }

uint BackgroundAdaptor::NotifyBackground(const QDBusObjectPath &handle, const QString &app_id, const QString &name,
                                         const QDBusMessage &message, QVariantMap &)
{
    m_portal->ask(handle.path(), app_id, name, message);
    return 0;
}

// Wycofane z portalu: od wersji 1.20 wpis autostartu zapisuje sam xdg-desktop-portal
bool BackgroundAdaptor::EnableAutostart(const QString &, bool, const QStringList &, uint) { return false; }
