#pragma once

#include <QElapsedTimer>
#include <QHash>
#include <QJsonObject>
#include <QMap>
#include <QObject>
#include <QTimer>
#include <QVariantMap>
#include <QVector>
#include <memory>

// Dźwięk: klient PipeWire (bez pactl i wpctl) – urządzenia, porty, profile kart i głośność programów. Zmiany z innych
// programów przychodzą od razu, bez odpytywania. Wspólne dla powłoki (zasobnik, klawisze) i Ustawień.
class Audio : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool available READ available NOTIFY changed)            // połączenie z PipeWire
    Q_PROPERTY(bool known READ known NOTIFY changed)                    // pierwszy odczyt skończony
    // listy numerów zmieniają się tylko z zestawem urządzeń – suwak w wierszu przeżywa zmianę głośności; dane w items[numer]
    Q_PROPERTY(QVariantList sinks READ sinks NOTIFY listsChanged)
    Q_PROPERTY(QVariantList sources READ sources NOTIFY listsChanged)
    Q_PROPERTY(QVariantList streams READ streams NOTIFY listsChanged)   // programy, które odtwarzają
    Q_PROPERTY(QVariantList recorders READ recorders NOTIFY listsChanged)   // programy, które nagrywają
    Q_PROPERTY(QVariantList cameras READ cameras NOTIFY listsChanged)   // programy, które biorą obraz z kamery przez PipeWire
    Q_PROPERTY(QVariantList cards READ cards NOTIFY listsChanged)       // karty z więcej niż jednym profilem
    // urządzenie: { name, detail, volume, balance (-1 lewo … 1 prawo; tylko stereo), muted, isDefault, port, ports: [{ id, label }] }; program: { name, detail, icon, volume, muted, target };
    // karta: { name, profile, profiles: [{ id, label }] }
    Q_PROPERTY(QVariantMap items READ items NOTIFY changed)
    Q_PROPERTY(int sink READ sink NOTIFY changed)                       // domyślne wyjście (0 = brak)
    Q_PROPERTY(int source READ source NOTIFY changed)                   // domyślny mikrofon
    Q_PROPERTY(double volume READ volume NOTIFY changed)                // domyślnego wyjścia, 0..1
    Q_PROPERTY(bool muted READ muted NOTIFY changed)
    Q_PROPERTY(bool micMuted READ micMuted NOTIFY changed)
    Q_PROPERTY(double maximum READ maximum NOTIFY changed)              // koniec suwaka: 1 albo 1.5 (wzmocnienie)
public:
    using Strings = QMap<QString, QString>;
    struct Node { Strings props; QVector<float> volumes; bool muted = false; };
    struct Profile { int index = 0; QString label; bool available = true; };
    struct Route { int index = 0, device = -1; bool output = true, available = true; QString label; QVector<int> devices, profiles; };
    struct Card { Strings props; QVector<Profile> profiles; int profile = -1; QVector<Route> routes, active; };
    struct Graph {
        QMap<int, Node> nodes;
        QMap<int, Card> cards;
        QString defaultSink, defaultSource;         // node.name
        QMap<int, QPair<int, int>> links;           // połączenie: węzeł źródła → węzeł odbiorcy
        QMap<int, QString> targets;                 // program → object.serial wybranego urządzenia
    };
    struct State {
        QVariantList sinks, sources, streams, recorders, cards, cameras;
        QVariantMap items;
        int sink = 0, source = 0;
    };

    explicit Audio(QObject *parent = nullptr);
    ~Audio() override;

    bool available() const { return m_connected; }
    bool known() const { return m_known; }
    QVariantList sinks() const { return m_state.sinks; }
    QVariantList sources() const { return m_state.sources; }
    QVariantList streams() const { return m_state.streams; }
    QVariantList recorders() const { return m_state.recorders; }
    QVariantList cameras() const { return m_state.cameras; }
    QVariantList cards() const { return m_state.cards; }
    QVariantMap items() const { return m_state.items; }
    int sink() const { return m_state.sink; }
    int source() const { return m_state.source; }
    double volume() const { return value(m_state.sink, "volume").toDouble(); }
    bool muted() const { return value(m_state.sink, "muted").toBool(); }
    double maximum() const { return m_maximum; }
    void setBoost(bool on);                                             // wyłączenie ścisza domyślne wyjście do 100%
    bool micMuted() const { return value(m_state.source, "muted").toBool(); }

    Q_INVOKABLE void start();
    Q_INVOKABLE void setVolume(int id, double v);                       // urządzenie albo program; v > 0 zdejmuje wyciszenie
    Q_INVOKABLE void setBalance(int id, double b);
    Q_INVOKABLE void setMuted(int id, bool on);
    Q_INVOKABLE void toggleMuted(int id) { setMuted(id, !value(id, "muted").toBool()); }
    Q_INVOKABLE void setDefault(int id);
    Q_INVOKABLE void setPort(int id, int port);
    Q_INVOKABLE void setProfile(int card, int profile);
    Q_INVOKABLE void setTarget(int stream, int id);                     // 0 = domyślne urządzenie

    static State describe(const Graph &graph);
    static QVector<float> scaled(const QVector<float> &channels, double v, double maximum = 1);    // nowa głośność z zachowaniem balansu
    static double balance(const QVector<float> &channels);
    static QVector<float> balanced(const QVector<float> &channels, double b);  // głośniejszy kanał zostaje, drugi cichnie
    static double level(const QVector<float> &channels);
    // Pętle „ról” WirePlumbera (pakiet feedbackd) połączone ze sobą, choć jest prawdziwe wyjście. Zostaje tak, gdy karta
    // zniknie i wróci (ekran logowania, inna konsola, zmiana profilu): rola „alert” wstrzymuje wtedy zwykły dźwięk,
    // strumienie programów nie ruszają, a z nimi stoi też wideo. Pomaga dopiero restart WirePlumbera.
    static bool rolesTangled(const Graph &graph);

signals:
    void changed();
    void listsChanged();
    void repairWanted();                                                // rolesTangled trwa – uruchom WirePlumbera od nowa

private:
    struct Private;
    friend struct Private;
    QVariant value(int id, const char *key) const { return m_state.items.value(QString::number(id)).toMap().value(QLatin1String(key)); }
    void publish();
    void apply(int id);                                                 // wysyła głośność i wyciszenie z m_graph

    std::unique_ptr<Private> d;
    Graph m_graph;
    State m_state;
    QTimer m_timer, m_retry, m_tangled;
    QElapsedTimer m_repaired;
    QHash<int, double> m_balance;                                       // sprzed ściszenia do zera – same zera go nie niosą
    double m_maximum = 1;
    bool m_connected = false, m_known = false, m_started = false;
};
