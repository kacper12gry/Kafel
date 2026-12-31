#pragma once

#include <QDBusContext>
#include <QObject>
#include <QStringList>
#include <QVariantMap>

// Odtwarzacze multimediów przez MPRIS (org.mpris.MediaPlayer2.* na magistrali sesji): co gra, okładka, sterowanie.
// Wybór odtwarzacza: ten, który gra (ostatni, który zaczął), inaczej ostatnio aktywny. Dla żywego kafelka „Multimedia”.
class Media : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_PROPERTY(bool available READ available NOTIFY changed)
    Q_PROPERTY(bool playing READ playing NOTIFY changed)
    Q_PROPERTY(QString title READ title NOTIFY changed)
    Q_PROPERTY(QString artist READ artist NOTIFY changed)
    Q_PROPERTY(QString album READ album NOTIFY changed)
    Q_PROPERTY(QString artUrl READ artUrl NOTIFY changed)
    Q_PROPERTY(QString player READ player NOTIFY changed)          // nazwa odtwarzacza (Identity)
    Q_PROPERTY(QString desktopEntry READ desktopEntry NOTIFY changed)
    Q_PROPERTY(QVariantList players READ players NOTIFY playersChanged)      // wszystkie działające: { pid, entry }
    Q_PROPERTY(bool canNext READ canNext NOTIFY changed)
    Q_PROPERTY(bool canPrevious READ canPrevious NOTIFY changed)
public:
    explicit Media(QObject *parent = nullptr);

    bool available() const { return !m_current.isEmpty(); }
    bool playing() const { return m_state.value(m_current).value("status").toString() == QLatin1String("Playing"); }
    QString title() const { return meta("xesam:title"); }
    QString artist() const;
    QString album() const { return meta("xesam:album"); }
    QString artUrl() const { return meta("mpris:artUrl"); }
    QString player() const { return m_state.value(m_current).value("identity").toString(); }
    QString desktopEntry() const { return m_state.value(m_current).value("desktopEntry").toString(); }
    QVariantList players() const;
    bool canNext() const { return m_state.value(m_current).value("canNext").toBool(); }
    bool canPrevious() const { return m_state.value(m_current).value("canPrevious").toBool(); }

    Q_INVOKABLE void playPause();
    Q_INVOKABLE void next();
    Q_INVOKABLE void previous();
    Q_INVOKABLE void stop();
    Q_INVOKABLE void raise();         // okno odtwarzacza na wierzch

signals:
    void changed();
    void playersChanged();

private slots:
    void nameOwnerChanged(const QString &name, const QString &oldOwner, const QString &newOwner);
    void propertiesChanged(const QString &iface, const QVariantMap &changed, const QStringList &invalidated);

private:
    void addPlayer(const QString &service);
    void removePlayer(const QString &service);
    void readAll(const QString &service);
    void apply(const QString &service, const QVariantMap &props);
    void pick();
    void updatePlayers();
    void call(const QString &method);
    QString meta(const char *key) const;

    QHash<QString, QString> m_owner;          // usługa -> nazwa unikalna (nadawca sygnałów)
    QHash<QString, QVariantMap> m_state;      // usługa -> { status, metadata, identity, canNext… }
    QStringList m_order;                      // od ostatnio aktywnego
    QString m_current;
    QVariantList m_players;
};
