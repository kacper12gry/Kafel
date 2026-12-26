#pragma once

#include <QAbstractListModel>
#include <QPointer>
#include <QRect>
#include <QScreen>

class QWindow;

// Ekrany, których Kafel używa. Wyłączony w Ustawieniach ekran Qt dalej zna (nie umie go usunąć i dodać w trakcie
// pracy), ale Kafel nie stawia na nim okien, nie wpuszcza kursora i gasi go. Główny jest zawsze włączony.
namespace ActiveScreens {
void setOff(const QStringList &names);
QStringList off();
bool isOff(const QScreen *screen);
// Kopie głównego (ScreenMirror): świecą, ale tak jak wyłączone nie należą do pulpitu. Główny nigdy nie jest kopią.
void setMirrors(const QStringList &names);
QStringList mirrors();
bool isMirror(const QScreen *screen);
QList<QScreen *> list();                       // ekrany pulpitu: bez wyłączonych i kopii
inline bool isUsed(const QScreen *screen) { return !isOff(screen) && !isMirror(screen); }
// Miejsce obrazu na innym ekranie: cały, z zachowaniem proporcji, na środku
QRectF fitted(const QSizeF &picture, const QSizeF &screen);
}

// Nazwy ekranów-kopii; zmienia się wierszami, więc okna pozostałych zostają
class MirrorModel : public QAbstractListModel
{
    Q_OBJECT
public:
    using QAbstractListModel::QAbstractListModel;
    int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : int(m_names.size()); }
    QVariant data(const QModelIndex &index, int) const override { return m_names.value(index.row()); }
    QHash<int, QByteArray> roleNames() const override { return { { Qt::UserRole + 1, "name" } }; }
    void set(const QStringList &names);
private:
    QStringList m_names;
};

// Ekrany Kafla. Główny ekran ma okno powłoki (ShellWindow: Start, pasek zadań, paski boczne); model zawiera
// pozostałe ekrany – dla każdego Main.qml tworzy wyjście Wayland i okno ExtraScreen (tapeta, okna programów).
// Model zmienia się wierszami (dodanie/usunięcie jednego ekranu), więc okna pozostałych ekranów zostają.
class Displays : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(QString primaryName READ primaryName NOTIFY primaryChanged)
    Q_PROPERTY(QRect primaryGeometry READ primaryGeometry NOTIFY geometryChanged)
    Q_PROPERTY(qreal pixelRatio READ pixelRatio NOTIFY pixelRatioChanged)     // skala ekranu głównego; Screen.devicePixelRatio w QML nie zgłasza zmian
    Q_PROPERTY(QVariantMap scales READ scales NOTIFY pixelRatioChanged)       // nazwa ekranu → skala, w której rysuje
    Q_PROPERTY(QAbstractItemModel *mirrors READ mirrors CONSTANT)
    Q_PROPERTY(int count READ count NOTIFY countChanged)          // wszystkie ekrany (z głównym)
public:
    enum Roles { NameRole = Qt::UserRole + 1, GeometryRole, DescriptionRole };
    explicit Displays(const QVariantMap &scales = {}, QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    QString primaryName() const;
    QRect primaryGeometry() const;
    int count() const;
    QAbstractItemModel *mirrors() { return &m_mirrors; }
    qreal pixelRatio() const;
    QVariantMap scales() const;
    // Skala powłoki i programów od razu (bez okien od nowa): współczynniki Qt, rozmiar logiczny ekranów i okien.
    // base – ekrany bez własnej skali, own – nazwa ekranu → skala. false = nic się nie zmieniło
    bool setScales(double base, const QVariantMap &own);
    static void refreshWindows();         // skala i rozmiar logiczny okien po zmianie ekranu albo jego skali
    // Po zmianie listy wyłączonych (ActiveScreens::setOff): wiersze modelu
    void refresh() { rebuild(); }
    // Częstotliwość odświeżania ekranu do wl_output (QtWayland przy zmianie rozmiaru zostawia starą)
    Q_INVOKABLE void syncRate(QObject *waylandOutput) const;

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
    void pixelRatioChanged();
    // Główny zamienia się miejscami z ekranem name (okna powłoki już się przestawiły albo zaraz to zrobią)
    void swapping(const QString &name);
    // Panel laptopa gaśnie z zamkniętą pokrywą i wraca po otwarciu (KmsOutputs)
    void panelLeaving(const QString &name);
    void panelBack(const QString &name);

private:
    void rebuild();
    QScreen *find(const QString &name) const;
    void watch(QScreen *s);

    QList<QPointer<QScreen>> m_extra;      // kolejność wierszy modelu
    MirrorModel m_mirrors;
    QString m_primary;
    double m_scale = 1.0;
    QVariantMap m_own;
};
