// Tryb KMS na standardowej integracji eglfs_kms z Qt (GBM). Dwie rzeczy robi Kafel:
//  - wybór karty (karta startowa boot_vga, potem pierwsza z podłączonym ekranem) – plik konfiguracji eglfs,
//  - otwarcie karty przez libseat (podmiana open() w seat.cpp) – bez grupy video, z rolą DRM master.
// Po powrocie na konsolę resetModes() wymusza ponowne ustawienie trybu ekranu.

#include "kms.h"

#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QScreen>
#include <QStandardPaths>
#include <QImage>
#include <QPainter>
#include <QtEglFsKmsSupport/private/qeglfskmsscreen_p.h>
#include <qpa/qplatformnativeinterface.h>
#include <xf86drmMode.h>

namespace Kms {

QString pickCard()
{
    const QStringList cards = QDir(QStringLiteral("/sys/class/drm")).entryList({ QStringLiteral("card[0-9]*") }, QDir::Dirs | QDir::System, QDir::Name);
    QString withDisplay, any;
    for (const QString &c : cards) {
        if (c.contains(QLatin1Char('-'))) continue;            // card0-eDP-1 to złącze, nie karta
        const QString dev = QStringLiteral("/dev/dri/") + c;
        if (!QFile::exists(dev)) continue;
        if (any.isEmpty()) any = dev;
        QFile vga(QStringLiteral("/sys/class/drm/") + c + QStringLiteral("/device/boot_vga"));
        if (vga.open(QIODevice::ReadOnly) && vga.readAll().trimmed() == "1") return dev;
        if (withDisplay.isEmpty())
            for (const QString &conn : QDir(QStringLiteral("/sys/class/drm")).entryList({ c + QStringLiteral("-*") }, QDir::Dirs | QDir::System)) {
                QFile st(QStringLiteral("/sys/class/drm/") + conn + QStringLiteral("/status"));
                if (st.open(QIODevice::ReadOnly) && st.readAll().trimmed() == "connected") { withDisplay = dev; break; }
            }
    }
    return !withDisplay.isEmpty() ? withDisplay : any;
}

// Plik konfiguracji eglfs_kms (QT_QPA_EGLFS_KMS_CONFIG): karta, kursor sprzętowy i tryb zapisany w Ustawieniach
QString writeEglfsConfig(const QString &card)
{
    QJsonArray outputs;
    {
        QFile sys(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/kafel/system.json"));
        if (sys.open(QIODevice::ReadOnly)) {
            const QJsonObject m = QJsonDocument::fromJson(sys.readAll()).object().value(QStringLiteral("display")).toObject()
                                      .value(QStringLiteral("mode")).toObject();
            const QString head = m.value(QStringLiteral("head")).toString();
            const int w = m.value(QStringLiteral("w")).toInt(), h = m.value(QStringLiteral("h")).toInt();
            const int hz = qRound(m.value(QStringLiteral("hz")).toDouble());
            if (!head.isEmpty() && w > 0 && h > 0)
                outputs.append(QJsonObject { { QStringLiteral("name"), head },
                                             { QStringLiteral("mode"), hz > 0 ? QStringLiteral("%1x%2@%3").arg(w).arg(h).arg(hz)
                                                                              : QStringLiteral("%1x%2").arg(w).arg(h) } });
        }
    }
    QString dir = qEnvironmentVariable("XDG_RUNTIME_DIR");
    if (dir.isEmpty()) dir = QDir::tempPath();
    const QString path = dir + QStringLiteral("/kafel-kms.json");
    QJsonObject cfg { { QStringLiteral("device"), card }, { QStringLiteral("hwcursor"), true },
                      { QStringLiteral("pbuffers"), false } };
    if (!outputs.isEmpty()) cfg.insert(QStringLiteral("outputs"), outputs);
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return {};
    f.write(QJsonDocument(cfg).toJson());
    return path;
}

static double modeHz(const drmModeModeInfo &m)
{
    return (m.htotal && m.vtotal) ? double(m.clock) * 1000.0 / (double(m.htotal) * m.vtotal) : double(m.vrefresh);
}

QJsonArray describeOutputs()
{
    QJsonArray out;
    for (QScreen *s : QGuiApplication::screens()) {
        auto *ks = dynamic_cast<QEglFSKmsScreen *>(s->handle());
        if (!ks) continue;
        const QKmsOutput &o = ks->output();
        QJsonArray modes;
        for (int i = 0; i < o.modes.size(); ++i) {
            const drmModeModeInfo &m = o.modes.at(i);
            modes.append(QJsonObject { { QStringLiteral("w"), m.hdisplay }, { QStringLiteral("h"), m.vdisplay },
                                       { QStringLiteral("hz"), qRound(modeHz(m) * 100) / 100.0 },
                                       { QStringLiteral("preferred"), i == o.preferred_mode } });
        }
        QJsonObject cur;
        if (o.mode >= 0 && o.mode < o.modes.size()) {
            const drmModeModeInfo &m = o.modes.at(o.mode);
            cur = { { QStringLiteral("w"), m.hdisplay }, { QStringLiteral("h"), m.vdisplay }, { QStringLiteral("hz"), qRound(modeHz(m) * 100) / 100.0 } };
        }
        out.append(QJsonObject { { QStringLiteral("name"), o.name }, { QStringLiteral("description"), s->model().isEmpty() ? o.name : s->manufacturer() + QLatin1Char(' ') + s->model() },
                                 { QStringLiteral("enabled"), true }, { QStringLiteral("current"), cur }, { QStringLiteral("modes"), modes },
                                 { QStringLiteral("applyOnLogin"), true } });
    }
    return out;
}

QRectF panelImageArea()
{
    static QRectF area(0, 0, 1, 1);
    static bool known = false;
    if (known) return area;
    QScreen *scr = QGuiApplication::primaryScreen();
    auto *ks = scr ? dynamic_cast<QEglFSKmsScreen *>(scr->handle()) : nullptr;
    if (!ks) return area;
    known = true;
    const QKmsOutput &o = ks->output();
    if (o.mode < 0 || o.mode >= o.modes.size() || o.preferred_mode < 0 || o.preferred_mode >= o.modes.size()) return area;
    const drmModeModeInfo &m = o.modes.at(o.mode), &n = o.modes.at(o.preferred_mode);
    if (m.hdisplay == n.hdisplay && m.vdisplay == n.vdisplay) return area;
    // tylko panel wbudowany: zewnętrzny monitor skaluje obraz sam (na cały ekran), a dotyk ma i tak tylko laptop
    if (!o.name.startsWith(QLatin1String("eDP")) && !o.name.startsWith(QLatin1String("LVDS")) && !o.name.startsWith(QLatin1String("DSI")))
        return area;

    // właściwość złącza „scaling mode”: Full = rozciągnięcie, Center = 1:1 na środku, Full aspect/None = z zachowaniem proporcji
    QString scaling = QStringLiteral("Full aspect");
    const int fd = int(reinterpret_cast<qintptr>(QGuiApplication::platformNativeInterface()->nativeResourceForIntegration("dri_fd")));
    if (fd > 0) {
        if (drmModeObjectProperties *props = drmModeObjectGetProperties(fd, o.connector_id, DRM_MODE_OBJECT_CONNECTOR)) {
            for (uint32_t i = 0; i < props->count_props; ++i) {
                drmModePropertyRes *p = drmModeGetProperty(fd, props->props[i]);
                if (!p) continue;
                if (qstrcmp(p->name, "scaling mode") == 0 && (p->flags & DRM_MODE_PROP_ENUM))
                    for (int e = 0; e < p->count_enums; ++e)
                        if (p->enums[e].value == props->prop_values[i]) scaling = QString::fromLatin1(p->enums[e].name);
                drmModeFreeProperty(p);
            }
            drmModeFreeObjectProperties(props);
        }
    }
    const double W = n.hdisplay, H = n.vdisplay, w = m.hdisplay, h = m.vdisplay;
    if (scaling == QLatin1String("Full")) {
        area = QRectF(0, 0, 1, 1);
    } else if (scaling == QLatin1String("Center")) {
        area = QRectF((W - w) / 2 / W, (H - h) / 2 / H, w / W, h / H);
    } else {
        const double k = qMin(W / w, H / h);
        const double dw = w * k, dh = h * k;
        area = QRectF((W - dw) / 2 / W, (H - dh) / 2 / H, dw / W, dh / H);
    }
    qInfo("kafel: KMS: tryb %dx%d na panelu %dx%d (skalowanie: %s) – dotyk w obszarze %.3f,%.3f %.3fx%.3f",
          m.hdisplay, m.vdisplay, n.hdisplay, n.vdisplay, qPrintable(scaling), area.x(), area.y(), area.width(), area.height());
    return area;
}

// ---------- kursory z motywu (XCursor) ----------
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
        const quint32 nominal = u32(e + 4), diff = quint32(qAbs(int(nominal) - size));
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

} // namespace

QString writeCursorAtlas()
{
    const QString theme = cursorTheme();
    if (theme.isEmpty()) return {};
    int size = qEnvironmentVariableIntValue("XCURSOR_SIZE");
    if (size <= 0) size = 24;
    const double scale = qEnvironmentVariable("KAFEL_SCALE").toDouble();
    if (scale > 1.0) size = qRound(size * scale);
    size = qMin(size, 64);

    // Kolejność = Qt::CursorShape (ArrowCursor … DragLinkCursor); nazwy CSS i stare nazwy X11
    const QList<QStringList> shapes {
        { "default", "left_ptr" }, { "up-arrow", "up_arrow", "center_ptr" }, { "crosshair", "cross" }, { "wait", "watch" },
        { "text", "xterm", "ibeam" }, { "ns-resize", "size_ver", "sb_v_double_arrow" }, { "ew-resize", "size_hor", "sb_h_double_arrow" },
        { "nesw-resize", "size_bdiag", "fd_double_arrow" }, { "nwse-resize", "size_fdiag", "bd_double_arrow" },
        { "all-scroll", "size_all", "fleur" }, {}, { "row-resize", "split_v", "sb_v_double_arrow" },
        { "col-resize", "split_h", "sb_h_double_arrow" }, { "pointer", "pointing_hand", "hand2" }, { "not-allowed", "forbidden", "crossed_circle" },
        { "help", "whats_this", "question_arrow" }, { "progress", "left_ptr_watch" }, { "grab", "openhand", "fleur" },
        { "grabbing", "closedhand", "fleur" }, { "copy", "dnd-copy" }, { "move", "dnd-move" }, { "alias", "dnd-link" },
    };
    const int perRow = 8, cell = 64;
    QImage atlas(perRow * cell, ((Qt::LastCursor + perRow) / perRow) * cell, QImage::Format_ARGB32_Premultiplied);
    atlas.fill(Qt::transparent);
    QJsonArray hotSpots;
    QPainter painter(&atlas);
    int found = 0;
    for (int i = 0; i < shapes.size(); ++i) {
        QImage img; QPoint hot;
        const QString file = shapes.at(i).isEmpty() ? QString() : findCursorFile(theme, shapes.at(i));
        if (!file.isEmpty() && loadXCursor(file, size, &img, &hot)) {
            painter.drawImage((i % perRow) * cell, (i / perRow) * cell, img);
            ++found;
        }
        hotSpots.append(QJsonArray { hot.x(), hot.y() });
    }
    painter.end();
    if (!found) return {};
    QString dir = qEnvironmentVariable("XDG_RUNTIME_DIR");
    if (dir.isEmpty()) dir = QDir::tempPath();
    const QString png = dir + QStringLiteral("/kafel-cursors.png"), json = dir + QStringLiteral("/kafel-cursors.json");
    if (!atlas.save(png, "PNG")) return {};
    QFile jf(json);
    if (!jf.open(QIODevice::WriteOnly | QIODevice::Truncate)) return {};
    jf.write(QJsonDocument(QJsonObject { { QStringLiteral("image"), png }, { QStringLiteral("cursorsPerRow"), perRow },
                                         { QStringLiteral("hotSpots"), hotSpots } }).toJson());
    qInfo("kafel: KMS: kursory z motywu %s (%d px, %d kształtów)", qPrintable(theme), size, found);
    return json;
}

void setOutputsPower(bool on)
{
    for (QScreen *s : QGuiApplication::screens())
        if (auto *ks = dynamic_cast<QEglFSKmsScreen *>(s->handle()))
            ks->setPowerState(on ? QPlatformScreen::PowerStateOn : QPlatformScreen::PowerStateOff);
}

void resetModes()
{
    for (QScreen *s : QGuiApplication::screens())
        if (auto *ks = dynamic_cast<QEglFSKmsScreen *>(s->handle())) {
            ks->output().mode_set = false;
            ks->output().forced_plane_set = false;
        }
}

}
