#include "recorder.h"
#include "translator.h"
#include "cursortheme.h"
#include "distro.h"
#include "portal/framegrabber.h"
#include "recordwriter.h"
#include "screenshots.h"

#include <QCursor>
#include <QDir>
#include <QQuickItem>
#include <QQuickWindow>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QThreadPool>

static constexpr qint64 SpaceToStart = 500LL << 20, SpaceToStop = 150LL << 20;

static qint64 freeSpace()
{
    QDir dir(Recorder::folder());
    while (!dir.exists() && dir.cdUp()) {}
    const QStorageInfo info(dir.path());
    return info.isValid() ? info.bytesAvailable() : -1;
}

QString Recorder::folder()
{
    QString base = QStandardPaths::writableLocation(QStandardPaths::MoviesLocation);
    if (base.isEmpty()) base = QDir::homePath();
    return base + QLatin1Char('/') + tl("Nagrania ekranu");
}

Recorder::Recorder(QObject *parent) : QObject(parent), m_available(!RecordWriter::program().isEmpty())
{
    connect(&m_cursorTimer, &QTimer::timeout, this, &Recorder::updateCursor);
    m_clock.setInterval(250);
    connect(&m_clock, &QTimer::timeout, this, [this] {
        const int s = int((m_before + m_elapsed.elapsed()) / 1000);
        if (s == m_seconds) return;
        m_seconds = s;
        emit secondsChanged();
        if (s % 5 == 0) checkSpace();
    });
}

Recorder::~Recorder()
{
    delete m_grabber;
    delete m_writer;                                    // czeka na domknięcie pliku
    QThreadPool::globalInstance()->waitForDone(3000);
}

QString Recorder::installCommand() const { return Distro::installCommand({ QStringLiteral("ffmpeg") }); }

void Recorder::setState(const QString &s)
{
    if (s == m_state) return;
    m_state = s;
    emit stateChanged();
}

void Recorder::setBlocked(bool b)
{
    if (b == m_blocked) return;
    m_blocked = b;
    // także mikrofon: przy zablokowanym ekranie nic nie może nagrywać dalej po cichu
    if (b && (m_state == QLatin1String("starting") || m_state == QLatin1String("recording") || m_state == QLatin1String("paused"))) { m_note = tl("Ekran został zablokowany."); stop(); }
    emit blockedChanged();
}

void Recorder::prepare(int fps)
{
    const bool now = !RecordWriter::program().isEmpty();
    if (now != m_available) { m_available = now; emit availableChanged(); }
    auto *w = qobject_cast<QQuickWindow *>(Screenshots::instance()->shell());
    if (!m_available || !w) return;
    const QSize size = RecordWriter::canvas((QSizeF(w->size()) * w->devicePixelRatio()).toSize());
    QThreadPool::globalInstance()->start([size, fps] { RecordWriter::encoderFor(size, fps); });
}

void Recorder::pick(const QString &kind)
{
    Screenshots::instance()->pickTarget(kind, [this, kind](const QVariantMap &r) {
        if (r.value(QStringLiteral("cancelled")).toBool()) { emit pickCancelled(); return; }
        const QRectF rect = r.value(QStringLiteral("rect")).toRectF();
        if (kind == QLatin1String("window")) emit picked({ { QStringLiteral("kind"), kind }, { QStringLiteral("window"), r.value(QStringLiteral("window")) } });
        else if (rect.isEmpty()) emit picked({ { QStringLiteral("kind"), QStringLiteral("screen") } });      // Enter: cały ekran
        else emit picked({ { QStringLiteral("kind"), kind }, { QStringLiteral("rect"), rect } });
    });
}

void Recorder::start(const QVariantMap &target, const QVariantMap &options)
{
    if (!m_state.isEmpty() || m_blocked) return;
    const auto refuse = [this](const QString &why) { emit finished(QString(), why); };
    if (const qint64 space = freeSpace(); space >= 0 && space < SpaceToStart) { refuse(tl("Za mało miejsca na dysku.")); return; }

    const QString kind = target.value(QStringLiteral("kind")).toString();
    QObject *chrome = target.value(QStringLiteral("window")).value<QObject *>();
    m_item = nullptr;
    m_area = {};
    if (kind == QLatin1String("window")) {
        m_item = chrome ? chrome->property("clientItem").value<QQuickItem *>() : nullptr;
        m_window = m_item ? m_item->window() : nullptr;
        if (!m_window) { refuse(tl("Tego okna już nie ma.")); return; }
    } else {
        const QString screen = target.value(QStringLiteral("screen")).toString();
        m_window = screen.isEmpty() ? qobject_cast<QQuickWindow *>(Screenshots::instance()->shell()) : Screenshots::instance()->screenNamed(screen);
        if (!m_window) { refuse(tl("Tego ekranu już nie ma.")); return; }
        if (kind == QLatin1String("area")) {
            const QRectF r = target.value(QStringLiteral("rect")).toRectF();
            m_area = QRect(QPoint(qRound(r.left()), qRound(r.top())), QPoint(qRound(r.right()) - 1, qRound(r.bottom()) - 1)) & QRect(QPoint(0, 0), m_window->size());
            if (m_area.width() < 16 || m_area.height() < 16) { refuse(tl("Obszar jest za mały.")); return; }
        }
    }

    RecordWriter::Options o;
    o.fps = qBound(10, options.value(QStringLiteral("fps"), 30).toInt(), 60);
    o.sound = options.value(QStringLiteral("sound")).toBool();
    o.microphone = options.value(QStringLiteral("microphone")).toBool();
    o.folder = folder();
    m_cursor = options.value(QStringLiteral("cursor"), true).toBool();
    m_note.clear();
    m_seconds = 0;
    m_before = 0;
    emit secondsChanged();

    m_writer = new RecordWriter(o, this);
    connect(m_writer, &RecordWriter::started, this, [this] {
        if (m_state != QLatin1String("starting")) return;
        m_elapsed.start();
        m_clock.start();
        setState(QStringLiteral("recording"));
    });
    connect(m_writer, &RecordWriter::ended, this, [this](const QString &path, const QString &error) {
        stop();                                         // gdy skończył sam (błąd): zwolnij obraz
        m_writer->deleteLater();
        m_writer = nullptr;
        setState(QString());
        emit finished(path, error.isEmpty() ? m_note : error);
    });
    m_grabber = new FrameGrabber(m_window, m_item, this);
    m_grabber->setMaxFps(o.fps);
    if (m_item) m_grabber->setCropSource(chrome);
    else if (!m_area.isEmpty()) m_grabber->setCrop(m_area);
    // prosto z wątku renderowania: destruktor FrameGrabber czeka na trwający odczyt, a zapis żyje dłużej niż on
    connect(m_grabber, &FrameGrabber::frame, m_writer, &RecordWriter::submit, Qt::DirectConnection);
    connect(m_grabber, &FrameGrabber::sourceGone, this, [this] { m_note = tl("Okno zostało zamknięte."); stop(); });
    // okno programu wraca z odłączonego monitora na główny – nagranie idzie dalej
    if (!m_item) connect(m_window, &QObject::destroyed, m_grabber, [this] { m_note = tl("Ekran został odłączony."); stop(); });
    updateCursor();
    if (m_cursor) m_cursorTimer.start(1000 / o.fps);
    setState(QStringLiteral("starting"));
    m_writer->start();
}

void Recorder::togglePause()
{
    if (!m_writer) return;
    if (m_state == QLatin1String("recording")) {
        m_writer->setPaused(true);
        m_cursorTimer.stop();
        m_clock.stop();
        m_before += m_elapsed.elapsed();
        setState(QStringLiteral("paused"));
    } else if (m_state == QLatin1String("paused")) {
        m_writer->setPaused(false);
        updateCursor();
        if (m_cursor) m_cursorTimer.start();
        m_elapsed.start();
        m_clock.start();
        setState(QStringLiteral("recording"));
    }
}

void Recorder::stop()
{
    m_cursorTimer.stop();
    m_clock.stop();
    if (m_grabber) { m_grabber->disconnect(this); FrameGrabber *g = m_grabber; m_grabber = nullptr; delete g; }
    if (!m_writer || m_state == QLatin1String("saving")) return;
    setState(QStringLiteral("saving"));
    m_writer->finish();
}

void Recorder::checkSpace()
{
    const qint64 space = freeSpace();
    if (space >= 0 && space < SpaceToStop) { m_note = tl("Kończy się miejsce na dysku."); stop(); }
}

// Strzałka powłoki jest kursorem sprzętowym (nie ma jej w obrazie), kursor programu leży w scenie – jest, ale tylko na całym ekranie
void Recorder::updateCursor()
{
    if (m_item && m_grabber) m_window = m_grabber->window();     // okno mogło przejść na inny monitor
    if (!m_writer || !m_window) return;
    const QObject *shell = Screenshots::instance()->shell();
    const bool client = shell && shell->property("clientCursorShown").toBool();
    const bool hidden = shell && shell->property("clientCursorHidden").toBool();
    if (!m_cursor || (client && (!m_item || hidden))) { m_writer->setCursor({}, {}); return; }
    const qreal dpr = m_window->devicePixelRatio();
    QPointF at = QCursor::pos() - m_window->geometry().topLeft();
    if (m_item) at = m_item->mapFromScene(at) - QPointF(m_grabber ? m_grabber->crop().topLeft() : QPoint());
    else at -= m_area.topLeft();
    int shape = client || !shell ? int(Qt::ArrowCursor) : shell->property("effectiveCursor").toInt();
    if (shape < 0) shape = Qt::ArrowCursor;
    const int px = qMin(64, qRound(CursorTheme::baseSize() * dpr));
    const int key = shape << 8 | px;
    auto it = m_cursors.find(key);
    if (it == m_cursors.end()) {
        QImage image;
        QPoint hot;
        if (!CursorTheme::load(shape, px, &image, &hot) && !CursorTheme::load(Qt::ArrowCursor, px, &image, &hot)) return;
        it = m_cursors.insert(key, { image, hot });
    }
    m_writer->setCursor(it->first, (at * dpr).toPoint() - it->second);
}
