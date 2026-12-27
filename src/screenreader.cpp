#include "screenreader.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMetaType>
#include <QDBusServiceWatcher>
#include <QDateTime>
#include <QDir>
#include <QStandardPaths>

namespace {
const QString kManager = QStringLiteral("org.freedesktop.a11y.Manager"), kPath = QStringLiteral("/org/freedesktop/a11y/Manager");
const QString kMonitor = QStringLiteral("org.freedesktop.a11y.KeyboardMonitor");
const QString kKeysOwner = QStringLiteral("org.gnome.Orca.KeyboardMonitor");       // nazwa, którą Orca bierze, zanim poprosi o klawisze
const QString kReader = QStringLiteral("org.gnome.Orca.Service"), kReaderPath = QStringLiteral("/org/gnome/Orca/Service");
}

QDBusArgument &operator<<(QDBusArgument &a, const ReaderStroke &s) { a.beginStructure(); a << s.sym << s.mods; a.endStructure(); return a; }
const QDBusArgument &operator>>(const QDBusArgument &a, ReaderStroke &s) { a.beginStructure(); a >> s.sym >> s.mods; a.endStructure(); return a; }

void KeyboardMonitorAdaptor::SetKeyGrabs(const QList<uint> &modifiers, const QList<ReaderStroke> &keystrokes, const QDBusMessage &m)
{
    if (!m_r->allowed(m)) return;
    ReaderKeys::Client &c = m_r->m_keys.client(m.service());
    c.modifiers = modifiers;
    c.strokes.clear();
    for (const ReaderStroke &s : keystrokes) c.strokes.append({ s.sym, s.mods });
}

ScreenReader *ScreenReader::instance() { static auto *self = new ScreenReader; return self; }

ScreenReader::ScreenReader(QObject *parent) : QObject(parent)
{
    qDBusRegisterMetaType<ReaderStroke>();
    qDBusRegisterMetaType<QList<ReaderStroke>>();
    qDBusRegisterMetaType<QList<uint>>();
    m_clock.start();
    m_retry.setSingleShot(true);
    connect(&m_retry, &QTimer::timeout, this, &ScreenReader::launch);
    m_keys.send = [](const QString &client, const ReaderKeys::Event &e) {
        QDBusMessage s = QDBusMessage::createTargetedSignal(client, kPath, kMonitor, QStringLiteral("KeyEvent"));
        s << !e.pressed << e.state << e.sym << e.unichar << QVariant::fromValue(ushort(e.code));
        QDBusConnection::sessionBus().send(s);
    };
    new KeyboardMonitorAdaptor(this);
}

ScreenReader::~ScreenReader() { shutdown(); }

bool ScreenReader::installed() { return !QStandardPaths::findExecutable(QStringLiteral("orca")).isEmpty(); }

// Wszystkie klawisze sesji: tylko dla czytnika i tylko, gdy użytkownik go włączył (bez tego usługi w ogóle nie ma)
bool ScreenReader::allowed(const QDBusMessage &call)
{
    const QDBusConnection bus = QDBusConnection::sessionBus();
    if (m_wanted && bus.interface()->serviceOwner(kKeysOwner).value() == call.service()) {
        m_clients->addWatchedService(call.service());
        return true;
    }
    call.setDelayedReply(true);
    bus.send(call.createErrorReply(QDBusError::AccessDenied, QStringLiteral("Only the screen reader may use this interface")));
    return false;
}

void ScreenReader::setWanted(bool on)
{
    if (on == m_wanted) return;
    m_wanted = on;
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!on) {
        m_retry.stop();
        if (!m_foreign) stopReader();
        if (m_reader) { bus.unregisterService(kManager); bus.unregisterObject(kPath); }
        delete std::exchange(m_clients, nullptr);
        delete std::exchange(m_reader, nullptr);
        m_keys = [&] { ReaderKeys k; k.send = m_keys.send; k.setSecret(m_secret); return k; }();
        setSpeaking(false);
        return;
    }
    if (!installed()) { m_wanted = false; emit missing(); return; }
    if (bus.isConnected()) {
        m_clients = new QDBusServiceWatcher(this);
        m_clients->setConnection(bus);
        m_clients->setWatchMode(QDBusServiceWatcher::WatchForUnregistration);
        connect(m_clients, &QDBusServiceWatcher::serviceUnregistered, this, [this](const QString &name) { m_keys.remove(name); m_clients->removeWatchedService(name); });
        m_reader = new QDBusServiceWatcher(kReader, bus, QDBusServiceWatcher::WatchForOwnerChange, this);
        connect(m_reader, &QDBusServiceWatcher::serviceOwnerChanged, this, [this](const QString &, const QString &, const QString &owner) { setSpeaking(!owner.isEmpty()); });
        bus.registerObject(kPath, this, QDBusConnection::ExportAdaptors);
        // Kafel w oknie innego pulpitu: czytnika uruchamia i zamyka tamten pulpit, my tylko mówimy przez niego
        m_foreign = !bus.registerService(kManager);
        if (m_foreign) { setSpeaking(bus.interface()->isServiceRegistered(kReader)); return; }
        // Orca z poprzedniego Kafla (awaria) nie zna tej usługi – ma się skończyć, zanim ruszy nowa
        if (bus.interface()->isServiceRegistered(kReader)) { stopReader(); m_retry.start(1500); return; }
    }
    launch();
}

void ScreenReader::launch()
{
    if (!m_wanted || m_process) return;
    m_starts.append(m_clock.elapsed());
    m_process = new QProcess(this);
    m_process->setProcessEnvironment(environment ? environment() : QProcessEnvironment::systemEnvironment());
    m_process->setWorkingDirectory(QDir::homePath());
    m_process->setStandardInputFile(QProcess::nullDevice());
    m_process->setStandardOutputFile(QProcess::nullDevice());
    m_process->setStandardErrorFile(QProcess::nullDevice());
    connect(m_process, &QProcess::finished, this, &ScreenReader::finished);
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) { if (e == QProcess::FailedToStart) finished(); });
    m_process->start(QStringLiteral("orca"), QStringList());
    qInfo("kafel: czytnik ekranu uruchomiony");      // bez tłumaczenia
}

void ScreenReader::finished()
{
    if (!m_process) return;
    m_process->deleteLater();
    m_process = nullptr;
    if (!m_wanted) return;
    // padł: jeszcze raz, ale nie w kółko
    const qint64 now = m_clock.elapsed();
    m_starts.removeIf([now](qint64 t) { return now - t > 60000; });
    if (m_starts.size() >= 4) { qWarning("kafel: czytnik ekranu kończy się od razu – nie uruchamiam go ponownie"); emit failed(); return; }       // bez tłumaczenia
    m_retry.start(1000);
}

void ScreenReader::stopReader()
{
    if (m_process) {
        QProcess *p = std::exchange(m_process, nullptr);
        p->disconnect(this);
        connect(p, &QProcess::finished, p, &QObject::deleteLater);
        p->terminate();
        QTimer::singleShot(3000, p, &QProcess::kill);
    } else {
        QDBusConnection::sessionBus().send(QDBusMessage::createMethodCall(kReader, kReaderPath, kReader, QStringLiteral("Quit")));
    }
    m_starts.clear();
}

void ScreenReader::shutdown()
{
    m_wanted = false;
    m_retry.stop();
    if (!m_process) return;
    m_process->disconnect(this);
    m_process->terminate();
}

void ScreenReader::setSpeaking(bool on)
{
    if (on == m_speaking) return;
    m_speaking = on;
    emit changed();
}

void ScreenReader::setSecret(bool on)
{
    if (on == m_secret) return;
    m_secret = on;
    m_keys.setSecret(on);
    emit secretChanged();
}

void ScreenReader::say(const QString &text)
{
    const QString line = text.simplified();
    if (!m_speaking || line.isEmpty()) return;
    QDBusMessage m = QDBusMessage::createMethodCall(kReader, kReaderPath, kReader, QStringLiteral("PresentMessage"));
    m << line;
    m.setAutoStartService(false);
    QDBusConnection::sessionBus().send(m);
    m_spoken = line;
    emit said();
}

bool ScreenReader::key(uint code, uint sym, uint state, const QString &text, bool pressed, bool repeat)
{
    if (m_keys.idle()) return false;
    const uint unichar = text.isEmpty() ? 0 : text.at(0).isHighSurrogate() && text.size() > 1 ? QChar::surrogateToUcs4(text.at(0), text.at(1)) : text.at(0).unicode();
    if (!m_keys.key({ code, sym, state, unichar, pressed, repeat }, m_clock.elapsed())) return false;
    emit activity();
    return true;
}
