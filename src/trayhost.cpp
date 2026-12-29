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
#include <QDir>
#include <QFile>
#include <QDebug>
#include <QIcon>

#include <algorithm>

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
    m_host->addItem(service, path, message().service());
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
    connect(&m_watcher, &QDBusServiceWatcher::serviceUnregistered, this, [this](const QString &svc) {
        for (int i = m_items.size() - 1; i >= 0; --i)
            if (m_items[i].service == svc) removeItem(m_items[i].key);
    });
    // Zajęta nazwa: czekamy w kolejce. Po awarii magistrala jeszcze przez chwilę trzyma ją dla poprzedniego Kafla –
    // bez kolejki zasobnik nie działał już do wylogowania.
    const QString name = QStringLiteral("org.kde.StatusNotifierWatcher");
    connect(bus.interface(), &QDBusConnectionInterface::serviceRegistered, this, [this, name](const QString &got) {
        if (got == name) start();
    });
    const auto reply = bus.interface()->registerService(name, QDBusConnectionInterface::QueueService);
    if (reply.isValid() && reply.value() == QDBusConnectionInterface::ServiceRegistered)
        start();
    else
        qInfo("kafel: StatusNotifierWatcher już działa w sesji – zasobnik aplikacji czeka na zwolnienie nazwy");
}

void TrayHost::start()
{
    if (m_active) return;
    auto bus = QDBusConnection::sessionBus();
    bus.registerObject(QStringLiteral("/StatusNotifierWatcher"), m_sniWatcher,
                       QDBusConnection::ExportAllSlots | QDBusConnection::ExportAllProperties | QDBusConnection::ExportAllSignals);
    bus.registerService(QStringLiteral("org.kde.StatusNotifierHost-%1").arg(QCoreApplication::applicationPid()));
    m_active = true;
    emit activeChanged();
    emit m_sniWatcher->StatusNotifierHostRegistered();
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

// Ikona z katalogu podanego przez program (IconThemePath): wprost albo w układzie motywu, np. hicolor/22x22/status/nazwa.png
// (największa) – ale jeśli ma ją motyw użytkownika, to on jest pierwszy. Pusty = szukać w motywie.
static QString iconIn(const QString &dir, const QString &name)
{
    const auto file = [&name](const QString &in) -> QString {
        for (const char *ext : { ".png", ".svg" })
            if (const QString f = in + QLatin1Char('/') + name + QLatin1String(ext); QFile::exists(f)) return f;
        return {};
    };
    if (const QString f = file(dir); !f.isEmpty() || QIcon::hasThemeIcon(name)) return f;
    QString best;
    int bestSize = -1;
    const QDir theme(dir + QStringLiteral("/hicolor"));
    for (const QString &size : theme.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const int px = size == QLatin1String("scalable") ? 1024 : size.section(QLatin1Char('x'), 0, 0).toInt();
        if (px <= bestSize) continue;
        for (const QString &context : QDir(theme.filePath(size)).entryList(QDir::Dirs | QDir::NoDotAndDotDot))
            if (const QString f = file(theme.filePath(size) + QLatin1Char('/') + context); !f.isEmpty()) { best = f; bestSize = px; break; }
    }
    return best;
}

QString TrayHost::iconSource(const Item &it) const
{
    if (!it.pixId.isEmpty())
        return QStringLiteral("image://traypix/") + it.pixId;
    if (!it.iconName.isEmpty()) {
        if (!it.themePath.isEmpty())
            if (const QString f = iconIn(it.themePath, it.iconName); !f.isEmpty()) return QStringLiteral("image://icon/") + f;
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

void TrayHost::addItem(const QString &service, const QString &path, const QString &owner)
{
    const QString key = service + path;
    if (rowOf(key) >= 0) return;
    beginInsertRows({}, m_items.size(), m_items.size());
    Item it;
    it.key = key; it.service = service; it.path = path; it.owner = owner;
    m_items << it;
    endInsertRows();

    m_watcher.addWatchedService(service);
    auto bus = QDBusConnection::sessionBus();
    for (const char *sig : { "NewIcon", "NewAttentionIcon", "NewTitle", "NewOverlayIcon" })
        bus.connect(service, path, QLatin1String(kItemIface), QLatin1String(sig), this, SLOT(onItemSignal()));
    bus.connect(service, path, QLatin1String(kItemIface), QStringLiteral("NewStatus"), this, SLOT(onItemSignalStr(QString)));
    fetch(key);
}

// Klucz przez wartość: wywołujący podaje pole wpisu, który tu znika.
void TrayHost::removeItem(QString key)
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
    // nadawca to nazwa unikalna (:1.42); ikonę mógł zgłosić ktoś inny niż jej program – wtedy pytamy wszystkie z tą ścieżką
    const QString path = message().path(), sender = message().service();
    const auto from = [&](const Item &it) { return it.path == path && (it.owner == sender || it.service == sender); };
    const bool known = std::any_of(m_items.cbegin(), m_items.cend(), from);
    for (const Item &it : std::as_const(m_items))
        if (known ? from(it) : it.path == path) fetch(it.key);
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
        const QDBusError::ErrorType e = QDBusError(reply).type();
        if (reply.type() == QDBusMessage::ReplyMessage && reply.signature() == QLatin1String("a{sv}"))
            applyProps(key, qdbus_cast<QVariantMap>(reply.arguments().first()));
        else if (e != QDBusError::NoReply && e != QDBusError::Timeout && e != QDBusError::TimedOut)
            removeItem(key);    // program nie ma tego interfejsu; zajęty i spóźniony zachowuje ikonę
    });
}

// Rozpakowanie innego typu niż oczekiwany kończy proces w libdbus, a pole może mieć dowolny typ – stąd sprawdzanie podpisu.
static bool typed(const QVariant &v, const char *signature)
{
    return v.userType() == qMetaTypeId<QDBusArgument>() && v.value<QDBusArgument>().currentSignature() == QLatin1String(signature);
}

// a(iiay) – największy obraz, ARGB32 w kolejności sieciowej
QImage TrayHost::largestPixmap(const QVariant &pixmaps)
{
    constexpr int kMax = 1024;
    QImage best;
    if (!typed(pixmaps, "a(iiay)")) return best;
    const QDBusArgument arg = pixmaps.value<QDBusArgument>();
    arg.beginArray();
    while (!arg.atEnd()) {
        int w = 0, h = 0; QByteArray d;
        arg.beginStructure(); arg >> w >> h >> d; arg.endStructure();
        if (w <= best.width() || h <= 0 || w > kMax || h > kMax || d.size() < qsizetype(w) * h * 4) continue;
        QImage img(w, h, QImage::Format_ARGB32);
        const uchar *px = reinterpret_cast<const uchar *>(d.constData());
        for (int y = 0; y < h; ++y) {
            auto *line = reinterpret_cast<QRgb *>(img.scanLine(y));
            for (int x = 0; x < w; ++x, px += 4) line[x] = qRgba(px[1], px[2], px[3], px[0]);
        }
        best = img;
    }
    arg.endArray();
    return best;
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

    const QImage best = largestPixmap(p.value(QStringLiteral("IconPixmap")));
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
static constexpr char kNode[] = "(ia{sv}av)";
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
        if (typed(inner, kNode)) kids << parseNode(inner.value<QDBusArgument>());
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

QVariantList TrayHost::menuRows(const QVariant &layout)
{
    QVariantList flat;
    if (typed(layout, kNode)) flatten(parseNode(layout.value<QDBusArgument>()), 0, flat);
    return flat;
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
            emit menuReady(row, menuRows(r.arguments().at(1)));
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
