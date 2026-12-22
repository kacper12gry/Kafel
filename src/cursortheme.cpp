#include "cursortheme.h"

#include <QDir>
#include <QFile>
#include <QHash>
#include <QStandardPaths>
#include <QMutex>
#include <QStringList>

namespace {

QStringList iconDirs()
{
    QStringList dirs { QDir::homePath() + QStringLiteral("/.icons"),
                       QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/icons") };
    QString xdg = qEnvironmentVariable("XDG_DATA_DIRS");
    if (xdg.isEmpty()) xdg = QStringLiteral("/usr/local/share:/usr/share");
    for (const QString &d : xdg.split(QLatin1Char(':'), Qt::SkipEmptyParts)) dirs << d + QStringLiteral("/icons");
    dirs << QStringLiteral("/usr/share/pixmaps");
    return dirs;
}

// Plik kursora w motywie (z dziedziczeniem przez Inherits= w index.theme)
QString findCursorFile(const QString &theme, const QStringList &names, int depth = 0)
{
    if (depth > 4 || theme.isEmpty()) return {};
    for (const QString &dir : iconDirs())
        for (const QString &n : names) {
            const QString f = dir + QLatin1Char('/') + theme + QStringLiteral("/cursors/") + n;
            if (QFile::exists(f)) return f;
        }
    for (const QString &dir : iconDirs()) {
        QFile idx(dir + QLatin1Char('/') + theme + QStringLiteral("/index.theme"));
        if (!idx.open(QIODevice::ReadOnly)) continue;
        for (const QByteArray &line : idx.readAll().split('\n'))
            if (line.trimmed().startsWith("Inherits")) {
                for (const QByteArray &parent : line.mid(line.indexOf('=') + 1).split(','))
                    if (const QString f = findCursorFile(QString::fromUtf8(parent.trimmed()), names, depth + 1); !f.isEmpty()) return f;
            }
        break;
    }
    return {};
}

// Najlepszy obraz z pliku XCursor dla danego rozmiaru: {obraz, punkt aktywny}
bool loadXCursor(const QString &path, int size, QImage *img, QPoint *hot)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return false;
    const QByteArray d = f.readAll();
    auto u32 = [&d](qsizetype off) -> quint32 {
        if (off < 0 || off + 4 > d.size()) return 0;
        const uchar *p = reinterpret_cast<const uchar *>(d.constData()) + off;
        return quint32(p[0]) | quint32(p[1]) << 8 | quint32(p[2]) << 16 | quint32(p[3]) << 24;
    };
    if (!d.startsWith("Xcur")) return false;
    const quint32 ntoc = u32(12);
    quint32 bestPos = 0, bestDiff = ~0u;
    for (quint32 i = 0; i < ntoc && i < 512; ++i) {
        const qsizetype e = 16 + qsizetype(i) * 12;
        if (u32(e) != 0xfffd0002u) continue;                 // obraz
        const quint32 nominal = u32(e + 4), diff = quint32(qAbs(int(nominal) - size)), pos = u32(e + 8);
        if (u32(pos + 16) > 64 || u32(pos + 20) > 64) continue;     // większych nie przyjmie kursor sprzętowy – lepszy mniejszy obraz niż żaden
        if (diff < bestDiff) { bestDiff = diff; bestPos = u32(e + 8); }
    }
    if (!bestPos) return false;
    const quint32 w = u32(bestPos + 16), h = u32(bestPos + 20);
    if (w == 0 || h == 0 || w > 64 || h > 64 || bestPos + 36 + qsizetype(w) * h * 4 > d.size()) return false;
    *hot = QPoint(int(u32(bestPos + 24)), int(u32(bestPos + 28)));
    QImage im(int(w), int(h), QImage::Format_ARGB32_Premultiplied);
    for (quint32 y = 0; y < h; ++y)
        for (quint32 x = 0; x < w; ++x)
            reinterpret_cast<QRgb *>(im.scanLine(int(y)))[x] = u32(bestPos + 36 + (qsizetype(y) * w + x) * 4);
    *img = im;
    return true;
}

QString cursorTheme()
{
    QString t = qEnvironmentVariable("XCURSOR_THEME");
    if (t.isEmpty()) {     // KDE: kcminputrc [Mouse] cursorTheme
        QFile f(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/kcminputrc"));
        if (f.open(QIODevice::ReadOnly))
            for (const QByteArray &line : f.readAll().split('\n'))
                if (line.startsWith("cursorTheme=")) t = QString::fromUtf8(line.mid(12).trimmed());
    }
    for (const QString &cand : { t, QStringLiteral("breeze_cursors"), QStringLiteral("Adwaita"), QStringLiteral("default") })
        if (!findCursorFile(cand, { QStringLiteral("left_ptr"), QStringLiteral("default") }).isEmpty()) return cand;
    return {};
}

const QStringList kArrow { QStringLiteral("left_ptr"), QStringLiteral("default") };
QMutex g_lock;          // kursor czytają też wątki nagrywania i udostępniania ekranu
QString g_theme, g_name;    // wybrany | obowiązujący (null = do ustalenia)
int g_size = 0;

} // namespace

namespace CursorTheme {

QString name()
{
    QMutexLocker lock(&g_lock);
    if (g_name.isNull()) g_name = !g_theme.isEmpty() && !findCursorFile(g_theme, kArrow).isEmpty() ? g_theme : cursorTheme();
    if (g_name.isNull()) g_name = QLatin1String("");
    return g_name;
}

int baseSize()
{
    QMutexLocker lock(&g_lock);
    const int size = g_size > 0 ? g_size : qEnvironmentVariableIntValue("XCURSOR_SIZE");
    return size > 0 ? size : 24;
}

bool set(const QString &theme, int size)
{
    const QString oldName = name();
    const int oldSize = baseSize();
    {
        QMutexLocker lock(&g_lock);
        g_theme = theme; g_size = size; g_name = QString();
    }
    return name() != oldName || baseSize() != oldSize;
}

QStringList installed()
{
    QStringList out;
    for (const QString &dir : iconDirs())
        for (const QString &n : QDir(dir).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name | QDir::IgnoreCase))
            if (n != QLatin1String("default") && !out.contains(n)
                && (QFile::exists(dir + QLatin1Char('/') + n + QStringLiteral("/cursors/left_ptr")) || QFile::exists(dir + QLatin1Char('/') + n + QStringLiteral("/cursors/default")))) out << n;
    return out;
}

QString title(const QString &theme)
{
    for (const QString &dir : iconDirs()) {
        QFile idx(dir + QLatin1Char('/') + theme + QStringLiteral("/index.theme"));
        if (!idx.open(QIODevice::ReadOnly)) continue;
        for (const QByteArray &line : idx.readAll().split('\n')) if (line.startsWith("Name=")) return QString::fromUtf8(line.mid(5).trimmed());
    }
    return theme;
}

bool load(int shape, int size, QImage *img, QPoint *hot) { return loadFrom(name(), shape, size, img, hot); }

bool loadFrom(const QString &theme, int shape, int size, QImage *img, QPoint *hot)
{
    // Kolejność = Qt::CursorShape (ArrowCursor … DragLinkCursor); nazwy CSS i stare nazwy X11
    static const QList<QStringList> shapes {
        { "default", "left_ptr" }, { "up-arrow", "up_arrow", "center_ptr" }, { "crosshair", "cross" }, { "wait", "watch" },
        { "text", "xterm", "ibeam" }, { "ns-resize", "size_ver", "sb_v_double_arrow" }, { "ew-resize", "size_hor", "sb_h_double_arrow" },
        { "nesw-resize", "size_bdiag", "fd_double_arrow" }, { "nwse-resize", "size_fdiag", "bd_double_arrow" },
        { "all-scroll", "size_all", "fleur" }, {}, { "row-resize", "split_v", "sb_v_double_arrow" },
        { "col-resize", "split_h", "sb_h_double_arrow" }, { "pointer", "pointing_hand", "hand2" }, { "not-allowed", "forbidden", "crossed_circle" },
        { "help", "whats_this", "question_arrow" }, { "progress", "left_ptr_watch" }, { "grab", "openhand", "fleur" },
        { "grabbing", "closedhand", "fleur" }, { "copy", "dnd-copy" }, { "move", "dnd-move" }, { "alias", "dnd-link" },
    };
    if (shape < 0 || shape >= shapes.size() || shapes.at(shape).isEmpty()) return false;
    if (theme.isEmpty()) return false;
    const QString file = findCursorFile(theme, shapes.at(shape));
    return !file.isEmpty() && loadXCursor(file, size, img, hot);
}

}
