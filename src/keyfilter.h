#pragma once

#include <QObject>
#include <QElapsedTimer>
#include <QHash>
#include <QPointF>
#include <functional>

class QKeyEvent;

// Globalne skróty powłoki. Filtr widzi klawisze, zanim trafią do klienta Wayland.
//  - samo naciśnięcie i puszczenie Super  -> superTapped()
//  - skróty z katalogu (Shortcuts)         -> triggered("lock"), triggered("custom:1a2b3c4d")
//  - skrót programu w tle (portal)       -> programKey(działanie, wciśnięty), tylko gdy program działa
//  - Alt + Tab / Alt + Shift + Tab         -> shortcut("AltTab" / "AltShiftTab"), puszczenie Alt -> "AltRelease"
class KeyFilter : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool trackPointer READ trackPointer WRITE setTrackPointer NOTIFY trackPointerChanged)
    Q_PROPERTY(QString layoutToggle READ layoutToggle WRITE setLayoutToggle NOTIFY layoutToggleChanged)
    Q_PROPERTY(QPointF pointer READ pointer)      // ostatnia pozycja kursora (współrzędne globalne – wszystkie ekrany)
    // Otwarta nakładka powłoki (panel boczny, menu, panel zasobnika): Esc ją zamyka (shortcut("Escape")) i nie trafia do programu
    Q_PROPERTY(bool escapeCloses MEMBER m_escapeCloses NOTIFY escapeClosesChanged)
    // Otwarte menu powłoki: strzałki, Home, End, Enter i spacja wybierają w nim (shortcut("MenuUp")…) i nie trafiają do programu
    Q_PROPERTY(bool menuOpen MEMBER m_menuOpen)
    // jest odtwarzacz MPRIS: klawisze Play/Pause, następny, poprzedni, stop sterują nim zamiast trafiać do programu
    Q_PROPERTY(bool mediaKeys MEMBER m_mediaKeys)
    // okno z fokusem przejęło skróty (zwp_keyboard_shortcuts_inhibitor_v1): Super, Alt+Tab… trafiają do niego
    Q_PROPERTY(bool shortcutsInhibited MEMBER m_inhibited)
    // …a tym oknem są Ustawienia, które nagrywają skrót: dostają też Print Screen
    Q_PROPERTY(bool recording MEMBER m_recording)
    // powłoka nagrywa skrót (ShortcutAsk): kombinacje idą do captured() i nic nie robią
    Q_PROPERTY(bool capture MEMBER m_capture)
    // sesja: przyciski zasilania i uśpienia obsługuje Kafel (PowerControl), nie programy
    Q_PROPERTY(bool powerKeys MEMBER m_powerKeys)
    // lupa: każde położenie wskaźnika przez pointerAt(), zanim zdarzenie trafi do okna (powiększenie ma już wtedy nowy środek)
    Q_PROPERTY(bool followPointer MEMBER m_follow)
    // Caps Lock włączony (ostrzeżenie przy haśle). KMS i X11: dokładnie ze stanu klawiatury przy każdym klawiszu,
    // inaczej z wielkości wpisanych liter.
    Q_PROPERTY(bool capsLock READ capsLock NOTIFY capsLockChanged)
public:
    explicit KeyFilter(QObject *parent = nullptr) : QObject(parent) { m_idle.start(); }

    // Składanie znaków (Compose, martwe klawisze) w polach Kafla: symbol klawisza i jego tekst -> tekst do wpisania. Tylko
    // KMS – w oknie X11/Wayland robi to Qt
    static void setTextFilter(std::function<QString(quint32 sym, const QString &text, bool autoRepeat)> f);

    void setBindings(const QHash<QString, QString> &b) { m_bindings = b; }     // Shortcuts::bindings()
    void setProgramFilter(std::function<bool(const QString &)> f) { m_programActive = std::move(f); }     // czy program od skrótu działa
    void releaseHeld();          // trzymane skróty programów puszczone (inna konsola, utrata fokusu)

    // Kształt kursora okna powłoki (Qt::CursorShape; -1 = domyślny). Cursor z QML (MouseArea.cursorShape)
    // nie działa w oknie kompozytora, więc ustawiamy go bezpośrednio.
    Q_INVOKABLE void setCursor(int shape);
    // kształt ostatnio ustawiony na oknach powłoki (Qt::CursorShape; -1 = strzałka) – dla testów
    Q_INVOKABLE int appliedCursor() const { return m_appliedCursor; }
    // Czas bez aktywności użytkownika (klawisze, mysz) w ms – do automatycznej blokady
    Q_INVOKABLE qint64 idleMs() const { return m_idle.elapsed(); }
    Q_INVOKABLE void resetIdle() { m_idle.restart(); }
    // długość „minuty” czasów bezczynności (blokada, wygaszanie) – tylko testy skracają ją przez KAFEL_TEST_MINUTE_MS
    Q_INVOKABLE int minuteMs() const { const int t = qEnvironmentVariableIntValue("KAFEL_TEST_MINUTE_MS"); return t > 0 ? t : 60000; }

    // Gdy włączone: pozycja kursora i puszczenie przycisku docierają do QML także wtedy, gdy mysz „trzyma”
    // klient Wayland (przesuwanie/zmiana rozmiaru okien z własną dekoracją – GTK, Firefox). Dotyk działa
    // tak samo (pierwszy palec = kursor). Ruch bez wciśniętego przycisku też kończy śledzenie – puszczenie
    // przycisku mogło nie dotrzeć (np. trafiło do innego okna Qt), a okno nie może zostać przyklejone.
    bool trackPointer() const { return m_track; }
    void setTrackPointer(bool on) { if (on != m_track) { m_track = on; emit trackPointerChanged(); } }
    QPointF pointer() const { return m_pointer; }
    bool capsLock() const { return m_caps; }
    Q_INVOKABLE bool touchHeld() const { return m_touchId >= 0; }
    // Czy użytkownik właśnie coś „trzyma”: wciśnięty przycisk myszy albo palec na ekranie dotykowym
    Q_INVOKABLE bool pointerHeld() const;
    // Skrót przełączania układu (alt_shift | ctrl_shift | win_space | caps | none) – zgodnie z opcją xkb grp:*_toggle;
    // samo przełączenie robi xkb (cage i kompozytor), my tylko zliczamy dla wskaźnika.
    QString layoutToggle() const { return m_layoutToggle; }
    void setLayoutToggle(const QString &t) { if (t != m_layoutToggle) { m_layoutToggle = t; emit layoutToggleChanged(); } }

signals:
    void activity();            // wejście użytkownika (mysz, klawisz, dotyk) – powiadomienia o bezczynności
    void superTapped();
    void shortcut(const QString &name);
    void triggered(const QString &action);
    void programKey(const QString &action, bool down);
    void captured(const QString &combo);
    void powerKey(const QString &name);        // "power" | "sleep" | "hibernate"
    void pointerAt(qreal x, qreal y, bool touch);
    void pointerMoved(qreal x, qreal y);
    void pointerReleased(qreal x, qreal y);
    void trackPointerChanged();
    void layoutToggleChanged();
    void layoutToggled();
    void capsLockChanged();
    void escapeClosesChanged();

protected:
    bool eventFilter(QObject *obj, QEvent *event) override;

private:
    bool handle(QEvent *event);
    QString m_layoutToggle = QStringLiteral("alt_shift");
    QElapsedTimer m_idle;
    bool m_track = false;
    bool m_escapeCloses = false;
    bool m_menuOpen = false;
    bool m_mediaKeys = false;
    bool m_inhibited = false;
    bool m_recording = false;
    bool m_powerKeys = false;
    bool m_capture = false;
    QHash<QString, QString> m_bindings;
    std::function<bool(const QString &)> m_programActive;
    struct Held { quint32 scan; QString action; Qt::KeyboardModifiers mods; bool down; };
    QList<Held> m_held;          // wciśnięte klawisze skrótów programów – puszczenia też nie widzi żadne okno
    bool m_caps = false, m_follow = false;
    int m_zoomWheel = 0;         // Super + kółko: reszta poniżej jednego ząbka
    void trackCapsLock(const QKeyEvent *ke);
    QPointF m_pointer;
    int m_touchId = -1;          // palec, za którym idzie pointer (pierwszy dotyk); -1 = brak dotyku
    bool m_superDown = false;
    bool m_superUsed = false;
    bool m_altSwitching = false;
    int m_appliedCursor = -1;
};
