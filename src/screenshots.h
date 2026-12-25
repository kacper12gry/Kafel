#pragma once

#include <QHash>
#include <QImage>
#include <QObject>
#include <QPointer>
#include <QQuickImageProvider>
#include <QRect>
#include <QVariantMap>

#include <functional>

class QQuickItem;
class QQuickWindow;

// Zrzuty ekranu Kafla – jeden rdzeń dla: Print / Alt+Print / Shift+Print (obszar), interfejsu KWin
// org.kde.KWin.ScreenShot2/3 (Spectacle) i portalu Screenshot/PickColor (flameshot, ksnip, programy z Flatpaka).
// Ekran: grabWindow okna powłoki (natywna rozdzielczość), okno: grabToImage okna (bez zasłaniających je okien).
// Wybór obszaru/okna/ekranu/koloru pokazuje powłoka (qml/ScreenPicker.qml) – pickRequested / pickFinished.
class Screenshots : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QObject *shell READ shell WRITE setShell)
public:
    struct Options {
        bool cursor = false;          // include-cursor
        bool decoration = true;       // include-decoration (ramka Kafla)
        bool nativeResolution = true; // native-resolution (piksele ekranu); false – jednostki logiczne
        qint64 hidePid = 0;           // okna tego procesu ukryte na zrzucie (hide-caller-windows)
    };
    using Done = std::function<void(const QImage &image, const QVariantMap &meta)>;
    using Fail = std::function<void(const QString &error, const QString &message)>;

    // nazwy błędów (jak w KWin)
    static constexpr const char *Cancelled = "Cancelled";
    static constexpr const char *InvalidArea = "InvalidArea";
    static constexpr const char *InvalidScreen = "InvalidScreen";
    static constexpr const char *NoActiveWindow = "NoActiveWindow";
    static constexpr const char *InvalidWindow = "InvalidWindow";

    static Screenshots *instance();
    static QString newFile();           // ~/Obrazy/Zrzuty ekranu/Zrzut ekranu RRRR-MM-DD GG-MM-SS.png; zajęta nazwa dostaje „ (2)”
    QObject *shell() const { return m_shell; }
    void setShell(QObject *s) { m_shell = s; }

    void captureWorkspace(const Options &o, Done done, Fail fail);
    void captureScreen(const QString &name, const Options &o, Done done, Fail fail);   // pusta nazwa = ekran z kursorem
    void captureArea(const QRect &logical, const Options &o, Done done, Fail fail);
    void captureActiveWindow(const Options &o, Done done, Fail fail);
    void captureWindow(const QString &handle, const Options &o, Done done, Fail fail);
    // kind: 0 okno (kliknięcie), 1 ekran (kliknięcie) – jak KWin; 2 obszar (przeciągnięcie, Enter = cały ekran)
    void captureInteractive(uint kind, const Options &o, Done done, Fail fail);
    // kolor piksela wskazanego przez użytkownika (portal PickColor); fail – anulowane
    void pickColor(std::function<void(const QColor &)> done, Fail fail);

    // Shift+Print: obszar → plik w Obrazy/Zrzuty ekranu i schowek
    Q_INVOKABLE void captureRegionToFile();
    // Print / Alt+Print (cały ekran z kursorem / aktywne okno) → plik i schowek
    Q_INVOKABLE void captureToFile(bool activeWindow);

    // QML (ScreenPicker): wynik wyboru {cancelled, kind, rect, window, screen, x, y}
    Q_INVOKABLE void pickFinished(int id, const QVariantMap &result);
    Q_INVOKABLE QColor frozenColorAt(qreal x, qreal y) const;     // współrzędne logiczne okna powłoki
    QImage frozen() const { return m_frozen; }

    QQuickWindow *screenNamed(const QString &name) const;
    // sam wybór na ekranie głównym ("area" | "window"), bez zrzutu – nagrywanie
    void pickTarget(const QString &mode, std::function<void(const QVariantMap &)> cb) { requestPick(mode, std::move(cb)); }

signals:
    void pickRequested(int id, const QString &mode, const QString &source);   // source: image://shot/N (zamrożony ekran)
    void saved(const QString &path, bool ok);

private:
    explicit Screenshots(QObject *parent = nullptr) : QObject(parent) {}
    QList<QQuickWindow *> screens() const;
    QQuickWindow *pointerScreen() const;
    QImage grab(QQuickWindow *w, const Options &o);
    QImage grabAll(const Options &o, QRect *bounds);
    void drawCursor(QImage &img, const QPoint &origin) const;
    QQuickItem *windowItem(const QVariant &chrome) const;
    void grabItem(QQuickItem *chrome, const Options &o, Done done, Fail fail);
    int requestPick(const QString &mode, std::function<void(const QVariantMap &)> cb);
    void saveImage(const QImage &img);

    QPointer<QObject> m_shell;
    QHash<int, std::function<void(const QVariantMap &)>> m_picks;
    int m_nextPick = 1;
    QImage m_frozen;               // zamrożony ekran pod wyborem (bez kursora)
    int m_frozenSeq = 0;
};

// image://shot/N – zamrożony ekran pod ekranem wyboru
class ShotImageProvider : public QQuickImageProvider
{
public:
    ShotImageProvider() : QQuickImageProvider(QQuickImageProvider::Image) {}
    QImage requestImage(const QString &id, QSize *size, const QSize &requested) override;
};
