#pragma once

#include <QAbstractListModel>
#include <QPointer>
#include <QRect>
#include <QScreen>

class QWindow;

// Ekrany Kafla. Główny ekran ma okno powłoki (ShellWindow: Start, pasek zadań, paski boczne); model zawiera
// pozostałe ekrany – dla każdego Main.qml tworzy wyjście Wayland i okno ExtraScreen (tapeta, okna programów).
// Model zmienia się wierszami (dodanie/usunięcie jednego ekranu), więc okna pozostałych ekranów zostają.
class Displays : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(QString primaryName READ primaryName NOTIFY primaryChanged)
    Q_PROPERTY(QRect primaryGeometry READ primaryGeometry NOTIFY geometryChanged)
    Q_PROPERTY(int count READ count NOTIFY countChanged)          // wszystkie ekrany (z głównym)
public:
    enum Roles { NameRole = Qt::UserRole + 1, GeometryRole, DescriptionRole };
    explicit Displays(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    QString primaryName() const;
    QRect primaryGeometry() const;
    int count() const;

    // Okno powłoki na ekranie o tej nazwie, na cały ekran ("" = główny)
    Q_INVOKABLE void place(QWindow *window, const QString &name);
    Q_INVOKABLE QRect geometryOf(const QString &name) const;
    // Nazwa ekranu pod punktem (współrzędne globalne); "" = poza ekranami
    Q_INVOKABLE QString screenAt(qreal x, qreal y) const;
    // Sąsiedni ekran w kierunku (-1 lewo, 1 prawo) od ekranu o tej nazwie, "" = brak
    Q_INVOKABLE QString neighbour(const QString &name, int direction) const;
    // Wszystkie ekrany od lewej: [{name, x, y, w, h, primary}]
    Q_INVOKABLE QVariantList all() const;

signals:
    void primaryChanged();
    void geometryChanged();
    void refreshRateChanged();
    void countChanged();

private:
    void rebuild();
    QScreen *find(const QString &name) const;
    void watch(QScreen *s);

    QList<QPointer<QScreen>> m_extra;      // kolejność wierszy modelu
    QString m_primary;
};
