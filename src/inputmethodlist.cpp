#include "inputmethodlist.h"

#include <QStandardPaths>
#include <QVariantMap>

namespace {
QString ibusPanel()
{
    return QStandardPaths::findExecutable(QStringLiteral("ibus-ui-gtk3"), { QStringLiteral("/usr/libexec"), QStringLiteral("/usr/lib/ibus"), QStringLiteral("/usr/lib/ibus/libexec") });
}
}

QString InputMethodList::label(const QString &id) { return id == QLatin1String("ibus") ? QStringLiteral("IBus") : QStringLiteral("Fcitx 5"); }

QStringList InputMethodList::command(const QString &id)
{
    if (id == QLatin1String("fcitx5")) {
        const QString exe = QStandardPaths::findExecutable(QStringLiteral("fcitx5"));
        return exe.isEmpty() ? QStringList() : QStringList { exe, QStringLiteral("--replace") };       // autostart systemu mógł być pierwszy
    }
    if (id == QLatin1String("ibus")) {
        const QString exe = ibusPanel();
        if (exe.isEmpty() || QStandardPaths::findExecutable(QStringLiteral("ibus-daemon")).isEmpty()) return {};
        return { exe, QStringLiteral("--enable-wayland-im"), QStringLiteral("--exec-daemon"), QStringLiteral("--daemon-args"), QStringLiteral("--xim --panel disable --replace") };
    }
    return {};
}

QVariantList InputMethodList::available()
{
    QVariantList out;
    for (const auto &[id, setup] : { std::pair { "fcitx5", "fcitx5-configtool" }, { "ibus", "ibus-setup" } })
        if (!command(QLatin1String(id)).isEmpty())
            out << QVariantMap { { "id", id }, { "label", label(QLatin1String(id)) }, { "setup", QStandardPaths::findExecutable(QLatin1String(setup)).isEmpty() ? "" : setup } };
    return out;
}
