// Zasobnik: ikony i menu programów na prywatnej magistrali. Program może przysłać dane dowolnego typu i zniknąć w każdej
// chwili – pulpit ma to przeżyć, a reszta ikon zostać.
#include "../src/trayhost.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMetaType>
#include <QDBusVirtualObject>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QIcon>
#include <QProcess>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

struct Pix { int w = 0, h = 0; QByteArray d; };
struct Pair { QString a, b; };
struct Half { int w = 0, h = 0; };
struct Node { int id = 0; QVariantMap props; QVariantList kids; };
struct BadNode { int id = 0; QVariantMap props; QStringList kids; };
Q_DECLARE_METATYPE(Pix)
Q_DECLARE_METATYPE(Pair)
Q_DECLARE_METATYPE(Half)
Q_DECLARE_METATYPE(Node)
Q_DECLARE_METATYPE(BadNode)
QDBusArgument &operator<<(QDBusArgument &a, const Pix &p) { a.beginStructure(); a << p.w << p.h << p.d; a.endStructure(); return a; }
const QDBusArgument &operator>>(const QDBusArgument &a, Pix &) { return a; }
QDBusArgument &operator<<(QDBusArgument &a, const Pair &p) { a.beginStructure(); a << p.a << p.b; a.endStructure(); return a; }
const QDBusArgument &operator>>(const QDBusArgument &a, Pair &) { return a; }
QDBusArgument &operator<<(QDBusArgument &a, const Half &p) { a.beginStructure(); a << p.w << p.h; a.endStructure(); return a; }
const QDBusArgument &operator>>(const QDBusArgument &a, Half &) { return a; }
QDBusArgument &operator<<(QDBusArgument &a, const Node &n)
{
    a.beginStructure(); a << n.id << n.props;
    a.beginArray(QMetaType::fromType<QDBusVariant>());
    for (const QVariant &k : n.kids) a << QDBusVariant(k);
    a.endArray(); a.endStructure();
    return a;
}
const QDBusArgument &operator>>(const QDBusArgument &a, Node &) { return a; }
QDBusArgument &operator<<(QDBusArgument &a, const BadNode &n) { a.beginStructure(); a << n.id << n.props << n.kids; a.endStructure(); return a; }
const QDBusArgument &operator>>(const QDBusArgument &a, BadNode &) { return a; }

// Program z ikoną: osobne połączenie, odpowiada tym, co wpisze test
class Program : public QDBusVirtualObject
{
public:
    explicit Program(const QString &name) : bus(QDBusConnection::connectToBus(QDBusConnection::SessionBus, name)), m_name(name)
    {
        bus.registerVirtualObject(QStringLiteral("/StatusNotifierItem"), this);
        bus.registerVirtualObject(QStringLiteral("/Menu"), this);
    }
    ~Program() override { quit(); }
    void quit()         // połączenie znika z ostatnim uchwytem
    {
        if (m_name.isEmpty()) return;
        bus = QDBusConnection(QString());
        QDBusConnection::disconnectFromBus(std::exchange(m_name, {}));
    }
    void show() const
    {
        QDBusMessage m = QDBusMessage::createMethodCall(QStringLiteral("org.kde.StatusNotifierWatcher"), QStringLiteral("/StatusNotifierWatcher"),
                                                        QStringLiteral("org.kde.StatusNotifierWatcher"), QStringLiteral("RegisterStatusNotifierItem"));
        bus.asyncCall(m << QStringLiteral("/StatusNotifierItem"));
    }
    void changed() const { bus.send(QDBusMessage::createSignal(QStringLiteral("/StatusNotifierItem"), QStringLiteral("org.kde.StatusNotifierItem"), QStringLiteral("NewIcon"))); }
    QString introspect(const QString &) const override { return {}; }
    bool handleMessage(const QDBusMessage &m, const QDBusConnection &c) override
    {
        ++asked[m.member()];
        if (m.member() == QLatin1String("GetAll")) {
            if (!error.isEmpty()) c.send(m.createErrorReply(error, QStringLiteral("test")));
            else c.send(m.createReply(whole.isValid() ? whole : QVariant(props)));
        } else if (m.member() == QLatin1String("GetLayout")) c.send(m.createReply(QVariantList { 1u, layout }));
        else c.send(m.createReply());
        return true;
    }
    QDBusConnection bus;
    QVariantMap props { { QStringLiteral("Id"), QStringLiteral("proba") }, { QStringLiteral("Menu"), QVariant::fromValue(QDBusObjectPath(QStringLiteral("/Menu"))) } };
    QVariant whole, layout;             // cała odpowiedź na GetAll zamiast props; układ menu
    QString error;
    QHash<QString, int> asked;
private:
    QString m_name;
};

class TestTray : public QObject
{
    Q_OBJECT
    QProcess m_daemon;
    TrayPixProvider m_pix;
    TrayHost *m_tray = nullptr;

    QStringList ids() const { QStringList l; for (int i = 0; i < m_tray->rowCount(); ++i) l << m_tray->data(m_tray->index(i), TrayHost::IdRole).toString(); return l; }
    QStringList registered() const
    {
        QDBusMessage m = QDBusMessage::createMethodCall(QStringLiteral("org.kde.StatusNotifierWatcher"), QStringLiteral("/StatusNotifierWatcher"), QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("Get"));
        m << QStringLiteral("org.kde.StatusNotifierWatcher") << QStringLiteral("RegisteredStatusNotifierItems");
        return QDBusConnection::sessionBus().call(m, QDBus::BlockWithGui).arguments().value(0).value<QDBusVariant>().variant().toStringList();
    }

private slots:
    void initTestCase()
    {
        if (QStandardPaths::findExecutable(QStringLiteral("dbus-daemon")).isEmpty()) QSKIP("brak dbus-daemon");
        m_daemon.start(QStringLiteral("dbus-daemon"), { QStringLiteral("--session"), QStringLiteral("--nofork"), QStringLiteral("--print-address=1") });
        QVERIFY(m_daemon.waitForReadyRead(5000));
        qputenv("DBUS_SESSION_BUS_ADDRESS", m_daemon.readLine().trimmed());         // przed pierwszym sessionBus()
        qDBusRegisterMetaType<Pix>(); qDBusRegisterMetaType<QList<Pix>>(); qDBusRegisterMetaType<Pair>(); qDBusRegisterMetaType<QList<Pair>>();
        qDBusRegisterMetaType<Half>(); qDBusRegisterMetaType<QList<Half>>(); qDBusRegisterMetaType<Node>(); qDBusRegisterMetaType<BadNode>();
        qDBusRegisterMetaType<QMap<QString, QString>>();
        // start po awarii: nazwę trzyma jeszcze poprzedni Kafel – zasobnik rusza, gdy magistrala ją zwolni
        const QString before = QStringLiteral("poprzedni");
        QVERIFY(QDBusConnection::connectToBus(QDBusConnection::SessionBus, before).registerService(QStringLiteral("org.kde.StatusNotifierWatcher")));
        m_tray = new TrayHost(&m_pix, this);
        QVERIFY(!m_tray->active());
        QDBusConnection::disconnectFromBus(before);
        QTRY_VERIFY(m_tray->active());
    }
    void cleanupTestCase()
    {
        delete m_tray;
        QDBusConnection::disconnectFromBus(QStringLiteral("qt_default_session_bus"));
        m_daemon.terminate();
        m_daemon.waitForFinished(3000);
    }

    // zamknięcie programu wyrejestrowuje jego ikonę – i tylko jego (wcześniej: odczyt zwolnionej pamięci i zła nazwa)
    void closingOneKeepsOthers()
    {
        Program a(QStringLiteral("a")), b(QStringLiteral("b")), c(QStringLiteral("c"));
        a.props[QStringLiteral("Id")] = QStringLiteral("A"); b.props[QStringLiteral("Id")] = QStringLiteral("B"); c.props[QStringLiteral("Id")] = QStringLiteral("C");
        a.show(); QTRY_COMPARE(ids(), QStringList({ "A" }));
        b.show(); QTRY_COMPARE(ids(), QStringList({ "A", "B" }));
        c.show(); QTRY_COMPARE(ids(), QStringList({ "A", "B", "C" }));
        const QString keyA = a.bus.baseService() + QStringLiteral("/StatusNotifierItem"), keyC = c.bus.baseService() + QStringLiteral("/StatusNotifierItem");
        b.quit();                               // środkowa: na jej miejsce w liście wchodzi następna
        QTRY_COMPARE(ids(), QStringList({ "A", "C" }));
        QCOMPARE(registered(), QStringList({ keyA, keyC }));
        a.quit();
        QTRY_COMPARE(ids(), QStringList({ "C" }));
        QCOMPARE(registered(), QStringList({ keyC }));
        c.quit();
        QTRY_COMPARE(m_tray->rowCount(), 0);
        QCOMPARE(registered(), QStringList());
    }

    // zmiana jednej ikony nie odpytuje pozostałych programów
    void onlyTheSenderIsAsked()
    {
        Program a(QStringLiteral("a")), b(QStringLiteral("b"));
        a.show(); b.show();
        QTRY_COMPARE(m_tray->rowCount(), 2);
        QTRY_VERIFY(a.asked.value("GetAll") == 1 && b.asked.value("GetAll") == 1);
        b.changed();
        QTRY_COMPARE(b.asked.value("GetAll"), 2);
        QTest::qWait(50);
        QCOMPARE(a.asked.value("GetAll"), 1);
        a.quit(); b.quit();
        QTRY_COMPARE(m_tray->rowCount(), 0);
    }

    void errors_data()
    {
        QTest::addColumn<QString>("error");
        QTest::addColumn<int>("left");
        QTest::newRow("nie ma takiego interfejsu") << "org.freedesktop.DBus.Error.UnknownInterface" << 0;
        QTest::newRow("program zajęty") << "org.freedesktop.DBus.Error.NoReply" << 1;
    }
    void errors()
    {
        QFETCH(QString, error);
        QFETCH(int, left);
        Program a(QStringLiteral("a"));
        a.show();
        QTRY_COMPARE(ids(), QStringList({ "proba" }));
        a.error = error;
        a.changed();
        QTRY_COMPARE(a.asked.value("GetAll"), 2);
        QTest::qWait(50);
        QCOMPARE(m_tray->rowCount(), left);
        a.quit();
        QTRY_COMPARE(m_tray->rowCount(), 0);
    }

    void pixmaps_data()
    {
        const auto pix = [](int w, int h, int bytes) { return Pix { w, h, QByteArray(bytes, char(200)) }; };
        QTest::addColumn<QVariant>("value");
        QTest::addColumn<QSize>("size");
        QTest::newRow("największy z kilku") << QVariant::fromValue(QList<Pix> { pix(16, 16, 1024), pix(48, 48, 9216), pix(22, 22, 1936) }) << QSize(48, 48);
        QTest::newRow("za mało danych") << QVariant::fromValue(QList<Pix> { pix(22, 22, 100) }) << QSize();
        QTest::newRow("rozmiar przekracza int") << QVariant::fromValue(QList<Pix> { pix(65536, 65536, 0), pix(65536, 16384, 4), pix(-4, -4, 64) }) << QSize();
        QTest::newRow("a(ss)") << QVariant::fromValue(QList<Pair> { { "a", "b" } }) << QSize();
        QTest::newRow("a(ii)") << QVariant::fromValue(QList<Half> { { 22, 22 } }) << QSize();
        QTest::newRow("(iiay)") << QVariant::fromValue(pix(22, 22, 1936)) << QSize();
        QTest::newRow("a{ss}") << QVariant::fromValue(QMap<QString, QString> { { "a", "b" } }) << QSize();
        QTest::newRow("a{sv}") << QVariant(QVariantMap { { "a", 1 } }) << QSize();
        QTest::newRow("as") << QVariant(QStringList { "a" }) << QSize();
        QTest::newRow("ay") << QVariant(QByteArray(1936, 'x')) << QSize();
        QTest::newRow("s") << QVariant(QStringLiteral("x")) << QSize();
    }
    void pixmaps()
    {
        QFETCH(QVariant, value);
        QFETCH(QSize, size);
        Program a(QStringLiteral("a"));
        a.props[QStringLiteral("IconPixmap")] = value;
        a.show();
        QTRY_COMPARE(ids(), QStringList({ "proba" }));
        const QString icon = m_tray->data(m_tray->index(0), TrayHost::IconRole).toString();
        QCOMPARE(icon.startsWith(QLatin1String("image://traypix/")), size.isValid());
        if (size.isValid()) {
            const QImage im = m_pix.requestImage(icon.section(QLatin1Char('/'), -1), nullptr, {});
            QCOMPARE(im.size(), size);
            QCOMPARE(im.pixel(im.width() - 1, im.height() - 1), qRgba(200, 200, 200, 200));
        }
        a.quit();
        QTRY_COMPARE(m_tray->rowCount(), 0);
    }

    // ikony trzymane przez program: wprost w IconThemePath albo ułożone jak motyw (wtedy motyw użytkownika ma pierwszeństwo)
    void iconThemePath()
    {
        QTemporaryDir dir;
        const auto add = [&dir](const QString &name) {
            QVERIFY(QDir().mkpath(QFileInfo(dir.filePath(name)).path()));
            QFile f(dir.filePath(name));
            QVERIFY(f.open(QIODevice::WriteOnly));
        };
        QFile theme(dir.filePath("motyw/index.theme"));
        QVERIFY(QDir().mkpath(dir.filePath("motyw")) && theme.open(QIODevice::WriteOnly) && theme.write("[Icon Theme]\nName=motyw\nDirectories=22x22\n\n[22x22]\nSize=22\n") > 0);
        theme.close();
        const QStringList paths = QIcon::themeSearchPaths();
        const QString before = QIcon::themeName();
        const auto restore = qScopeGuard([&] { QIcon::setThemeSearchPaths(paths); QIcon::setThemeName(before); });
        for (const char *f : { "motyw/22x22/ryba.png", "hicolor/22x22/status/ryba.png", "hicolor/22x22/status/ryba-spi.png", "hicolor/22x22/status/kot.png", "hicolor/48x48/apps/kot.png", "hicolor/32x32/status/kot.png", "hicolor/16x16/status/pies.svg", "pies.png" })
            add(QLatin1String(f));
        QIcon::setThemeSearchPaths({ dir.path() });
        QIcon::setThemeName(QStringLiteral("motyw"));
        for (const auto &[name, file] : { std::pair<QString, QString> { "kot", dir.filePath("hicolor/48x48/apps/kot.png") }, { "pies", dir.filePath("pies.png") },
                                          { "ryba", "ryba" }, { "ryba-spi", dir.filePath("hicolor/22x22/status/ryba-spi.png") }, { "mysz", "mysz" } }) {
            Program a(QStringLiteral("a"));
            a.props.remove(QStringLiteral("IconPixmap"));
            a.props[QStringLiteral("IconName")] = name;
            a.props[QStringLiteral("IconThemePath")] = dir.path();
            a.show();
            QTRY_COMPARE(ids(), QStringList({ "proba" }));
            QCOMPARE(m_tray->data(m_tray->index(0), TrayHost::IconRole).toString(), QStringLiteral("image://icon/") + file);
            a.quit();
            QTRY_COMPARE(m_tray->rowCount(), 0);
        }
    }

    // zła cała odpowiedź: ikony nie będzie, pulpit żyje
    void badAnswer_data()
    {
        QTest::addColumn<QVariant>("whole");
        QTest::newRow("(ss)") << QVariant::fromValue(Pair { "a", "b" });
        QTest::newRow("a(ss)") << QVariant::fromValue(QList<Pair> { { "a", "b" } });
        QTest::newRow("a{ss}") << QVariant::fromValue(QMap<QString, QString> { { "a", "b" } });
        QTest::newRow("i") << QVariant(5);
    }
    void badAnswer()
    {
        QFETCH(QVariant, whole);
        Program a(QStringLiteral("a"));
        a.whole = whole;
        a.show();
        QTRY_COMPARE(a.asked.value("GetAll"), 1);
        QTRY_COMPARE(m_tray->rowCount(), 0);
    }

    void menus_data()
    {
        const Node item { 7, { { "label", "_Otwórz" } }, {} }, hidden { 8, { { "label", "x" }, { "visible", false } }, {} };
        const Node sub { 9, { { "label", "Więcej" } }, { QVariant::fromValue(item) } };
        QTest::addColumn<QVariant>("layout");
        QTest::addColumn<QStringList>("labels");
        QTest::newRow("poprawne") << QVariant::fromValue(Node { 0, {}, { QVariant::fromValue(item), QVariant::fromValue(hidden), QVariant::fromValue(sub) } }) << QStringList { "Otwórz", "Więcej", "Otwórz" };
        QTest::newRow("obce pozycje w środku") << QVariant::fromValue(Node { 0, {}, { QStringLiteral("a"), QVariant::fromValue(Pair { "a", "b" }), QVariant::fromValue(QList<Pair> { { "a", "b" } }), QVariant::fromValue(item) } }) << QStringList { "Otwórz" };
        QTest::newRow("etykieta złego typu") << QVariant::fromValue(Node { 0, {}, { QVariant::fromValue(Node { 7, { { "label", QVariant::fromValue(QList<Pair> { { "a", "b" } }) } }, {} }) } }) << QStringList { "" };
        QTest::newRow("(ia{sv}as)") << QVariant::fromValue(BadNode { 0, {}, { "a" } }) << QStringList();
        QTest::newRow("(ss)") << QVariant::fromValue(Pair { "a", "b" }) << QStringList();
        QTest::newRow("as") << QVariant(QStringList { "a" }) << QStringList();
        QTest::newRow("i") << QVariant(1) << QStringList();
    }
    void menus()
    {
        QFETCH(QVariant, layout);
        QFETCH(QStringList, labels);
        Program a(QStringLiteral("a"));
        a.layout = layout;
        a.show();
        QTRY_COMPARE(ids(), QStringList({ "proba" }));
        QSignalSpy spy(m_tray, &TrayHost::menuReady);
        m_tray->showMenu(0, 0, 0);
        QTRY_COMPARE(spy.size(), 1);
        QStringList got;
        for (const QVariant &v : spy.first().at(1).toList()) got << v.toMap().value(QStringLiteral("label")).toString();
        QCOMPARE(got, labels);
        a.quit();
        QTRY_COMPARE(m_tray->rowCount(), 0);
    }
};

QTEST_MAIN(TestTray)          // motyw ikon wymaga QGuiApplication
#include "tst_tray.moc"
