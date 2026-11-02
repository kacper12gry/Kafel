#include "trayhost.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusVariant>
#include <QFile>
#include <QDebug>

static const char kItemIface[] = "org.kde.StatusNotifierItem";
static const char kMenuIface[] = "com.canonical.dbusmenu";

// ---------- obrazy ----------
QImage TrayPixProvider::requestImage(const QString &id, QSize *size, const QSize &)
{
    QMutexLocker l(&m_mutex);
    const QImage img = m_images.value(id);
    if (size) *size = img.size();
    return img;
}
void TrayPixProvider::set(const QString &id, const QImage &img) { QMutexLocker l(&m_mutex); m_images.insert(id, img); }
void TrayPixProvider::remove(const QString &id) { QMutexLocker l(&m_mutex); m_images.remove(id); }

// ---------- watcher ----------
StatusNotifierWatcher::StatusNotifierWatcher(TrayHost *host) : QObject(host), m_host(host) {}

void StatusNotifierWatcher::RegisterStatusNotifierItem(const QString &arg)
{
    QString service = arg, path = QStringLiteral("/StatusNotifierItem");
    if (arg.startsWith(QLatin1Char('/'))) {          // przekazano samą ścieżkę – usługa to nadawca
        service = message().service();
        path = arg;
    } else if (const int slash = arg.indexOf(QLatin1Char('/')); slash > 0) {
        service = arg.left(slash);
        path = arg.mid(slash);
    }
    const QString key = service + path;
    if (m_items.contains(key)) return;
    m_items << key;
    m_host->addItem(service, path);
    emit StatusNotifierItemRegistered(key);
}

void StatusNotifierWatcher::itemGone(const QString &key)
{
    if (m_items.removeAll(key))
        emit StatusNotifierItemUnregistered(key);
}

// ---------- model ----------
TrayHost::TrayHost(TrayPixProvider *pix, QObject *parent)
    : QAbstractListModel(parent), m_pix(pix),
      m_watcher(QString(), QDBusConnection::sessionBus(), QDBusServiceWatcher::WatchForUnregistration)
{
    auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        qWarning("kafel: brak magistrali sesji D-Bus – zasobnik aplikacji wyłączony");
        return;
    }
    m_sniWatcher = new StatusNotifierWatcher(this);
    if (!bus.registerService(QStringLiteral("org.kde.StatusNotifierWatcher"))) {
        qInfo("kafel: StatusNotifierWatcher już działa w sesji – zasobnik aplikacji wyłączony");
        return;
    }
    bus.registerObject(QStringLiteral("/StatusNotifierWatcher"), m_sniWatcher,
                       QDBusConnection::ExportAllSlots | QDBusConnection::ExportAllProperties | QDBusConnection::ExportAllSignals);
    bus.registerService(QStringLiteral("org.kde.StatusNotifierHost-%1").arg(QCoreApplication::applicationPid()));
    m_active = true;
    emit m_sniWatcher->StatusNotifierHostRegistered();

    connect(&m_watcher, &QDBusServiceWatcher::serviceUnregistered, this, [this](const QString &svc) {
        for (int i = m_items.size() - 1; i >= 0; --i)
            if (m_items[i].service == svc) removeItem(m_items[i].key);
    });
}

QHash<int, QByteArray> TrayHost::roleNames() const
{
    return { { IdRole, "itemId" }, { TitleRole, "title" }, { IconRole, "icon" },
             { StatusRole, "status" }, { HasMenuRole, "hasMenu" } };
}

QVariant TrayHost::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_items.size()) return {};
    const Item &it = m_items[index.row()];
    switch (role) {
    case IdRole: return it.id;
    case TitleRole: return it.title.isEmpty() ? it.id : it.title;
    case IconRole: return iconSource(it);
    case StatusRole: return it.status;
    case HasMenuRole: return !it.menu.isEmpty();
    }
    return {};
}

QString TrayHost::iconSource(const Item &it) const
{
    if (!it.pixId.isEmpty())
        return QStringLiteral("image://traypix/") + it.pixId;
    if (!it.iconName.isEmpty()) {
        if (!it.themePath.isEmpty())
            for (const char *ext : { ".png", ".svg" }) {
                const QString f = it.themePath + QLatin1Char('/') + it.iconName + QLatin1String(ext);
                if (QFile::exists(f)) return QStringLiteral("image://icon/") + f;
            }
        return QStringLiteral("image://icon/") + it.iconName;
    }
    return QStringLiteral("image://icon/application-x-executable");
}

int TrayHost::rowOf(const QString &key) const
{
    for (int i = 0; i < m_items.size(); ++i)
        if (m_items[i].key == key) return i;
    return -1;
}

void TrayHost::addItem(const QString &service, const QString &path)
{
    const QString key = service + path;
    if (rowOf(key) >= 0) return;
    beginInsertRows({}, m_items.size(), m_items.size());
    Item it;
    it.key = key; it.service = service; it.path = path;
    m_items << it;
    endInsertRows();

    m_watcher.addWatchedService(service);
    auto bus = QDBusConnection::sessionBus();
    for (const char *sig : { "NewIcon", "NewAttentionIcon", "NewTitle", "NewOverlayIcon" })
        bus.connect(service, path, QLatin1String(kItemIface), QLatin1String(sig), this, SLOT(onItemSignal()));
    bus.connect(service, path, QLatin1String(kItemIface), QStringLiteral("NewStatus"), this, SLOT(onItemSignalStr(QString)));
    fetch(key);
}

void TrayHost::removeItem(const QString &key)
{
    const int r = rowOf(key);
    if (r < 0) return;
    beginRemoveRows({}, r, r);
    if (!m_items[r].pixId.isEmpty()) m_pix->remove(m_items[r].pixId);
    const QString svc = m_items[r].service;
    m_items.removeAt(r);
    endRemoveRows();
    if (m_sniWatcher) m_sniWatcher->itemGone(key);
    bool still = false;
    for (const Item &i : std::as_const(m_items)) still |= i.service == svc;
    if (!still) m_watcher.removeWatchedService(svc);
}

void TrayHost::onItemSignal()
{
    if (!calledFromDBus()) return;
    for (const Item &it : std::as_const(m_items))
        if (it.path == message().path()) fetch(it.key);
}
void TrayHost::onItemSignalStr(const QString &) { onItemSignal(); }

void TrayHost::fetch(const QString &key)
{
    const int r = rowOf(key);
    if (r < 0) return;
    auto msg = QDBusMessage::createMethodCall(m_items[r].service, m_items[r].path,
                                              QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("GetAll"));
    msg << QString::fromLatin1(kItemIface);
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(msg), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, key](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        const QDBusMessage reply = w->reply();
        if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().isEmpty()) {
            removeItem(key);    // aplikacja nie implementuje interfejsu
            return;
        }
        applyProps(key, qdbus_cast<QVariantMap>(reply.arguments().first()));
    });
}

void TrayHost::applyProps(const QString &key, const QVariantMap &p)
{
    const int r = rowOf(key);
    if (r < 0) return;
    Item &it = m_items[r];
    it.id = p.value(QStringLiteral("Id")).toString();
    it.title = p.value(QStringLiteral("Title")).toString();
    it.status = p.value(QStringLiteral("Status"), QStringLiteral("Active")).toString();
    it.themePath = p.value(QStringLiteral("IconThemePath")).toString();
    const bool attention = it.status == QLatin1String("NeedsAttention");
    it.iconName = p.value(attention && !p.value(QStringLiteral("AttentionIconName")).toString().isEmpty()
                          ? QStringLiteral("AttentionIconName") : QStringLiteral("IconName")).toString();
    const QVariant menu = p.value(QStringLiteral("Menu"));
    it.menu = menu.canConvert<QDBusObjectPath>() ? menu.value<QDBusObjectPath>().path() : menu.toString();
    if (it.menu == QLatin1String("/")) it.menu.clear();

    // IconPixmap: a(iiay) – największy obraz, ARGB32 w kolejności sieciowej
    QImage best;
    const QVariant pv = p.value(QStringLiteral("IconPixmap"));
    if (pv.canConvert<QDBusArgument>()) {
        const QDBusArgument arg = pv.value<QDBusArgument>();
        arg.beginArray();
        while (!arg.atEnd()) {
            int w = 0, h = 0; QByteArray d;
            arg.beginStructure(); arg >> w >> h >> d; arg.endStructure();
            if (w > 0 && h > 0 && d.size() >= w * h * 4 && w > best.width()) {
                QImage img(w, h, QImage::Format_ARGB32);
                const uchar *s = reinterpret_cast<const uchar *>(d.constData());
                for (int i = 0; i < w * h; ++i) {
                    const uchar *px = s + i * 4;     // A R G B
                    reinterpret_cast<QRgb *>(img.bits())[i] = qRgba(px[1], px[2], px[3], px[0]);
                }
                best = img;
            }
        }
        arg.endArray();
    }
    if (!it.pixId.isEmpty()) { m_pix->remove(it.pixId); it.pixId.clear(); }
    if (it.iconName.isEmpty() && !best.isNull()) {
        it.pixId = QString::number(++m_pixCounter);
        m_pix->set(it.pixId, best);
    }
    emit dataChanged(index(r), index(r));
}

// ---------- akcje ----------
void TrayHost::activate(int row, int x, int y)
{
    if (row < 0 || row >= m_items.size()) return;
    auto m = QDBusMessage::createMethodCall(m_items[row].service, m_items[row].path, QLatin1String(kItemIface), QStringLiteral("Activate"));
    m << x << y;
    QDBusConnection::sessionBus().asyncCall(m);
}
void TrayHost::secondaryActivate(int row, int x, int y)
{
    if (row < 0 || row >= m_items.size()) return;
    auto m = QDBusMessage::createMethodCall(m_items[row].service, m_items[row].path, QLatin1String(kItemIface), QStringLiteral("SecondaryActivate"));
    m << x << y;
    QDBusConnection::sessionBus().asyncCall(m);
}

// Węzeł układu menu: (ia{sv}av) → {id, props, children}
static QVariantMap parseNode(const QDBusArgument &arg)
{
    QVariantMap node;
    int id = 0; QVariantMap props;
    arg.beginStructure();
    arg >> id >> props;
    QVariantList kids;
    arg.beginArray();
    while (!arg.atEnd()) {
        QDBusVariant v; arg >> v;
        const QVariant inner = v.variant();
        if (inner.canConvert<QDBusArgument>())
            kids << parseNode(inner.value<QDBusArgument>());
    }
    arg.endArray();
    arg.endStructure();
    node[QStringLiteral("id")] = id; node[QStringLiteral("props")] = props; node[QStringLiteral("children")] = kids;
    return node;
}

static void flatten(const QVariantMap &node, int depth, QVariantList &out)
{
    const QVariantList kids = node[QStringLiteral("children")].toList();
    for (const QVariant &kv : kids) {
        const QVariantMap k = kv.toMap();
        const QVariantMap p = k[QStringLiteral("props")].toMap();
        if (!p.value(QStringLiteral("visible"), true).toBool()) continue;
        QVariantMap e;
        e[QStringLiteral("id")] = k[QStringLiteral("id")];
        e[QStringLiteral("depth")] = depth;
        if (p.value(QStringLiteral("type")).toString() == QLatin1String("separator")) {
            e[QStringLiteral("separator")] = true;
        } else {
            QString label = p.value(QStringLiteral("label")).toString();
            label.replace(QLatin1String("__"), QLatin1String("\x01")).remove(QLatin1Char('_')).replace(QLatin1Char('\x01'), QLatin1Char('_'));
            e[QStringLiteral("label")] = label;
            e[QStringLiteral("separator")] = false;
            e[QStringLiteral("enabled")] = p.value(QStringLiteral("enabled"), true).toBool();
            e[QStringLiteral("checked")] = p.value(QStringLiteral("toggle-state"), 0).toInt() == 1
                                           && !p.value(QStringLiteral("toggle-type")).toString().isEmpty();
        }
        const bool sub = !k[QStringLiteral("children")].toList().isEmpty();
        e[QStringLiteral("header")] = sub;
        out << e;
        if (sub) flatten(k, depth + 1, out);
    }
}

void TrayHost::showMenu(int row, int x, int y)
{
    if (row < 0 || row >= m_items.size()) return;
    const Item it = m_items[row];
    auto bus = QDBusConnection::sessionBus();
    if (it.menu.isEmpty()) {
        auto m = QDBusMessage::createMethodCall(it.service, it.path, QLatin1String(kItemIface), QStringLiteral("ContextMenu"));
        m << x << y;
        bus.asyncCall(m);
        return;
    }
    auto about = QDBusMessage::createMethodCall(it.service, it.menu, QLatin1String(kMenuIface), QStringLiteral("AboutToShow"));
    about << 0;
    auto *aw = new QDBusPendingCallWatcher(bus.asyncCall(about), this);
    connect(aw, &QDBusPendingCallWatcher::finished, this, [this, it, row](QDBusPendingCallWatcher *aw) {
        aw->deleteLater();    // wynik AboutToShow pomijamy – i tak pobieramy układ
        auto get = QDBusMessage::createMethodCall(it.service, it.menu, QLatin1String(kMenuIface), QStringLiteral("GetLayout"));
        get << 0 << -1 << QStringList();
        auto *gw = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(get), this);
        connect(gw, &QDBusPendingCallWatcher::finished, this, [this, row](QDBusPendingCallWatcher *gw) {
            gw->deleteLater();
            const QDBusMessage r = gw->reply();
            if (r.type() != QDBusMessage::ReplyMessage || r.arguments().size() < 2) return;
            QVariantList flat;
            flatten(parseNode(r.arguments().at(1).value<QDBusArgument>()), 0, flat);
            emit menuReady(row, flat);
        });
    });
}

void TrayHost::menuEvent(int row, int id)
{
    if (row < 0 || row >= m_items.size() || m_items[row].menu.isEmpty()) return;
    auto m = QDBusMessage::createMethodCall(m_items[row].service, m_items[row].menu, QLatin1String(kMenuIface), QStringLiteral("Event"));
    m << id << QStringLiteral("clicked") << QVariant::fromValue(QDBusVariant(0)) << quint32(QDateTime::currentSecsSinceEpoch());
    QDBusConnection::sessionBus().asyncCall(m);
}
