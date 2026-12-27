#include "notifications.h"
#include "translator.h"
#include "notedata.h"
#include "xdgactivation.h"

#include <QDBusConnection>
#include <QMutex>
#include <QTimer>

static QMutex s_pictureLock;
static QHash<QString, QImage> s_pictures;
static QStringList s_pictureOrder;

static QString storePicture(uint id, const QImage &image)
{
    static int serial = 0;
    const QString key = QStringLiteral("%1-%2").arg(id).arg(++serial);      // nowy adres = QML czyta obraz od nowa
    const QMutexLocker lock(&s_pictureLock);
    s_pictures.insert(key, image);
    s_pictureOrder << key;
    while (s_pictureOrder.size() > 60) s_pictures.remove(s_pictureOrder.takeFirst());      // lista na pasku ma 50 pozycji
    return QStringLiteral("image://note/") + key;
}

QImage NotificationServer::picture(const QString &key)
{
    const QMutexLocker lock(&s_pictureLock);
    return s_pictures.value(key);
}

NotificationServer::NotificationServer(QObject *parent) : QObject(parent)
{
    auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        return;
    if (!bus.registerService(QStringLiteral("org.freedesktop.Notifications"))) {
        qInfo("kafel: demon powiadomień już działa w sesji – własny wyłączony");
        return;
    }
    m_active = bus.registerObject(QStringLiteral("/org/freedesktop/Notifications"), this,
                                  QDBusConnection::ExportScriptableSlots | QDBusConnection::ExportScriptableSignals);
}

QStringList NotificationServer::GetCapabilities()
{
    return { QStringLiteral("body"), QStringLiteral("body-markup"), QStringLiteral("body-hyperlinks"), QStringLiteral("actions"), QStringLiteral("icon-static"),
             QStringLiteral("persistence"), QStringLiteral("sound"), QStringLiteral("inline-reply") };
}

uint NotificationServer::Notify(const QString &appName, uint replacesId, const QString &appIcon, const QString &summary,
                                const QString &body, const QStringList &actions, const QVariantMap &hints, int expireTimeout)
{
    while (m_nextId == 0 || m_live.contains(m_nextId) || m_nextId >= 900000) m_nextId = m_nextId >= 900000 ? 1 : m_nextId + 1;     // od 900000: dymki Kafla
    const uint id = replacesId ? replacesId : m_nextId++;
    const bool update = m_live.contains(id);
    const auto hint = [&](const char *a, const char *b = nullptr) {
        const QVariant v = hints.value(QLatin1String(a));
        return v.isValid() || !b ? v : hints.value(QLatin1String(b)); };

    QString app = hint("desktop-entry").toString().trimmed();
    if (app.endsWith(QLatin1String(".desktop"))) app.chop(8);
    if (app.isEmpty()) app = appName.trimmed();
    app.truncate(100);
    const QVariantMap rule = m_config.value(QStringLiteral("apps")).toMap().value(app).toMap();
    if (!app.isEmpty() && rule.isEmpty()) emit appSeen(app, appName.isEmpty() ? app : appName.left(100), hint("desktop-entry").toString().isEmpty() ? appIcon : app);
    const QString show = rule.value(QStringLiteral("show"), QStringLiteral("all")).toString();
    if (show == QLatin1String("off")) {
        m_live.remove(id);
        emit closed(id);                                                // wersja sprzed wyłączenia programu
        QTimer::singleShot(0, this, [this, id] { emit NotificationClosed(id, 1); });   // po odpowiedzi z numerem
        return id;
    }

    // akcje: pary klucz, etykieta; „default” = kliknięcie dymka, „inline-reply” = pole odpowiedzi
    Live live;
    QVariantList buttons;
    bool hasDefault = false;
    QString replyLabel;
    for (int i = 0; i + 1 < actions.size(); i += 2) {
        const QString &key = actions.at(i), &label = actions.at(i + 1);
        live.keys << key;
        if (key == QLatin1String("default")) hasDefault = true;
        else if (key == QLatin1String("inline-reply")) { live.reply = true; replyLabel = label.isEmpty() ? tl("Odpowiedz") : label; }
        else if (!label.isEmpty() && buttons.size() < 3) buttons << QVariantMap{ { "key", key }, { "label", label } };
    }
    if (live.reply) {
        if (buttons.size() > 2) buttons.removeLast();
        buttons.prepend(QVariantMap{ { "key", "inline-reply" }, { "label", replyLabel } });
    }
    const int urgency = hint("urgency").isValid() ? hint("urgency").toInt() : 1;
    live.appId = hint("desktop-entry").toString();
    live.resident = hint("resident").toBool();
    live.expires = expireTimeout > 0 || hint("transient").toBool();
    m_live.insert(id, live);

    // kolejność ze specyfikacji: image-data, image-path, app_icon, icon_data
    QImage picture = NoteData::image(hint("image-data", "image_data"));
    QString icon = NoteData::icon(hint("image-path", "image_path").toString());
    if (icon.isEmpty()) icon = NoteData::icon(appIcon);
    if (picture.isNull() && icon.isEmpty()) picture = NoteData::image(hint("icon_data"));
    if (picture.isNull() && icon.isEmpty()) icon = live.appId;

    const bool loud = !m_config.value(QStringLiteral("dnd")).toBool() || urgency == 2 || rule.value(QStringLiteral("priority")).toBool();
    // pilne zostają na ekranie do kliknięcia, pozostałe bez podanego czasu – 6 s, a „bez końca” – 15 s (potem są na liście)
    const int timeout = expireTimeout > 0 ? qMax(expireTimeout, 1000) : urgency == 2 ? 0 : expireTimeout == 0 ? 15000 : 6000;
    const QVariant value = hint("value");                                // postęp 0–100 (notify-send -h int:value:40)
    const int progress = value.isValid() && value.canConvert<int>() ? std::clamp(value.toInt(), 0, 100) : -1;
    emit notified({ { "nid", id }, { "progress", progress }, { "app", appName.left(100) }, { "icon", icon }, { "picture", picture.isNull() ? QString() : storePicture(id, picture) },
                    { "summary", summary.left(500) }, { "body", NoteData::body(body) }, { "timeout", timeout }, { "actions", buttons }, { "hasDefault", hasDefault },
                    { "reply", live.reply }, { "replyHint", hint("x-kde-reply-placeholder-text").toString().left(100) },
                    { "replyLabel", hint("x-kde-reply-submit-button-text").toString().left(40) }, { "banner", loud && show == QLatin1String("all") } });

    // dźwięk: raz na powiadomienie; zmiana treści (postęp pobierania) gra tylko wtedy, gdy program o to prosi
    const QString file = NoteData::icon(hint("sound-file").toString()), name = hint("sound-name").toString();
    const bool asked = !file.isEmpty() || !name.isEmpty();
    if (loud && show == QLatin1String("all") && m_config.value(QStringLiteral("sounds"), true).toBool() && rule.value(QStringLiteral("sound"), true).toBool()
        && !hint("suppress-sound").toBool() && (asked || (!update && urgency > 0)))
        emit soundWanted(name.isEmpty() && urgency == 2 ? QStringLiteral("dialog-warning") : name, file);
    return id;
}

void NotificationServer::CloseNotification(uint id)
{
    if (m_live.contains(id)) dismiss(id, 3);
}

void NotificationServer::dismiss(uint id, uint reason)
{
    if (!m_live.remove(id)) return;
    emit closed(id);
    emit NotificationClosed(id, reason);
}

void NotificationServer::expired(uint id)
{
    if (m_live.value(id).expires) dismiss(id, 1);
}

void NotificationServer::invoke(uint id, const QString &actionKey)
{
    const Live live = m_live.value(id);
    if (!live.keys.contains(actionKey)) { dismiss(id, 2); return; }
    // użytkownik kliknął: program może przenieść swoje okno na wierzch (xdg-activation)
    if (XdgActivation *xa = XdgActivation::instance())
        emit ActivationToken(id, xa->issueToken(live.appId));
    emit ActionInvoked(id, actionKey);
    if (!live.resident) dismiss(id, 2);
}

void NotificationServer::reply(uint id, const QString &text)
{
    const Live live = m_live.value(id);
    if (!live.reply || text.trimmed().isEmpty()) return;
    emit NotificationReplied(id, text);
    if (!live.resident) dismiss(id, 2);
}

void NotificationServer::GetServerInformation(QString &name, QString &vendor, QString &version, QString &specVersion)
{
    name = QStringLiteral("Kafel");
    vendor = QStringLiteral("Kafel");
    version = QStringLiteral(KAFEL_VERSION);
    specVersion = QStringLiteral("1.2");
}
