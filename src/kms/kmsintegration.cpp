// Tryb KMS na standardowej integracji eglfs_kms z Qt (GBM). Dwie rzeczy robi Kafel:
//  - wybór karty (karta startowa boot_vga, potem pierwsza z podłączonym ekranem) – plik konfiguracji eglfs,
//  - otwarcie karty przez libseat (podmiana open() w seat.cpp) – bez grupy video, z rolą DRM master.
// Po powrocie na konsolę resetModes() wymusza ponowne ustawienie trybu ekranu.

#include "kms.h"
#include "../displays.h"
#include "../cursortheme.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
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
    // wybór ręczny (kilka kart; testy: wirtualna karta vkms z kilkoma wyjściami)
    if (const QString forced = qEnvironmentVariable("KAFEL_KMS_CARD"); !forced.isEmpty() && QFile::exists(forced)) return forced;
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

// Nazwy wyjść jak w Qt (eglfs_kms): typ złącza bez myślnika + numer – „eDP1”, „HDMI1”, „DP2”. Jądro (sysfs,
// libdrm) nazywa je „eDP-1”, „HDMI-A-1”. Konfiguracja eglfs i QScreen::name() używają nazw Qt.
static const char *const qtConnectorTypes[] = { "None", "VGA", "DVI", "DVI", "DVI", "Composite", "TV", "LVDS", "CTV", "DIN",
                                                "DP", "HDMI", "HDMI", "TV", "eDP", "Virtual", "DSI", "DPI", "Writeback", "SPI", "USB" };
static const char *const kernelConnectorTypes[] = { "Unknown", "VGA", "DVI-I", "DVI-D", "DVI-A", "Composite", "SVIDEO", "LVDS",
                                                    "Component", "DIN", "DP", "HDMI-A", "HDMI-B", "TV", "eDP", "Virtual", "DSI",
                                                    "DPI", "Writeback", "SPI", "USB" };
static QString qtConnectorName(uint32_t type, uint32_t typeId)
{
    const char *t = type < sizeof(qtConnectorTypes) / sizeof(*qtConnectorTypes) ? qtConnectorTypes[type] : "None";
    return QString::fromLatin1(t) + QString::number(typeId);
}
static QString qtConnectorName(const QString &kernelName)        // „HDMI-A-1” -> „HDMI1”
{
    const int dash = int(kernelName.lastIndexOf(QLatin1Char('-')));
    if (dash <= 0) return kernelName;
    const QString type = kernelName.left(dash);
    for (uint32_t i = 0; i < sizeof(kernelConnectorTypes) / sizeof(*kernelConnectorTypes); ++i)
        if (type == QLatin1String(kernelConnectorTypes[i])) return qtConnectorName(i, kernelName.mid(dash + 1).toUInt());
    return kernelName;
}

// Złącza karty z podłączonym ekranem (sysfs: cardN-HDMI-A-1/status), nazwy jak w Qt
QStringList connectedHeads(const QString &card)
{
    QStringList out;
    const QString base = QFileInfo(card).fileName();          // card1
    for (const QString &conn : QDir(QStringLiteral("/sys/class/drm")).entryList({ base + QStringLiteral("-*") }, QDir::Dirs | QDir::System)) {
        QFile st(QStringLiteral("/sys/class/drm/") + conn + QStringLiteral("/status"));
        if (st.open(QIODevice::ReadOnly) && st.readAll().trimmed() == "connected") out << qtConnectorName(conn.mid(base.size() + 1));
    }
    return out;
}

// Plik konfiguracji eglfs_kms (QT_QPA_EGLFS_KMS_CONFIG): karta, kursor sprzętowy, układ ekranów i tryby z Ustawień.
// Ekrany stoją obok siebie (od lewej według „order”, nieznane – na końcu), „primary” to ekran z powłoką.
QString writeEglfsConfig(const QString &card)
{
    QJsonObject dp;
    {
        QFile sys(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/kafel/system.json"));
        if (sys.open(QIODevice::ReadOnly)) dp = QJsonDocument::fromJson(sys.readAll()).object().value(QStringLiteral("display")).toObject();
    }
    {
        QMap<QString, int> turned;
        const QJsonObject saved = dp.value(QStringLiteral("rotations")).toObject();
        for (auto it = saved.begin(); it != saved.end(); ++it)
            if (const int v = it.value().toInt(); v == 90 || v == 180 || v == 270) turned.insert(it.key(), v);
        loadRotations(turned);
    }
    QJsonObject heads = dp.value(QStringLiteral("heads")).toObject();
    {   // dawny zapis: jeden tryb
        const QJsonObject m = dp.value(QStringLiteral("mode")).toObject();
        const QString head = m.value(QStringLiteral("head")).toString();
        if (!head.isEmpty() && !heads.contains(head)) heads.insert(head, m);
    }
    const QJsonArray orderArr = dp.value(QStringLiteral("order")).toArray();
    QStringList order;
    for (const QJsonValue &v : orderArr) order << v.toString();
    QString primary = dp.value(QStringLiteral("primary")).toString();
    QStringList off;
    for (const QJsonValue &v : dp.value(QStringLiteral("off")).toArray()) off << v.toString();

    QStringList mirror;
    for (const QJsonValue &v : dp.value(QStringLiteral("mirror")).toArray()) mirror << v.toString();
    // kopie i wyłączone na końcu, jak w Kms::arrange – ekrany pulpitu muszą się stykać
    std::stable_partition(order.begin(), order.end(), [&](const QString &n) { return n == primary || (!off.contains(n) && !mirror.contains(n)); });

    // Bezpiecznik: wyłączamy tylko wtedy, gdy zostaje włączony choć jeden podłączony ekran; ekran główny
    // musi być podłączony – inaczej główny będzie pierwszy włączony (Qt)
    const QStringList connected = connectedHeads(card);
    QStringList lit;
    for (const QString &c : connected) if (!off.contains(c)) lit << c;
    if (lit.isEmpty()) off.clear();
    if (!connected.contains(primary) || off.contains(primary)) primary.clear();
    if (primary.isEmpty())        // domyślnie panel laptopa – tam jest dotyk i pasek zadań był do tej pory
        for (const QString &c : std::as_const(lit))
            if (c.startsWith(QLatin1String("eDP")) || c.startsWith(QLatin1String("LVDS")) || c.startsWith(QLatin1String("DSI"))) { primary = c; break; }
    if (primary.isEmpty() && !off.isEmpty() && !lit.isEmpty()) primary = lit.first();      // główny nie może być wyłączony

    QStringList names = order;
    for (const QString &h : heads.keys()) if (!names.contains(h)) names << h;
    for (const QString &h : std::as_const(off)) if (!names.contains(h)) names << h;
    if (!primary.isEmpty() && !names.contains(primary)) names << primary;

    QJsonArray outputs;
    for (const QString &name : std::as_const(names)) {
        QJsonObject o { { QStringLiteral("name"), name } };
        const int idx = order.indexOf(name);
        if (idx >= 0) o.insert(QStringLiteral("virtualIndex"), idx);
        {   // wyłączone też: Qt musi je znać, żeby dało się je włączyć bez wylogowania (gasi je Kafel – darkenOff)
            const QJsonObject m = heads.value(name).toObject();
            const int w = m.value(QStringLiteral("w")).toInt(), h = m.value(QStringLiteral("h")).toInt();
            const int hz = qRound(m.value(QStringLiteral("hz")).toDouble());
            if (w > 0 && h > 0)
                o.insert(QStringLiteral("mode"), hz > 0 ? QStringLiteral("%1x%2@%3").arg(w).arg(h).arg(hz) : QStringLiteral("%1x%2").arg(w).arg(h));
        }
        if (name == primary) o.insert(QStringLiteral("primary"), true);
        outputs.append(o);
    }
    QString dir = qEnvironmentVariable("XDG_RUNTIME_DIR");
    if (dir.isEmpty()) dir = QDir::tempPath();
    const QString path = dir + QStringLiteral("/kafel-kms.json");
    QJsonObject cfg { { QStringLiteral("device"), card }, { QStringLiteral("hwcursor"), true },
                      { QStringLiteral("pbuffers"), false }, { QStringLiteral("virtualDesktopLayout"), QStringLiteral("horizontal") } };
    if (!outputs.isEmpty()) cfg.insert(QStringLiteral("outputs"), outputs);
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return {};
    f.write(QJsonDocument(cfg).toJson());
    return path;
}

static bool internalName(const QString &n)
{
    return n.startsWith(QLatin1String("eDP")) || n.startsWith(QLatin1String("LVDS")) || n.startsWith(QLatin1String("DSI"));
}

static double modeHz(const drmModeModeInfo &m)
{
    return (m.htotal && m.vtotal) ? double(m.clock) * 1000.0 / (double(m.htotal) * m.vtotal) : double(m.vrefresh);
}

static QJsonArray modeList(const QList<drmModeModeInfo> &list, int preferred)
{
    QJsonArray modes;
    for (int i = 0; i < list.size(); ++i) {
        const drmModeModeInfo &m = list.at(i);
        modes.append(QJsonObject { { QStringLiteral("w"), m.hdisplay }, { QStringLiteral("h"), m.vdisplay },
                                   { QStringLiteral("hz"), qRound(modeHz(m) * 100) / 100.0 },
                                   { QStringLiteral("preferred"), i == preferred } });
    }
    return modes;
}

static bool g_sensor = false;
void setSensorAvailable(bool on) { g_sensor = on; }

// Wyjścia dla Ustawień → Wyświetlacz: włączone ekrany (z położeniem w układzie) i podłączone, ale wyłączone złącza
QJsonArray describeOutputs()
{
    QJsonArray out;
    QStringList seen;
    for (QScreen *s : QGuiApplication::screens()) {
        auto *ks = dynamic_cast<QEglFSKmsScreen *>(s->handle());
        if (!ks) continue;
        const QKmsOutput &o = ks->output();
        seen << o.name;
        QJsonObject cur;
        if (o.mode >= 0 && o.mode < o.modes.size()) {
            const drmModeModeInfo &m = o.modes.at(o.mode);
            cur = { { QStringLiteral("w"), m.hdisplay }, { QStringLiteral("h"), m.vdisplay }, { QStringLiteral("hz"), qRound(modeHz(m) * 100) / 100.0 } };
        }
        out.append(QJsonObject { { QStringLiteral("name"), o.name }, { QStringLiteral("description"), s->model().isEmpty() ? o.name : s->manufacturer() + QLatin1Char(' ') + s->model() },
                                 { QStringLiteral("enabled"), !ActiveScreens::isOff(s) }, { QStringLiteral("mirror"), ActiveScreens::isMirror(s) }, { QStringLiteral("current"), cur }, { QStringLiteral("modes"), modeList(o.modes, o.preferred_mode) },
                                 { QStringLiteral("x"), s->geometry().x() }, { QStringLiteral("y"), s->geometry().y() },
                                 { QStringLiteral("primary"), s == QGuiApplication::primaryScreen() },
                                 { QStringLiteral("internal"), internalName(o.name) }, { QStringLiteral("applyOnLogin"), false }, { QStringLiteral("tearing"), asyncFlips() },
                                 { QStringLiteral("rotation"), rotationOf(s) }, { QStringLiteral("sensor"), g_sensor && s->name() == panelName() } });
    }
    // złącza z monitorem, które Kafel ma wyłączone (Ustawienia) – żeby dało się je z powrotem włączyć
    const int fd = int(reinterpret_cast<qintptr>(QGuiApplication::platformNativeInterface()->nativeResourceForIntegration("dri_fd")));
    drmModeRes *res = fd > 0 ? drmModeGetResources(fd) : nullptr;
    for (int i = 0; res && i < res->count_connectors; ++i) {
        drmModeConnector *c = drmModeGetConnector(fd, res->connectors[i]);
        if (!c) continue;
        const QString name = qtConnectorName(c->connector_type, c->connector_type_id);
        if (c->connection == DRM_MODE_CONNECTED && !seen.contains(name)) {
            QList<drmModeModeInfo> modes;
            int preferred = -1;
            for (int m = 0; m < c->count_modes; ++m) {
                if (c->modes[m].type & DRM_MODE_TYPE_PREFERRED) preferred = int(modes.size());
                modes << c->modes[m];
            }
            out.append(QJsonObject { { QStringLiteral("name"), name }, { QStringLiteral("description"), name },
                                     { QStringLiteral("enabled"), false }, { QStringLiteral("current"), QJsonObject() },
                                     { QStringLiteral("modes"), modeList(modes, preferred) }, { QStringLiteral("primary"), false },
                                     { QStringLiteral("internal"), internalName(name) }, { QStringLiteral("applyOnLogin"), true } });
        }
        drmModeFreeConnector(c);
    }
    if (res) drmModeFreeResources(res);
    return out;
}

static int driFd() { return int(reinterpret_cast<qintptr>(QGuiApplication::platformNativeInterface()->nativeResourceForIntegration("dri_fd"))); }

bool asyncFlips()
{
    static const bool can = [] {
        uint64_t value = 0;
        const int fd = driFd();
        return fd > 0 && drmGetCap(fd, DRM_CAP_ASYNC_PAGE_FLIP, &value) == 0 && value;
    }();
    return can;
}

static QHash<QString, int> g_content;                 // ustawione przez Kafla

static void applyContentType(QScreen *screen, int content)
{
    static const char *const names[] = { "No Data", "Photo", "Cinema", "Game" };
    auto *ks = screen ? dynamic_cast<QEglFSKmsScreen *>(screen->handle()) : nullptr;
    const int fd = driFd();
    drmModeObjectProperties *props = ks && fd > 0 ? drmModeObjectGetProperties(fd, ks->output().connector_id, DRM_MODE_OBJECT_CONNECTOR) : nullptr;
    for (uint32_t i = 0; props && i < props->count_props; ++i) {
        drmModePropertyRes *p = drmModeGetProperty(fd, props->props[i]);
        if (!p) continue;
        if (qstrcmp(p->name, "content type") == 0)
            for (int e = 0; e < p->count_enums; ++e)
                if (qstrcmp(p->enums[e].name, names[content]) == 0 && p->enums[e].value != props->prop_values[i]) {
                    const int error = drmModeObjectSetProperty(fd, ks->output().connector_id, DRM_MODE_OBJECT_CONNECTOR, p->prop_id, p->enums[e].value);
                    qInfo("kafel: KMS: %s: rodzaj treści dla monitora: %s%s", qPrintable(screen->name()), names[content], error ? " – karta odmówiła" : "");
                }
        drmModeFreeProperty(p);
    }
    if (props) drmModeFreeObjectProperties(props);
}

void setContentType(const QString &screen, int content)
{
    content = qBound(0, content, 3);
    if (g_content.value(screen) == content) return;
    g_content.insert(screen, content);
    if (showing()) applyContentType(screenNamed(screen), content);
}

QScreen *screenNamed(const QString &name)
{
    for (QScreen *s : QGuiApplication::screens())
        if (auto *ks = dynamic_cast<QEglFSKmsScreen *>(s->handle()); ks && ks->output().name == name) return s;
    return nullptr;
}

int currentMode(QScreen *screen)
{
    auto *ks = screen ? dynamic_cast<QEglFSKmsScreen *>(screen->handle()) : nullptr;
    return ks ? ks->output().mode : -1;
}

int findMode(QScreen *screen, int width, int height, double hz)
{
    auto *ks = screen ? dynamic_cast<QEglFSKmsScreen *>(screen->handle()) : nullptr;
    if (!ks) return -1;
    int best = -1;
    double diff = 0.6;
    const auto &modes = ks->output().modes;
    for (int i = 0; i < modes.size(); ++i)
        if (modes.at(i).hdisplay == width && modes.at(i).vdisplay == height)
            if (const double d = qAbs(modeHz(modes.at(i)) - hz); d < diff) { diff = d; best = i; }
    return best;
}

QString panelName()
{
    for (QScreen *s : QGuiApplication::screens())
        if (auto *ks = dynamic_cast<QEglFSKmsScreen *>(s->handle()); ks && internalName(ks->output().name)) return ks->output().name;
    // testy w maszynie: wirtualny ekran udaje panel laptopa
    return qEnvironmentVariable("KAFEL_TEST_PANEL");
}

QScreen *touchScreen()
{
    QScreen *panel = screenNamed(panelName());
    return panel && !ActiveScreens::isOff(panel) ? panel : QGuiApplication::primaryScreen();
}

QRectF panelImageArea()
{
    static QRectF area(0, 0, 1, 1);
    static int known = -1;                 // tryb, dla którego policzono obszar
    QScreen *scr = touchScreen();
    auto *ks = scr ? dynamic_cast<QEglFSKmsScreen *>(scr->handle()) : nullptr;
    if (!ks) return area;
    const QKmsOutput &o = ks->output();
    if (known == o.mode) return area;
    known = o.mode;
    area = QRectF(0, 0, 1, 1);
    if (o.mode < 0 || o.mode >= o.modes.size() || o.preferred_mode < 0 || o.preferred_mode >= o.modes.size()) return area;
    const drmModeModeInfo &m = o.modes.at(o.mode), &n = o.modes.at(o.preferred_mode);
    if (m.hdisplay == n.hdisplay && m.vdisplay == n.vdisplay) return area;
    // tylko panel wbudowany: zewnętrzny monitor skaluje obraz sam (na cały ekran), a dotyk ma i tak tylko laptop
    if (!internalName(o.name))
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

QString writeCursorAtlas(double scale, int degrees)
{
    const QString theme = CursorTheme::name();
    if (theme.isEmpty()) return {};
    int size = CursorTheme::baseSize();
    if (scale > 1.0) size = qRound(size * scale);
    size = qMin(size, 64);
    QString dir = qEnvironmentVariable("XDG_RUNTIME_DIR");
    if (dir.isEmpty()) dir = QDir::tempPath();
    const QString png = dir + QStringLiteral("/kafel-cursors-%1-%2.png").arg(size).arg(degrees);
    // Qt zapamiętuje nazwę tego pliku na zawsze – ta sama dla każdej skali i obrotu, zmienia się treść
    const QString json = dir + QStringLiteral("/kafel-cursors.json");
    const auto use = [&json](const QByteArray &text) {
        QFile f(json);
        if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate) || f.write(text) != text.size()) return QString();
        qputenv("QT_QPA_EGLFS_CURSOR", json.toUtf8());
        return json;
    };
    const int key = size * 1000 + degrees;
    // rozmiar już zapisany z tego motywu: przejście kursora między ekranami o różnej skali nie wczytuje go od nowa
    struct Written { QString theme; QByteArray json; };
    static QHash<int, Written> written;
    if (const Written w = written.value(key); w.theme == theme && !w.json.isEmpty() && QFile::exists(png)) return use(w.json);

    const int perRow = 8, cell = 64;
    QImage atlas(perRow * cell, ((Qt::LastCursor + perRow) / perRow) * cell, QImage::Format_ARGB32_Premultiplied);
    atlas.fill(Qt::transparent);
    QJsonArray hotSpots;
    QPainter painter(&atlas);
    int found = 0;
    for (int i = 0; i <= Qt::LastCursor; ++i) {
        QImage img; QPoint hot;
        if (CursorTheme::load(i, size, &img, &hot)) {
            // karta nakłada kursor na obraz już obrócony – razem z polem, żeby punkt aktywny dało się przeliczyć
            if (degrees) {
                QImage field(cell, cell, QImage::Format_ARGB32_Premultiplied);
                field.fill(Qt::transparent);
                QPainter(&field).drawImage(0, 0, img);
                img = field.transformed(QTransform().rotate(degrees));
                const int last = cell - 1;
                hot = degrees == 90 ? QPoint(last - hot.y(), hot.x()) : degrees == 180 ? QPoint(last - hot.x(), last - hot.y())
                                                                                      : QPoint(hot.y(), last - hot.x());
            }
            painter.drawImage((i % perRow) * cell, (i / perRow) * cell, img);
            ++found;
        }
        hotSpots.append(QJsonArray { hot.x(), hot.y() });
    }
    painter.end();
    if (!found) return {};
    if (!atlas.save(png, "PNG")) return {};
    const QByteArray text = QJsonDocument(QJsonObject { { QStringLiteral("image"), png }, { QStringLiteral("cursorsPerRow"), perRow },
                                         { QStringLiteral("hotSpots"), hotSpots } }).toJson();
    written.insert(key, { theme, text });
    qInfo("kafel: KMS: kursory z motywu %s (%d px, %d kształtów)", qPrintable(theme), size, found);
    return use(text);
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

void darkenOff()
{
    const int fd = int(reinterpret_cast<qintptr>(QGuiApplication::platformNativeInterface()->nativeResourceForIntegration("dri_fd")));
    for (QScreen *s : QGuiApplication::screens())
        if (auto *ks = dynamic_cast<QEglFSKmsScreen *>(s->handle()); ks && fd > 0 && ActiveScreens::isOff(s)) {
            drmModeSetCrtc(fd, ks->output().crtc_id, 0, 0, 0, nullptr, 0, nullptr);
            ks->output().mode_set = false;                  // po włączeniu pierwsza klatka ustawi tryb
        }
}

void setOutputsPower(bool on)
{
    for (QScreen *s : QGuiApplication::screens())
        if (auto *ks = dynamic_cast<QEglFSKmsScreen *>(s->handle()); ks && !ActiveScreens::isOff(s))
            ks->setPowerState(on ? QPlatformScreen::PowerStateOn : QPlatformScreen::PowerStateOff);
}

void resetModes()
{
    for (QScreen *s : QGuiApplication::screens())
        if (auto *ks = dynamic_cast<QEglFSKmsScreen *>(s->handle())) {
            ks->output().mode_set = false;
            ks->output().forced_plane_set = false;
        }
    // w tym czasie treść mogła się zmienić, a inna konsola – przestawić złącze
    for (auto it = g_content.cbegin(); it != g_content.cend(); ++it) applyContentType(screenNamed(it.key()), it.value());
}

}
