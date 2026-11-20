#pragma once

// Klawiatura ekranowa – zaplecze (wygląd i układ: qml/OnScreenKeyboard.qml):
//  - tryb tabletu: przełącznik laptopa 2 w 1 (libinput, SW_TABLET_MODE) – w tym trybie klawiatura pokazuje się
//    sama, gdy w programie aktywne jest pole tekstowe; poza nim – gdy pole dotknięto palcem;
//  - pole tekstowe: program włącza text-input (zwp_text_input_v3 / v2) na powierzchni z fokusem;
//  - pisanie: tekst przez text-input (commit_string – działa każdy znak, także „ą”), gdy program go obsługuje,
//    inaczej klawisze; klawisze sterujące (Backspace, Enter, strzałki…) zawsze jako zwykłe klawisze.

#include <QObject>
#include <QPointer>

class QWaylandCompositor;
class QWaylandSurface;
class QWaylandInputMethodControl;

class Osk : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool tabletMode READ tabletMode NOTIFY tabletModeChanged)
    Q_PROPERTY(bool touchscreen READ touchscreen NOTIFY touchscreenChanged)
    Q_PROPERTY(bool textFieldFocused READ textFieldFocused NOTIFY textFieldFocusedChanged)
    Q_PROPERTY(bool lastInputTouch READ lastInputTouch NOTIFY lastInputTouchChanged)
public:
    static Osk *instance();
    void setCompositor(QWaylandCompositor *compositor);

    bool tabletMode() const { return m_tabletMode || m_forceTablet; }
    bool touchscreen() const { return m_touchscreen || m_forceTablet; }
    bool textFieldFocused() const { return m_textField; }
    bool lastInputTouch() const { return m_lastTouch; }

    void setTabletMode(bool on);         // z wejścia KMS (przełącznik)
    void setTouchscreen(bool present);   // z wejścia KMS (urządzenia)

    // Tekst do programu z fokusem (np. „ą”, „A”, „@”); false = nie dało się (brak okna z fokusem)
    Q_INVOKABLE bool typeText(const QString &text);
    // Klawisz sterujący (Qt::Key_Backspace, Key_Return, Key_Left, Key_Tab…), opcjonalnie z Ctrl
    Q_INVOKABLE bool pressKey(int qtKey, bool ctrl = false);

signals:
    void tabletModeChanged();
    void touchscreenChanged();
    void textFieldFocusedChanged();
    void lastInputTouchChanged();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private slots:
    void updateTextField();

private:
    Osk();
    void focusChanged(QWaylandSurface *surface);
    void setLastTouch(bool touch);

    QWaylandCompositor *m_compositor = nullptr;
    QPointer<QWaylandSurface> m_focus;
    QMetaObject::Connection m_imConn, m_destroyConn;
    bool m_tabletMode = false, m_touchscreen = false, m_textField = false, m_lastTouch = false;
    bool m_forceTablet = false;          // KAFEL_TEST_TABLET=1 (testy)
};
