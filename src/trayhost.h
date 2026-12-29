#pragma once

#include <QAbstractListModel>
#include <QDBusContext>
#include <QDBusServiceWatcher>
#include <QHash>
#include <QImage>
#include <QMutex>
#include <QQuickImageProvider>
#include <QVariantList>

// Obrazy ikon (IconPixmap) przekazane przez aplikacje – image://traypix/<n>
class TrayPixProvider : public QQuickImageProvider
{
public:
    TrayPixProvider() : QQuickImageProvider(QQuickImageProvider::Image) {}
    QImage requestImage(const QString &id, QSize *size, const QSize &requested) override;
    void set(const QString &id, const QImage &img);
    void remove(const QString &id);
private:
    QMutex m_mutex;
    QHash<QString, QImage> m_images;
};

class TrayHost;

// org.kde.StatusNotifierWatcher – rejestr ikon aplikacji (StatusNotifierItem)
class StatusNotifierWatcher : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.StatusNotifierWatcher")
    Q_PROPERTY(QStringList RegisteredStatusNotifierItems READ items)
    Q_PROPERTY(bool IsStatusNotifierHostRegistered READ hostRegistered)
    Q_PROPERTY(int ProtocolVersion READ protocol)
public:
    explicit StatusNotifierWatcher(TrayHost *host);
    QStringList items() const { return m_items; }
    bool hostRegistered() const { return true; }
    int protocol() const { return 0; }
    void itemGone(const QString &key);
public slots:
    void RegisterStatusNotifierItem(const QString &service);
    void RegisterStatusNotifierHost(const QString &) {}
signals:
    void StatusNotifierItemRegistered(const QString &service);
    void StatusNotifierItemUnregistered(const QString &service);
    void StatusNotifierHostRegistered();
private:
    TrayHost *m_host;
    QStringList m_items;
};

// Model ikon zasobnika (aplikacje w tle) + akcje i menu (com.canonical.dbusmenu).
class TrayHost : public QAbstractListModel, protected QDBusContext
{
    Q_OBJECT
    Q_PROPERTY(bool active READ active NOTIFY activeChanged)   // czy to my jesteśmy StatusNotifierWatcherem
public:
    enum Roles { IdRole = Qt::UserRole + 1, TitleRole, IconRole, StatusRole, HasMenuRole };

    TrayHost(TrayPixProvider *pix, QObject *parent = nullptr);
    bool active() const { return m_active; }

    int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : m_items.size(); }
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    Q_INVOKABLE void activate(int row, int x, int y);
    Q_INVOKABLE void secondaryActivate(int row, int x, int y);
    // Menu: z dbusmenu → sygnał menuReady(row, lista); bez dbusmenu → ContextMenu aplikacji
    Q_INVOKABLE void showMenu(int row, int x, int y);
    Q_INVOKABLE void menuEvent(int row, int id);

    void addItem(const QString &service, const QString &path, const QString &owner);
    void removeItem(QString key);

    // z danych programu, dowolnego typu; to, co nie pasuje, jest pomijane
    static QImage largestPixmap(const QVariant &pixmaps);
    static QVariantList menuRows(const QVariant &layout);

signals:
    void activeChanged();
    void menuReady(int row, const QVariantList &items);

private slots:
    void onItemSignal();
    void onItemSignalStr(const QString &);

private:
    void start();
    struct Item {
        QString key, service, path, owner, id, title, iconName, themePath, status = QStringLiteral("Active"), menu;
        QString pixId;
    };
    int rowOf(const QString &key) const;
    void fetch(const QString &key);
    void applyProps(const QString &key, const QVariantMap &p);
    QString iconSource(const Item &it) const;

    TrayPixProvider *m_pix;
    QList<Item> m_items;
    QDBusServiceWatcher m_watcher;
    StatusNotifierWatcher *m_sniWatcher = nullptr;
    bool m_active = false;
    int m_pixCounter = 0;
};
