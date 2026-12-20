#pragma once

#include <QList>
#include <QStringList>
#include <QtWaylandCompositor/QWaylandCompositorExtensionTemplate>

#include "qwayland-server-primary-selection-unstable-v1.h"

class PrimarySelection;
class QWaylandSurface;

// Źródło zaznaczenia programu (zaznaczony tekst): typy MIME, dane na żądanie przez send(mime, fd)
class PrimarySource : public QtWaylandServer::zwp_primary_selection_source_v1
{
public:
    PrimarySource(PrimarySelection *owner, wl_client *client, uint32_t id, int version);
    QStringList mimeTypes() const { return m_mimes; }
    void send(const QString &mime, int fd) { send_send(mime, fd); }
    void cancel() { send_cancelled(); }

protected:
    void zwp_primary_selection_source_v1_offer(Resource *resource, const QString &mime_type) override;
    void zwp_primary_selection_source_v1_destroy(Resource *resource) override;
    void zwp_primary_selection_source_v1_destroy_resource(Resource *resource) override;

private:
    PrimarySelection *m_owner;
    QStringList m_mimes;
};

// Oferta dla programu z fokusem: receive(mime, fd) przekazuje deskryptor do źródła
class PrimaryOffer : public QtWaylandServer::zwp_primary_selection_offer_v1
{
public:
    PrimaryOffer(PrimarySelection *owner, PrimarySource *source) : m_owner(owner), m_source(source) {}
    PrimarySource *source() const { return m_source; }
    void detach() { m_source = nullptr; }

protected:
    void zwp_primary_selection_offer_v1_receive(Resource *resource, const QString &mime_type, int32_t fd) override;
    void zwp_primary_selection_offer_v1_destroy(Resource *resource) override;
    void zwp_primary_selection_offer_v1_destroy_resource(Resource *resource) override;

private:
    PrimarySelection *m_owner;
    PrimarySource *m_source;
};

class PrimaryDevice : public QtWaylandServer::zwp_primary_selection_device_v1
{
public:
    PrimaryDevice(PrimarySelection *owner, wl_client *client, uint32_t id, int version);
    wl_client *client() const { return m_client; }
    void offer(PrimarySource *source);       // nowa oferta (albo brak zaznaczenia)

protected:
    void zwp_primary_selection_device_v1_set_selection(Resource *resource, wl_resource *source, uint32_t serial) override;
    void zwp_primary_selection_device_v1_destroy(Resource *resource) override;
    void zwp_primary_selection_device_v1_destroy_resource(Resource *resource) override;

private:
    PrimarySelection *m_owner;
    wl_client *m_client;
};

// Serwer zwp_primary_selection_device_manager_v1: zaznaczony tekst wklejany środkowym przyciskiem myszy.
// Zaznaczenie dostaje tylko program z fokusem klawiatury (jak schowek); znika razem z programem, który je ma.
class PrimarySelection : public QWaylandCompositorExtensionTemplate<PrimarySelection>,
                         public QtWaylandServer::zwp_primary_selection_device_manager_v1
{
    Q_OBJECT
public:
    explicit PrimarySelection(QWaylandObject *container = nullptr);
    void initialize() override;
    static const struct wl_interface *interface() { return QtWaylandServer::zwp_primary_selection_device_manager_v1::interface(); }
    static QByteArray interfaceName() { return QtWaylandServer::zwp_primary_selection_device_manager_v1::interfaceName(); }

    // obiekty protokołu
    void setSelection(PrimaryDevice *device, PrimarySource *source);
    void sourceGone(PrimarySource *source);
    void deviceGone(PrimaryDevice *device) { m_devices.removeAll(device); }
    void offerGone(PrimaryOffer *offer) { m_offers.removeAll(offer); }
    void addOffer(PrimaryOffer *offer) { m_offers.append(offer); }
    bool alive(PrimarySource *source) const { return source && m_sources.contains(source); }
    void addSource(PrimarySource *source) { m_sources.append(source); }

protected:
    void zwp_primary_selection_device_manager_v1_create_source(Resource *resource, uint32_t id) override;
    void zwp_primary_selection_device_manager_v1_get_device(Resource *resource, uint32_t id, wl_resource *seat) override;
    void zwp_primary_selection_device_manager_v1_destroy(Resource *resource) override;

private:
    void focusChanged(QWaylandSurface *surface);
    void offerTo(wl_client *client);
    wl_client *focusedClient() const;

    QList<PrimarySource *> m_sources;
    QList<PrimaryDevice *> m_devices;
    QList<PrimaryOffer *> m_offers;
    PrimarySource *m_current = nullptr;
    bool m_hooked = false;
};
