#pragma once

#include <QList>
#include <QPointer>
#include <QtWaylandCompositor/QWaylandCompositorExtensionTemplate>
#include <QtWaylandCompositor/QWaylandSurface>

#include "qwayland-server-keyboard-shortcuts-inhibit-unstable-v1.h"

class ShortcutsInhibit;

// Prośba programu (maszyna wirtualna, zdalny pulpit) o wszystkie klawisze, także skróty Kafla
class ShortcutsInhibitor : public QtWaylandServer::zwp_keyboard_shortcuts_inhibitor_v1
{
public:
    ShortcutsInhibitor(ShortcutsInhibit *owner, wl_client *client, uint32_t id, int version, QWaylandSurface *surface);
    QWaylandSurface *surface() const { return m_surface; }
    bool active() const { return m_active; }
    void setActive(bool a);
    bool suspended = false;      // Super+Esc: skróty wróciły do Kafla do następnego wejścia w okno
    bool announced = false;      // dymek z podpowiedzią już był

protected:
    void zwp_keyboard_shortcuts_inhibitor_v1_destroy(Resource *resource) override;
    void zwp_keyboard_shortcuts_inhibitor_v1_destroy_resource(Resource *resource) override;

private:
    ShortcutsInhibit *m_owner;
    QPointer<QWaylandSurface> m_surface;
    bool m_active = false;
};

// Serwer zwp_keyboard_shortcuts_inhibit_manager_v1. Gdy okno z prośbą ma fokus klawiatury, skróty Kafla (Super,
// Alt+Tab, Super+L…) trafiają do programu (ShellKeys.shortcutsInhibited). Zawsze działają: Super+Esc (przywraca
// skróty Kafla), Ctrl+Alt+Backspace i zmiana konsoli.
class ShortcutsInhibit : public QWaylandCompositorExtensionTemplate<ShortcutsInhibit>,
                         public QtWaylandServer::zwp_keyboard_shortcuts_inhibit_manager_v1
{
    Q_OBJECT
    Q_PROPERTY(bool active READ active NOTIFY activeChanged)
    // powłoka pozwala (bez ekranu blokady); nakładki i Start same zabierają fokus programowi
    Q_PROPERTY(bool allowed READ allowed WRITE setAllowed NOTIFY allowedChanged)
public:
    explicit ShortcutsInhibit(QWaylandObject *container = nullptr);
    void initialize() override;
    static const struct wl_interface *interface() { return QtWaylandServer::zwp_keyboard_shortcuts_inhibit_manager_v1::interface(); }
    static QByteArray interfaceName() { return QtWaylandServer::zwp_keyboard_shortcuts_inhibit_manager_v1::interfaceName(); }

    bool active() const { return m_active; }
    bool allowed() const { return m_allowed; }
    void setAllowed(bool a);
    // Super+Esc
    Q_INVOKABLE void suspend();

    void remove(ShortcutsInhibitor *i);
    void update();

signals:
    void activeChanged();
    void allowedChanged();
    // pierwsze przejęcie skrótów przez okno – powłoka pokazuje podpowiedź
    void announce(QWaylandSurface *surface);

protected:
    void zwp_keyboard_shortcuts_inhibit_manager_v1_destroy(Resource *resource) override;
    void zwp_keyboard_shortcuts_inhibit_manager_v1_inhibit_shortcuts(Resource *resource, uint32_t id, wl_resource *surface,
                                                                     wl_resource *seat) override;

private:
    QWaylandSurface *focus() const;
    QList<ShortcutsInhibitor *> m_inhibitors;
    QPointer<QWaylandSurface> m_lastFocus;
    bool m_active = false;
    bool m_allowed = true;
    bool m_hooked = false;
};
