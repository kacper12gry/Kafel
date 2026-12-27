#include "desktopfiles.h"
#include "launcher.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QStandardPaths>

DesktopFiles::DesktopFiles(Launcher *launcher, QObject *parent) : QObject(parent), m_launcher(launcher)
{
    m_again.setSingleShot(true);
    m_again.setInterval(1000);
    connect(&m_again, &QTimer::timeout, this, &DesktopFiles::start);
}

DesktopFiles::~DesktopFiles() { stop(); }

QString DesktopFiles::program()
{
    if (const QString p = qEnvironmentVariable("KAFEL_PLIKI"); !p.isEmpty()) return p;      // próby i testy; „-” = bez ikon
    const QString local = QCoreApplication::applicationDirPath() + QStringLiteral("/kafel-pliki");
    return QFileInfo(local).isExecutable() ? local : QStandardPaths::findExecutable(QStringLiteral("kafel-pliki"));
}

void DesktopFiles::setWanted(bool on)
{
    if (on == m_wanted) return;
    m_wanted = on;
    m_failures = 0;
    if (on) start(); else stop();
}

void DesktopFiles::start()
{
    const QString exe = program();
    if (m_process || !m_wanted || !QFileInfo(exe).isExecutable()) return;
    QProcessEnvironment env = m_launcher->clientEnvironment();
    env.remove(QStringLiteral("QT_WAYLAND_RECONNECT"));         // po awarii Kafla następny uruchamia własny pulpit
    m_process = new QProcess;                                   // bez rodzica: patrz stop()
    m_process->setProcessEnvironment(env);
    m_process->setWorkingDirectory(QDir::homePath());
    m_process->setProcessChannelMode(QProcess::ForwardedErrorChannel);
    connect(m_process, &QProcess::readyReadStandardOutput, this, &DesktopFiles::read);
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e != QProcess::FailedToStart) return;
        qWarning("kafel: nie udało się uruchomić plików pulpitu");
        m_process->deleteLater();
        m_process = nullptr;
    });
    connect(m_process, &QProcess::finished, this, [this](int code) {
        m_process->deleteLater();
        m_process = nullptr;
        setFront(false);
        if (!m_wanted || code == 3) return;                     // 3: konto nie ma katalogu Pulpit
        m_failures = m_ran.elapsed() > 60000 ? 1 : m_failures + 1;
        if (m_failures > 3) { qWarning("kafel: pliki pulpitu kończą się od razu (kod %d) – pulpit bez ikon", code); return; }
        m_again.start();
    });
    m_ran.start();
    m_process->start(exe, { QStringLiteral("--desktop") });
}

// Zamknięte wejście = koniec: proces kończy się sam, po trwającym kopiowaniu. Destruktor QProcess by go zabił, więc obiekt
// zostaje, aż proces się skończy (przy wyjściu z Kafla – zostaje).
void DesktopFiles::stop()
{
    m_again.stop();
    setFront(false);
    if (!m_process) return;
    QProcess *p = m_process;
    m_process = nullptr;
    p->disconnect(this);
    connect(p, &QProcess::finished, p, &QObject::deleteLater);
    p->closeWriteChannel();
}

bool DesktopFiles::owns(qint64 pid) const { return m_process && pid > 0 && pid == m_process->processId(); }

void DesktopFiles::send(const QVariantMap &message)
{
    if (m_process) m_process->write(QJsonDocument(QJsonObject::fromVariantMap(message)).toJson(QJsonDocument::Compact) + '\n');
}

void DesktopFiles::read()
{
    while (m_process && m_process->canReadLine()) {
        const QJsonObject o = QJsonDocument::fromJson(m_process->readLine()).object();
        if (o.contains(QLatin1String("front"))) setFront(o.value(QLatin1String("front")).toBool());
        if (o.contains(QLatin1String("menu"))) emit menuWanted(o.value(QLatin1String("menu")).toObject().toVariantMap());
    }
}

void DesktopFiles::setFront(bool on)
{
    if (on == m_front) return;
    m_front = on;
    emit frontChanged();
}
