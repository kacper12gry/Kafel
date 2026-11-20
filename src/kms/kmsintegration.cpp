// Tryb KMS na standardowej integracji eglfs_kms z Qt (GBM). Dwie rzeczy robi Kafel:
//  - wybór karty (karta startowa boot_vga, potem pierwsza z podłączonym ekranem) – plik konfiguracji eglfs,
//  - otwarcie karty przez libseat (podmiana open() w seat.cpp) – bez grupy video, z rolą DRM master.
// Po powrocie na konsolę resetModes() wymusza ponowne ustawienie trybu ekranu.

#include "kms.h"
#include "../cursortheme.h"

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
#include <QVector>

namespace Kms {

// Krzywa gamma jednego CRTC: liniowa z mnożnikiem kanału (rozmiar tablicy podaje sterownik)
bool applyCrtcGamma(int fd, uint32_t crtcId, double r, double g, double b)
{
    drmModeCrtc *crtc = drmModeGetCrtc(fd, crtcId);
    if (!crtc) return false;
    const int size = crtc->gamma_size;
    drmModeFreeCrtc(crtc);
    if (size < 2) return false;
    QVector<uint16_t> red(size), green(size), blue(size);
    for (int i = 0; i < size; ++i) {
        const double v = double(i) / (size - 1) * 65535.0;
        red[i] = uint16_t(qBound(0.0, v * r, 65535.0));
        green[i] = uint16_t(qBound(0.0, v * g, 65535.0));
        blue[i] = uint16_t(qBound(0.0, v * b, 65535.0));
    }
    return drmModeCrtcSetGamma(fd, crtcId, uint32_t(size), red.data(), green.data(), blue.data()) == 0;
}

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

QString writeCursorAtlas()
{
    const QString theme = CursorTheme::name();
    if (theme.isEmpty()) return {};
    int size = CursorTheme::baseSize();
    const double scale = qEnvironmentVariable("KAFEL_SCALE").toDouble();
    if (scale > 1.0) size = qRound(size * scale);
    size = qMin(size, 64);

    const int perRow = 8, cell = 64;
    QImage atlas(perRow * cell, ((Qt::LastCursor + perRow) / perRow) * cell, QImage::Format_ARGB32_Premultiplied);
    atlas.fill(Qt::transparent);
    QJsonArray hotSpots;
    QPainter painter(&atlas);
    int found = 0;
    for (int i = 0; i <= Qt::LastCursor; ++i) {
        QImage img; QPoint hot;
        if (CursorTheme::load(i, size, &img, &hot)) {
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

bool setHardwareGamma(double r, double g, double b)
{
    // deskryptor karty eglfs (zasób „dri_fd” integracji KMS)
    auto *native = QGuiApplication::platformNativeInterface();
    const int fd = native ? int(reinterpret_cast<qintptr>(native->nativeResourceForIntegration("dri_fd"))) : 0;
    if (fd <= 0) return false;
    bool any = false;
    for (QScreen *s : QGuiApplication::screens())
        if (auto *ks = dynamic_cast<QEglFSKmsScreen *>(s->handle()))
            if (applyCrtcGamma(fd, ks->output().crtc_id, r, g, b)) any = true;
    return any;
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
