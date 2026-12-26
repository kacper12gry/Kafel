#include "recordwriter.h"
#include "translator.h"
#include "recordaudio.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QPainter>
#include <QStandardPaths>

#include <chrono>
#include <cstring>
#include <memory>
#include <thread>
#include <vector>

#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

namespace {

qint64 now()
{
    using namespace std::chrono;
    return duration_cast<nanoseconds>(steady_clock::now().time_since_epoch()).count();
}

// Proces ffmpeg z obrazem na wejściu 0 i dźwiękiem na 3 (gniazda, żeby po jego śmierci dostać EPIPE zamiast SIGPIPE)
struct Child {
    pid_t pid = -1;
    int video = -1, audio = -1, log = -1;

    bool start(const QStringList &arguments, bool withAudio, bool withVideo = true)
    {
        int v[2] = { -1, -1 }, a[2] = { -1, -1 };
        log = memfd_create("kafel-ffmpeg", MFD_CLOEXEC);
        if (withVideo && socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, v) < 0) return false;
        if (withAudio && socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, a) < 0) { ::close(v[0]); ::close(v[1]); return false; }
        const timeval limit { 6, 0 };                                   // zawieszony koder nie wstrzyma nas na zawsze
        const int buffer = 1 << 20;
        for (int fd : { v[0], a[0] })
            if (fd >= 0) { setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &limit, sizeof limit); setsockopt(fd, SOL_SOCKET, SO_SNDBUF, &buffer, sizeof buffer); }

        std::vector<QByteArray> bytes { "nice", "-n", "5", QFile::encodeName(RecordWriter::program()) };
        for (const QString &s : arguments) bytes.push_back(QFile::encodeName(s));
        std::vector<char *> argv;
        for (QByteArray &b : bytes) argv.push_back(b.data());
        argv.push_back(nullptr);

        posix_spawn_file_actions_t files;
        posix_spawn_file_actions_init(&files);
        if (withVideo) posix_spawn_file_actions_adddup2(&files, v[1], 0);
        else posix_spawn_file_actions_addopen(&files, 0, "/dev/null", O_RDONLY, 0);
        posix_spawn_file_actions_addopen(&files, 1, "/dev/null", O_WRONLY, 0);
        if (log >= 0) posix_spawn_file_actions_adddup2(&files, log, 2);
        if (withAudio) posix_spawn_file_actions_adddup2(&files, a[1], 3);
        posix_spawnattr_t attributes;
        posix_spawnattr_init(&attributes);
        sigset_t all, none;
        sigfillset(&all);
        sigemptyset(&none);
        posix_spawnattr_setsigdefault(&attributes, &all);
        posix_spawnattr_setsigmask(&attributes, &none);
        posix_spawnattr_setflags(&attributes, POSIX_SPAWN_SETSIGDEF | POSIX_SPAWN_SETSIGMASK | POSIX_SPAWN_SETPGROUP);
        const int error = posix_spawnp(&pid, "nice", &files, &attributes, argv.data(), environ);
        posix_spawnattr_destroy(&attributes);
        posix_spawn_file_actions_destroy(&files);
        if (v[1] >= 0) ::close(v[1]);
        if (a[1] >= 0) ::close(a[1]);
        video = v[0];
        audio = a[0];
        if (error) pid = -1;
        return !error;
    }
    static void shut(int &fd) { if (fd >= 0) ::close(fd); fd = -1; }
    // kod wyjścia; -1 = nie skończył w czasie (zabity) albo padł
    int wait(int timeoutMs)
    {
        shut(video);
        shut(audio);
        if (pid <= 0) return -1;
        int status = 0;
        const qint64 end = now() + qint64(timeoutMs) * 1000000;
        bool asked = false;
        while (waitpid(pid, &status, WNOHANG) == 0) {
            if (now() > end + (asked ? 2000000000LL : 0)) {
                kill(pid, asked ? SIGKILL : SIGTERM);
                if (asked) { waitpid(pid, &status, 0); break; }
                asked = true;
            }
            QThread::msleep(10);
        }
        pid = -1;
        return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
    }
    QString message() const
    {
        if (log < 0) return {};
        QByteArray text(4096, 0);
        const off_t size = lseek(log, 0, SEEK_END);
        const ssize_t n = pread(log, text.data(), size_t(text.size()), std::max<off_t>(0, size - text.size()));
        text.truncate(int(std::max<ssize_t>(0, n)));
        const QList<QByteArray> lines = text.trimmed().split('\n');
        return QString::fromUtf8(lines.last()).trimmed();
    }
    ~Child() { wait(3000); shut(log); }
};

bool sendAll(int fd, const char *data, qsizetype size)
{
    while (size > 0) {
        const ssize_t n = send(fd, data, size_t(size), MSG_NOSIGNAL);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return false;
        data += n;
        size -= n;
    }
    return true;
}

QStringList common() { return { QStringLiteral("-hide_banner"), QStringLiteral("-nostdin"), QStringLiteral("-loglevel"), QStringLiteral("error"), QStringLiteral("-y") }; }

QStringList words(const char *text) { return QString::fromLatin1(text).split(QLatin1Char(' '), Qt::SkipEmptyParts); }

// Od najlżejszego dla procesora; H.264 w MP4 otworzy wszystko, VP8 to wyjście awaryjne (FFmpeg bez H.264)
QList<RecordWriter::Encoder> encoders()
{
    QList<RecordWriter::Encoder> list;
    const QString mp4 = QStringLiteral("mp4"), webm = QStringLiteral("webm");
    for (const QString &card : QDir(QStringLiteral("/dev/dri")).entryList({ QStringLiteral("renderD*") }, QDir::System))
        list << RecordWriter::Encoder { QStringLiteral("h264_vaapi"), { QStringLiteral("-vaapi_device"), QStringLiteral("/dev/dri/") + card },
                                        words("-vf hwupload -c:v h264_vaapi -rc_mode CQP -qp 23"), mp4 };
    list << RecordWriter::Encoder { QStringLiteral("libx264"), {}, words("-pix_fmt yuv420p -c:v libx264 -preset veryfast -crf 21"), mp4 }
         << RecordWriter::Encoder { QStringLiteral("libopenh264"), {}, words("-pix_fmt yuv420p -c:v libopenh264 -b:v 12M"), mp4 }
         << RecordWriter::Encoder { QStringLiteral("libvpx"), {}, words("-pix_fmt yuv420p -c:v libvpx -deadline realtime -cpu-used 8 -b:v 12M -crf 12"), webm };
    if (const QString only = qEnvironmentVariable("KAFEL_RECORD_ENCODER"); !only.isEmpty())      // testy
        list.removeIf([&only](const RecordWriter::Encoder &e) { return e.name != only; });
    return list;
}

QStringList rawVideo(QSize size, int fps)
{
    return { QStringLiteral("-f"), QStringLiteral("rawvideo"), QStringLiteral("-pix_fmt"), QStringLiteral("nv12"), QStringLiteral("-s"),
             QStringLiteral("%1x%2").arg(size.width()).arg(size.height()), QStringLiteral("-framerate"), QString::number(fps),
             // opis kolorów na wejściu: jako opcja wyjścia wymusza przeliczanie, którego nie ma dla klatek w pamięci karty
             QStringLiteral("-colorspace"), QStringLiteral("bt709"), QStringLiteral("-color_primaries"), QStringLiteral("bt709"),
             QStringLiteral("-color_trc"), QStringLiteral("bt709"), QStringLiteral("-color_range"), QStringLiteral("tv"), QStringLiteral("-i") };
}

// Nagłówek MP4 dopisuje się na końcu; tryb hybrydowy (FFmpeg 7.1+) daje plik czytelny także po nagłym wyłączeniu komputera
bool hybridMp4()
{
    static const bool ok = [] {
        Child c;
        // znacznik istnieje, gdy krótki zapis z nim się udaje
        const QString file = QDir::tempPath() + QStringLiteral("/kafel-nagranie-%1.mp4").arg(getpid());
        const bool started = c.start(common() + words("-f lavfi -i color=black:s=64x64:r=30 -frames:v 1 -c:v mpeg4 -movflags +hybrid_fragmented") << file, false, false);
        const bool good = started && c.wait(5000) == 0;
        QFile::remove(file);
        return good;
    }();
    return ok;
}

} // namespace

// ---------- obraz ----------

QSize RecordWriter::canvas(QSize frame) { return QSize(std::max(16, frame.width() & ~1), std::max(16, frame.height() & ~1)); }

// BT.709, zakres ograniczony (jak filmy HD)
void RecordWriter::toNv12(const uchar *bgrx, int stride, bool bottomUp, QSize size, uchar *out)
{
    const int w = size.width(), h = size.height();
    uchar *chroma = out + qsizetype(w) * h;
    const auto row = [&](int y) { return bgrx + qsizetype(stride) * (bottomUp ? h - 1 - y : y); };
    for (int y = 0; y < h; ++y) {
        const uchar *s = row(y);
        uchar *d = out + qsizetype(w) * y;
        for (int x = 0; x < w; ++x) d[x] = uchar(((16 * s[x * 4] + 157 * s[x * 4 + 1] + 47 * s[x * 4 + 2] + 128) >> 8) + 16);
    }
    for (int y = 0; y < h; y += 2) {
        const uchar *s = row(y), *t = row(y + 1);
        uchar *d = chroma + qsizetype(w) * (y / 2);
        for (int x = 0; x < w / 2; ++x) {
            const int i = x * 8;
            const int b = s[i] + s[i + 4] + t[i] + t[i + 4], g = s[i + 1] + s[i + 5] + t[i + 1] + t[i + 5], r = s[i + 2] + s[i + 6] + t[i + 2] + t[i + 6];
            d[x * 2] = uchar(((112 * b - 86 * g - 26 * r + 512) >> 10) + 128);
            d[x * 2 + 1] = uchar(((112 * r - 102 * g - 10 * b + 512) >> 10) + 128);
        }
    }
}

// kursor: ARGB z przemnożoną przezroczystością
void RecordWriter::blend(uchar *nv12, QSize size, const QImage &cursor, QPoint at)
{
    const int w = size.width(), h = size.height();
    const QImage img = cursor.format() == QImage::Format_ARGB32_Premultiplied ? cursor : cursor.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    const QRect r = QRect(at, img.size()) & QRect(QPoint(0, 0), size);
    if (r.isEmpty()) return;
    const auto pixel = [&](int x, int y) -> QRgb {
        return r.contains(x, y) ? reinterpret_cast<const QRgb *>(img.constScanLine(y - at.y()))[x - at.x()] : 0;
    };
    for (int y = r.top(); y <= r.bottom(); ++y)
        for (int x = r.left(); x <= r.right(); ++x) {
            const QRgb p = pixel(x, y);
            if (!qAlpha(p)) continue;
            uchar &d = nv12[qsizetype(w) * y + x];
            const int luma = ((16 * qBlue(p) + 157 * qGreen(p) + 47 * qRed(p) + 128) >> 8) + (16 * qAlpha(p) + 127) / 255;
            d = uchar(std::min(255, luma + (d * (255 - qAlpha(p)) + 127) / 255));
        }
    uchar *chroma = nv12 + qsizetype(w) * h;
    for (int y = r.top() & ~1; y <= r.bottom(); y += 2)
        for (int x = r.left() & ~1; x <= r.right(); x += 2) {
            int a = 0, b = 0, g = 0, red = 0;
            for (const QPoint o : { QPoint(0, 0), QPoint(1, 0), QPoint(0, 1), QPoint(1, 1) }) {
                const QRgb p = pixel(x + o.x(), y + o.y());
                a += qAlpha(p); b += qBlue(p); g += qGreen(p); red += qRed(p);
            }
            if (!a) continue;
            uchar *d = chroma + qsizetype(w) * (y / 2) + x;
            // odchylenie od szarości (128) skaluje się z tłem
            d[0] = uchar(std::clamp(128 + ((112 * b - 86 * g - 26 * red) >> 10) + (d[0] - 128) * (1020 - a) / 1020, 0, 255));
            d[1] = uchar(std::clamp(128 + ((112 * red - 102 * g - 10 * b) >> 10) + (d[1] - 128) * (1020 - a) / 1020, 0, 255));
        }
}

void RecordWriter::convert(const Frame &f)
{
    const auto *data = reinterpret_cast<const uchar *>(f.pixels.constData());
    if (canvas(f.size) == m_size && f.size.width() >= m_size.width() && f.size.height() >= m_size.height()) {
        m_scale = 1;
        m_offset = {};
        // nieparzysta wysokość: ostatni wiersz obrazu odpada, a w układzie „od dołu” leży on na początku
        toNv12(data + (f.bottomUp ? qsizetype(f.stride) * (f.size.height() - m_size.height()) : 0), f.stride, f.bottomUp, m_size, reinterpret_cast<uchar *>(m_base.data()));
        return;
    }
    // inny rozmiar niż na początku (okno, rozdzielczość): cały obraz w środku, proporcje bez zmian
    QImage source(data, f.size.width(), f.size.height(), f.stride, QImage::Format_RGB32);
    if (f.bottomUp) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 9, 0)
        source = source.flipped(Qt::Vertical);
#else
        source = source.mirrored(false, true);
#endif
    }
    const QSize fitted = f.size.scaled(m_size, Qt::KeepAspectRatio);
    m_scale = double(fitted.width()) / std::max(1, f.size.width());
    m_offset = QPoint((m_size.width() - fitted.width()) / 2, (m_size.height() - fitted.height()) / 2);
    QImage film(m_size, QImage::Format_RGB32);
    film.fill(Qt::black);
    QPainter p(&film);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.drawImage(QRect(m_offset, fitted), source);
    p.end();
    toNv12(film.constBits(), int(film.bytesPerLine()), false, m_size, reinterpret_cast<uchar *>(m_base.data()));
}

// ---------- koder ----------

QString RecordWriter::program() { return QStandardPaths::findExecutable(QStringLiteral("ffmpeg")); }

RecordWriter::Encoder RecordWriter::encoderFor(QSize size, int fps)
{
    static QMutex mutex;
    static QHash<QString, Encoder> known;
    const QMutexLocker lock(&mutex);
    const QString key = QStringLiteral("%1x%2@%3").arg(size.width()).arg(size.height()).arg(fps);
    if (const auto it = known.constFind(key); it != known.constEnd()) return *it;
    if (program().isEmpty()) return {};
    // sama lista koderów nie wystarcza (sterownik bez kodowania, puste atrapy bibliotek) – próbna klatka w tym rozmiarze
    QByteArray grey(qsizetype(size.width()) * size.height() * 3 / 2, char(128));
    for (const Encoder &e : encoders()) {
        Child c;
        if (!c.start(common() + e.input + rawVideo(size, fps) + words("pipe:0") + e.output + words("-f null -"), false)) continue;
        const bool sent = sendAll(c.video, grey.constData(), grey.size()) && sendAll(c.video, grey.constData(), grey.size());
        if (c.wait(5000) == 0 && sent) { known.insert(key, e); return e; }
        qInfo("kafel: nagrywanie: koder %s odpada: %s", qPrintable(e.name), qPrintable(c.message()));
    }
    return {};
}

// ---------- nagranie ----------

RecordWriter::RecordWriter(const Options &options, QObject *parent) : QThread(parent), m_options(options) {}

RecordWriter::~RecordWriter()
{
    finish();
    QThread::wait();
}

void RecordWriter::submit(const QByteArray &pixels, QSize size, int stride, bool bottomUp)
{
    const QMutexLocker lock(&m_mutex);
    if (m_stop || size.isEmpty()) return;
    if (m_pausedAt) { m_next = { pixels, size, stride, bottomUp }; return; }
    m_frame = { pixels, size, stride, bottomUp };
    ++m_frameSerial;
    if (m_frameSerial == 1) m_wake.wakeAll();
}

void RecordWriter::setCursor(const QImage &cursor, QPoint topLeft)
{
    const QMutexLocker lock(&m_mutex);
    if (m_pausedAt) return;                                     // Recorder poda położenie po wznowieniu
    if (cursor.isNull() ? m_cursor.isNull() : cursor.cacheKey() == m_cursor.cacheKey() && topLeft == m_cursorAt) return;
    m_cursor = cursor;
    m_cursorAt = topLeft;
    ++m_cursorSerial;
}

qint64 RecordWriter::clock() const { return (m_pausedAt ? m_pausedAt : now()) - m_pausedFor; }

void RecordWriter::setPaused(bool on)
{
    const QMutexLocker lock(&m_mutex);
    if (m_stop || on == (m_pausedAt != 0)) return;
    if (on) {
        m_pausedAt = now();
        ++m_pauses;
        return;
    }
    m_pausedFor += now() - m_pausedAt;
    m_pausedAt = 0;
    if (!m_next.size.isEmpty()) { m_frame = m_next; ++m_frameSerial; }
    m_next = {};
    m_wake.wakeAll();
}

void RecordWriter::finish()
{
    const QMutexLocker lock(&m_mutex);
    if (m_stop) return;
    m_stop = true;
    m_stopAt = clock();
    m_wake.wakeAll();
}

void RecordWriter::run()
{
    QString path;
    const QString error = record(&path);
    if (!error.isEmpty()) qWarning("kafel: nagrywanie: %s", qPrintable(error));
    emit ended(path, error);
}

QString RecordWriter::record(QString *path)
{
    {
        QMutexLocker lock(&m_mutex);
        while (!m_stop && m_frameSerial == 0) m_wake.wait(&m_mutex);
        if (m_frameSerial == 0) return tl("Nie udało się pobrać obrazu.");
        m_size = canvas(m_frame.size);
    }
    const Encoder encoder = encoderFor(m_size, m_options.fps);
    if (encoder.name.isEmpty())
        return program().isEmpty() ? tl("Brak programu ffmpeg.") : tl("Zainstalowany ffmpeg nie potrafi zapisać filmu (brak kodera H.264 i VP8).");

    if (!QDir().mkpath(m_options.folder)) return tl("Nie można utworzyć folderu %1.").arg(m_options.folder);
    const QString base = m_options.folder + QLatin1Char('/') + tl("Nagranie ekranu ") + QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH-mm-ss"));
    QString file = base + QLatin1Char('.') + encoder.suffix;
    for (int i = 2; QFileInfo::exists(file); ++i) file = QStringLiteral("%1 (%2).%3").arg(base).arg(i).arg(encoder.suffix);

    std::unique_ptr<RecordAudio> audio;
    if (m_options.sound || m_options.microphone) {
        audio = std::make_unique<RecordAudio>(m_options.sound, m_options.microphone);
        if (!audio->ok()) { qWarning("kafel: nagrywanie: PipeWire niedostępny – film bez dźwięku"); audio.reset(); }
    }
    QStringList args = common() + encoder.input + words("-probesize 32 -analyzeduration 0") + rawVideo(m_size, m_options.fps) << QStringLiteral("pipe:0");
    if (audio) args += words("-probesize 32 -analyzeduration 0 -f s16le -ar 48000 -ac 2 -i pipe:3 -map 0:v -map 1:a");
    args += encoder.output;
    args << QStringLiteral("-g") << QString::number(m_options.fps * 4);
    if (audio) args += encoder.suffix == QLatin1String("webm") ? words("-c:a libopus -b:a 160k") : words("-c:a aac -b:a 192k");
    if (encoder.suffix == QLatin1String("mp4") && hybridMp4()) args += words("-movflags +hybrid_fragmented");
    args << QStringLiteral("file:") + file;

    Child child;
    if (!child.start(args, audio != nullptr)) return tl("Nie udało się uruchomić ffmpeg.");
    *path = file;
    qInfo("kafel: nagrywanie %d×%d, %d kl./s, koder %s%s", m_size.width(), m_size.height(), m_options.fps, qPrintable(encoder.name), audio ? ", dźwięk" : "");

    m_base = QByteArray(qsizetype(m_size.width()) * m_size.height() * 3 / 2, Qt::Uninitialized);
    QByteArray film;
    const qint64 start = [this] { const QMutexLocker lock(&m_mutex); return clock(); }();
    std::atomic<bool> failed { false };

    std::thread sound;
    if (audio) sound = std::thread([&] {
        qint64 written = 0;
        int pauses = 0;
        while (!failed) {
            qint64 length;                                      // tyle filmu ma już być, w ns
            bool end, paused, dropped;
            {
                const QMutexLocker lock(&m_mutex);
                end = m_stop;
                paused = m_pausedAt != 0;
                length = std::max<qint64>(0, (end ? m_stopAt : clock()) - start);
                dropped = !paused && m_pauses != pauses;
                if (dropped) pauses = m_pauses;
            }
            if (dropped) audio->drop();                         // to, co zabrzmiało w czasie przerwy
            const qint64 due = length * RecordAudio::Rate / 1000000000;
            while (written < due) {
                const int n = int(std::min<qint64>(due - written, RecordAudio::Rate / 10));
                const QByteArray pcm = audio->read(n);
                if (!sendAll(child.audio, pcm.constData(), pcm.size())) { failed = true; return; }
                written += n;
            }
            if (end) return;
            QThread::msleep(20);
        }
    });

    quint64 frameSerial = 0, cursorSerial = 0;
    for (qint64 i = 0; !failed; ++i) {
        const qint64 due = i * 1000000000 / m_options.fps;
        Frame frame;
        QImage cursor;
        QPoint at;
        bool fresh = false, moved = false;
        {
            QMutexLocker lock(&m_mutex);
            while (!m_stop) {
                const qint64 left = due - (clock() - start);
                if (left <= 0) break;
                if (m_pausedAt) { m_wake.wait(&m_mutex); continue; }
                m_wake.wait(&m_mutex, (unsigned long)(left / 1000000 + 1));
            }
            // co najmniej jedna klatka; zaległe (koder nie nadążał) uzupełniamy powtórzeniami do końca nagrania
            if (m_stop && i > 0 && due >= m_stopAt - start) break;
            fresh = m_frameSerial != frameSerial;
            moved = m_cursorSerial != cursorSerial;
            if (fresh) frame = m_frame;
            frameSerial = m_frameSerial;
            cursorSerial = m_cursorSerial;
            cursor = m_cursor;
            at = m_cursorAt;
        }
        if (fresh) convert(frame);
        frame = {};
        if (fresh || moved) {
            film = m_base;
            if (!cursor.isNull()) blend(reinterpret_cast<uchar *>(film.data()), m_size, cursor, (QPointF(at) * m_scale).toPoint() + m_offset);
        }
        if (!sendAll(child.video, film.constData(), film.size())) failed = true;
        else if (i == 0) emit started();
    }
    Child::shut(child.video);
    if (sound.joinable()) sound.join();
    const int code = child.wait(20000);
    if (code == 0 && !failed && QFileInfo(file).size() > 0) return {};
    const QString why = child.message();
    if (QFileInfo(file).size() == 0) { QFile::remove(file); path->clear(); }
    return why.contains(QLatin1String("No space left")) ? tl("Na dysku skończyło się miejsce.")
                                                       : tl("Zapis przerwany%1").arg(why.isEmpty() ? QStringLiteral(".") : QStringLiteral(": ") + why);
}
