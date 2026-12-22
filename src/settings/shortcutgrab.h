#pragma once

#include <QObject>
#include <QPointer>
#include <QWindow>

// Na czas nagrywania skrótu okno Ustawień prosi kompozytor o wszystkie klawisze (zwp_keyboard_shortcuts_inhibit_manager_v1),
// inaczej Super+L zablokowałby ekran zamiast zapisać się w polu. Poza Waylandem nic nie robi.
class ShortcutGrab : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool active READ active NOTIFY activeChanged)
public:
    explicit ShortcutGrab(QObject *parent = nullptr) : QObject(parent) {}
    ~ShortcutGrab() override;
    bool active() const { return m_inhibitor != nullptr; }
    Q_INVOKABLE void start(QWindow *window);
    Q_INVOKABLE void stop();
signals:
    void activeChanged();
private:
    struct zwp_keyboard_shortcuts_inhibit_manager_v1 *m_manager = nullptr;
    struct zwp_keyboard_shortcuts_inhibitor_v1 *m_inhibitor = nullptr;
    bool m_searched = false;
};
