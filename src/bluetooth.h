#pragma once

#include <QDBusContext>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QMap>
#include <QObject>
#include <QTimer>
#include <QVariantMap>
#include <functional>

using BluezInterfaces = QMap<QString, QVariantMap>;
using BluezObjects = QMap<QDBusObjectPath, BluezInterfaces>;

// Bluetooth dla Ustawień: BlueZ (org.bluez) przez D-Bus. O kod przy parowaniu pyta agent sesji – w Kaflu
// BluetoothAgent, obok innego pulpitu agent tamtego.
class Bluetooth : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool known READ known NOTIFY changed)                    // stan już odczytany
    Q_PROPERTY(bool available READ available NOTIFY changed)            // jest adapter
    Q_PROPERTY(bool powered READ powered NOTIFY changed)
    Q_PROPERTY(bool blocked READ blocked NOTIFY changed)                // wyłączony przez rfkill (tryb samolotowy, przełącznik)
    Q_PROPERTY(bool discoverable READ discoverable NOTIFY changed)      // inne urządzenia widzą ten komputer
    Q_PROPERTY(bool scanning READ scanning NOTIFY changed)
    Q_PROPERTY(QString name READ name NOTIFY changed)
    Q_PROPERTY(QVariantList devices READ devices NOTIFY changed)        // [{ id, name, icon, paired, connected, battery, detail }]
    Q_PROPERTY(QString pairing READ pairing NOTIFY changed)             // urządzenie właśnie parowane ("" = żadne)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
public:
    struct State {
        QString adapter, name;
        bool powered = false, blocked = false, discoverable = false;
        QVariantList devices;
    };
    explicit Bluetooth(QObject *parent = nullptr);

    bool known() const { return m_known; }
    bool available() const { return !m_state.adapter.isEmpty(); }
    bool powered() const { return m_state.powered; }
    bool blocked() const { return m_state.blocked; }
    bool discoverable() const { return m_state.discoverable; }
    bool scanning() const { return m_scanning; }
    QString name() const { return m_state.name; }
    QVariantList devices() const { return m_state.devices; }
    QString pairing() const { return m_pairing; }
    bool busy() const { return m_busy; }

    Q_INVOKABLE void start();                           // pierwszy odczyt i nasłuch (strona Bluetooth)
    Q_INVOKABLE void setPowered(bool on);
    Q_INVOKABLE void setDiscoverable(bool on);
    Q_INVOKABLE void scan();                            // 30 s albo do stopScan()
    Q_INVOKABLE void stopScan();
    Q_INVOKABLE void pair(const QString &device);       // paruje, zapamiętuje jako zaufane i łączy
    Q_INVOKABLE void cancelPairing();
    Q_INVOKABLE void connectDevice(const QString &device);
    Q_INVOKABLE void disconnectDevice(const QString &device);
    Q_INVOKABLE void remove(const QString &device);

    static State parse(const BluezObjects &objects);
    static QString errorText(const QString &name, const QString &message);

signals:
    void changed();
    void finished(bool ok, const QString &message);

private slots:
    void onSignal(const QDBusMessage &m);
    void onOwnerChanged(const QString &name, const QString &oldOwner, const QString &newOwner);

private:
    using Done = std::function<void(const QDBusMessage &)>;
    void call(const QString &path, const QString &iface, const QString &method, const QVariantList &args, Done done = {});
    void setProperty(const QString &path, const QString &iface, const QString &name, const QVariant &value, Done done = {});
    void refresh();
    void operation(const QString &device, const QString &method, const QString &success);
    QString deviceName(const QString &device) const;

    State m_state;
    QTimer m_timer, m_scanEnd;
    QString m_pairing;
    bool m_known = false, m_scanning = false, m_busy = false, m_started = false;
};

// Agent parowania sesji (org.bluez.Agent1): kody i zgody pokazuje qml/PairingDialog.qml. Jest agentem domyślnym, więc
// obsługuje parowanie z Ustawień, z innych programów i rozpoczęte na drugim urządzeniu.
class BluetoothAgent : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool active READ active NOTIFY changed)
    // confirm – porównaj kod; authorize – zgoda na parowanie; service – zgoda na połączenie; pin, passkey – wpisz kod
    // z urządzenia; show – wpisz ten kod na urządzeniu
    Q_PROPERTY(QString kind READ kind NOTIFY changed)
    Q_PROPERTY(QString device READ device NOTIFY changed)
    Q_PROPERTY(QString code READ code NOTIFY changed)
    Q_PROPERTY(int entered READ entered NOTIFY changed)                 // show: ile cyfr wpisano już na klawiaturze (-1 = nie wiadomo)
    Q_PROPERTY(bool locked READ locked WRITE setLocked NOTIFY lockedChanged)
public:
    explicit BluetoothAgent(QObject *parent = nullptr);

    void registerAgent();
    bool active() const { return !m_kind.isEmpty(); }
    QString kind() const { return m_kind; }
    QString device() const { return m_name; }
    QString code() const { return m_code; }
    int entered() const { return m_entered; }
    bool locked() const { return m_locked; }
    void setLocked(bool on) { if (m_locked != on) { m_locked = on; emit lockedChanged(); } }

    Q_INVOKABLE void accept(const QString &text = QString());
    Q_INVOKABLE void reject();
    Q_INVOKABLE static bool validCode(const QString &kind, const QString &text);

signals:
    void changed();
    void lockedChanged();
    void paired(const QString &name);

private slots:
    void onOwnerChanged(const QString &name, const QString &oldOwner, const QString &newOwner);
    void onProperties(const QDBusMessage &m);

private:
    friend class BluetoothAgentObject;
    void ask(const QString &kind, const QString &path, const QString &code, const QDBusMessage &request);
    void show(const QString &path, const QString &code, int entered);
    void cancel();
    void clear();
    void answer(const QDBusMessage &reply);
    void readName();
    void registerNow();
    void trust(const QString &path);

    QString m_owner;                    // unikatowa nazwa bluetoothd
    QString m_kind, m_path, m_name, m_code;
    QMap<QString, QString> m_accepted;  // zgoda udzielona, czekamy na zakończenie parowania: urządzenie → nazwa
    int m_entered = -1;
    QDBusMessage m_request;             // odroczona odpowiedź
    bool m_waiting = false, m_locked = false, m_watching = false;
};

// Obiekt na magistrali systemowej – przyjmuje wywołania tylko od bluetoothd
class BluetoothAgentObject : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.bluez.Agent1")
public:
    explicit BluetoothAgentObject(BluetoothAgent *a) : QObject(a), m_agent(a) {}
public slots:
    void Release();
    QString RequestPinCode(const QDBusObjectPath &device);
    void DisplayPinCode(const QDBusObjectPath &device, const QString &pincode);
    uint RequestPasskey(const QDBusObjectPath &device);
    void DisplayPasskey(const QDBusObjectPath &device, uint passkey, ushort entered);
    void RequestConfirmation(const QDBusObjectPath &device, uint passkey);
    void RequestAuthorization(const QDBusObjectPath &device);
    void AuthorizeService(const QDBusObjectPath &device, const QString &uuid);
    void Cancel();
private:
    bool allowed(bool question);
    void ask(const char *kind, const QDBusObjectPath &device, const QString &code = QString());
    BluetoothAgent *m_agent;
};
