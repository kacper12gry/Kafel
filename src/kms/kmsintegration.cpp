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
#include <QtEglFsKmsSupport/private/qeglfskmsscreen_p.h>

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

void resetModes()
{
    for (QScreen *s : QGuiApplication::screens())
        if (auto *ks = dynamic_cast<QEglFSKmsScreen *>(s->handle())) {
            ks->output().mode_set = false;
            ks->output().forced_plane_set = false;
        }
}

}
