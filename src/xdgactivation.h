#pragma once

#include <QElapsedTimer>
#include <QHash>
#include <QPointer>
#include <QtWaylandCompositor/QWaylandCompositorExtensionTemplate>
#include <QtWaylandCompositor/QWaylandSurface>

#include "qwayland-server-xdg-activation-v1.h"

class XdgActivation;

// Prośba programu o token (xdg_activation_token_v1): numer zdarzenia wejścia, powierzchnia, app_id, potem commit
class XdgActivationToken : public QtWaylandServer::xdg_activation_token_v1
{
public:
    XdgActivationToken(XdgActivation *owner, wl_client *client, uint32_t id, int version);

protected:
    void xdg_activation_token_v1_set_serial(Resource *resource, uint32_t serial, wl_resource *seat) override;
    void xdg_activation_token_v1_set_app_id(Resource *resource, const QString &app_id) override;
    void xdg_activation_token_v1_set_surface(Resource *resource, wl_resource *surface) override;
    void xdg_activation_token_v1_commit(Resource *resource) override;
    void xdg_activation_token_v1_destroy(Resource *resource) override;
    void xdg_activation_token_v1_destroy_resource(Resource *resource) override;

private:
    XdgActivation *m_owner;
    wl_client *m_client;
    QPointer<QWaylandSurface> m_surface;
    QString m_appId;
    bool m_serial = false;
    bool m_committed = false;
};

// Serwer xdg_activation_v1: program przenosi na wierzch swoje albo cudze okno (link z komunikatora otwiera kartę
// w działającej przeglądarce, akcja powiadomienia, drugie uruchomienie programu z jedną instancją).
// Okno dostaje fokus tylko z ważnym tokenem: wydanym programowi, który miał wtedy fokus, albo przez samego Kafla
// (Start, powiadomienia); inny – okno tylko prosi o uwagę (przycisk na pasku zadań).
class XdgActivation : public QWaylandCompositorExtensionTemplate<XdgActivation>, public QtWaylandServer::xdg_activation_v1
{
    Q_OBJECT
public:
    explicit XdgActivation(QWaylandObject *container = nullptr);
    ~XdgActivation() override;
    void initialize() override;
    static const struct wl_interface *interface() { return QtWaylandServer::xdg_activation_v1::interface(); }
    static QByteArray interfaceName() { return QtWaylandServer::xdg_activation_v1::interfaceName(); }
    static XdgActivation *instance();

    // token od Kafla (uruchomienie programu, kliknięte powiadomienie) – zawsze ważny
    Q_INVOKABLE QString issueToken(const QString &appId = QString());
    // token programu: ważny, jeśli program ma fokus klawiatury (albo jego powierzchnia)
    QString issueClientToken(wl_client *client, QWaylandSurface *surface, const QString &appId, bool serial);

signals:
    void activationRequested(QWaylandSurface *surface);     // na wierzch z fokusem
    void attentionRequested(QWaylandSurface *surface);      // tylko prośba o uwagę

protected:
    void xdg_activation_v1_destroy(Resource *resource) override;
    void xdg_activation_v1_get_activation_token(Resource *resource, uint32_t id) override;
    void xdg_activation_v1_activate(Resource *resource, const QString &token, wl_resource *surface) override;

private:
    QString newToken();
    void expire();
    struct Entry { qint64 issued; bool trusted; QString appId; };
    QHash<QString, Entry> m_tokens;
    QElapsedTimer m_clock;
};
