#pragma once

#include <QDBusAbstractAdaptor>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusUnixFileDescriptor>
#include <QObject>
#include <QVariantMap>

#include "screenshots.h"

// Interfejs zrzutów KWin (org.kde.KWin.ScreenShot2 – Spectacle 6.x, ScreenShot3 – nowsze): Spectacle wybiera go,
// gdy usługa jest na magistrali. Dostęp jak w KWin: tylko programy z X-KDE-DBUS-Restricted-Interfaces w pliku
// .desktop (Spectacle ma tam org.kde.KWin.ScreenShot2) – inny proces nie zrobi zrzutu po cichu.
class KWinScreenShot : public QObject
{
    Q_OBJECT
public:
    explicit KWinScreenShot(QObject *parent = nullptr);
    bool active() const { return m_active; }

    // wspólne dla wersji 2 i 3: wynik do rury (v2) albo deskryptora pamięci (v3)
    void run(int version, const QDBusMessage &msg, int pipeFd,
             const std::function<void(const Screenshots::Options &, Screenshots::Done, Screenshots::Fail)> &capture);
    static Screenshots::Options options(const QVariantMap &opts, const QDBusMessage &msg);
    static bool authorized(const QDBusMessage &msg, const QString &interface);

private:
    bool m_active = false;
};

class ScreenShot2Adaptor : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.KWin.ScreenShot2")
    Q_PROPERTY(uint Version READ version)
public:
    ScreenShot2Adaptor(QObject *host, KWinScreenShot *owner) : QDBusAbstractAdaptor(host), m_owner(owner) {}
    uint version() const { return 5; }

public slots:
    QVariantMap CaptureWindow(const QString &handle, const QVariantMap &options, const QDBusUnixFileDescriptor &pipe, const QDBusMessage &msg);
    QVariantMap CaptureActiveWindow(const QVariantMap &options, const QDBusUnixFileDescriptor &pipe, const QDBusMessage &msg);
    QVariantMap CaptureArea(int x, int y, uint width, uint height, const QVariantMap &options, const QDBusUnixFileDescriptor &pipe, const QDBusMessage &msg);
    QVariantMap CaptureScreen(const QString &name, const QVariantMap &options, const QDBusUnixFileDescriptor &pipe, const QDBusMessage &msg);
    QVariantMap CaptureActiveScreen(const QVariantMap &options, const QDBusUnixFileDescriptor &pipe, const QDBusMessage &msg);
    QVariantMap CaptureInteractive(uint kind, const QVariantMap &options, const QDBusUnixFileDescriptor &pipe, const QDBusMessage &msg);
    QVariantMap CaptureWorkspace(const QVariantMap &options, const QDBusUnixFileDescriptor &pipe, const QDBusMessage &msg);

private:
    KWinScreenShot *m_owner;
};

class ScreenShot3Adaptor : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.KWin.ScreenShot3")
    Q_PROPERTY(uint Version READ version)
public:
    ScreenShot3Adaptor(QObject *host, KWinScreenShot *owner) : QDBusAbstractAdaptor(host), m_owner(owner) {}
    uint version() const { return 1; }

public slots:
    QDBusUnixFileDescriptor CaptureWindow(const QString &handle, const QVariantMap &options, const QDBusMessage &msg, QVariantMap &results);
    QDBusUnixFileDescriptor CaptureActiveWindow(const QVariantMap &options, const QDBusMessage &msg, QVariantMap &results);
    QDBusUnixFileDescriptor CaptureArea(int x, int y, uint width, uint height, const QVariantMap &options, const QDBusMessage &msg, QVariantMap &results);
    QDBusUnixFileDescriptor CaptureScreen(const QString &name, const QVariantMap &options, const QDBusMessage &msg, QVariantMap &results);
    QDBusUnixFileDescriptor CaptureActiveScreen(const QVariantMap &options, const QDBusMessage &msg, QVariantMap &results);
    QDBusUnixFileDescriptor CaptureInteractive(uint kind, const QVariantMap &options, const QDBusMessage &msg, QVariantMap &results);
    QDBusUnixFileDescriptor CaptureWorkspace(const QVariantMap &options, const QDBusMessage &msg, QVariantMap &results);

private:
    KWinScreenShot *m_owner;
};

// Portal org.freedesktop.impl.portal.Screenshot (v2) na obiekcie portalu Kafla: flameshot, ksnip, programy z Flatpaka
// (zrzut do pliku) i próbnik koloru (GIMP, Inkscape). Bez zgody z magazynu uprawnień – zawsze wybór na ekranie.
class ScreenshotPortalAdaptor : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.impl.portal.Screenshot")
    Q_PROPERTY(uint version READ version)
public:
    explicit ScreenshotPortalAdaptor(QObject *host) : QDBusAbstractAdaptor(host) {}
    uint version() const { return 2; }

public slots:
    uint Screenshot(const QDBusObjectPath &handle, const QString &appId, const QString &parentWindow,
                    const QVariantMap &options, const QDBusMessage &msg, QVariantMap &results);
    uint PickColor(const QDBusObjectPath &handle, const QString &appId, const QString &parentWindow,
                   const QVariantMap &options, const QDBusMessage &msg, QVariantMap &results);
};
