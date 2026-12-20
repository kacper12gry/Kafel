#pragma once

#include <QList>
#include <QMimeData>
#include <QObject>
#include <QStringList>
#include <QtWaylandCompositor/QWaylandCompositorExtensionTemplate>

#include <memory>

#include "qwayland-server-ext-data-control-v1.h"

class DataControl;

// Źródło narzędzia (wl-copy, KDE Connect): typy MIME; dane czytamy od razu i przejmujemy jak każdy schowek
class DataControlSource : public QtWaylandServer::ext_data_control_source_v1
{
public:
    DataControlSource(DataControl *owner, wl_client *client, uint32_t id, int version);
    QStringList mimes;
    bool used = false;
    void send(const QString &mime, int fd) { send_send(mime, fd); }
    void cancel() { send_cancelled(); }

protected:
    void ext_data_control_source_v1_offer(Resource *resource, const QString &mime_type) override;
    void ext_data_control_source_v1_destroy(Resource *resource) override { wl_resource_destroy(resource->handle); }
    void ext_data_control_source_v1_destroy_resource(Resource *resource) override;

private:
    DataControl *m_owner;
};

// Oferta bieżącego schowka – dane z kopii Kafla (program, z którego skopiowano, mógł się już zamknąć)
class DataControlOffer : public QtWaylandServer::ext_data_control_offer_v1
{
public:
    explicit DataControlOffer(std::shared_ptr<QMimeData> data) : m_data(std::move(data)) {}

protected:
    void ext_data_control_offer_v1_receive(Resource *resource, const QString &mime_type, int32_t fd) override;
    void ext_data_control_offer_v1_destroy(Resource *resource) override { wl_resource_destroy(resource->handle); }
    void ext_data_control_offer_v1_destroy_resource(Resource *) override { delete this; }

private:
    std::shared_ptr<QMimeData> m_data;
};

class DataControlDevice : public QtWaylandServer::ext_data_control_device_v1
{
public:
    DataControlDevice(DataControl *owner, wl_client *client, uint32_t id, int version);
    void offer(const std::shared_ptr<QMimeData> &data);

protected:
    void ext_data_control_device_v1_set_selection(Resource *resource, wl_resource *source) override;
    void ext_data_control_device_v1_set_primary_selection(Resource *resource, wl_resource *source) override;
    void ext_data_control_device_v1_destroy(Resource *resource) override { wl_resource_destroy(resource->handle); }
    void ext_data_control_device_v1_destroy_resource(Resource *resource) override;

private:
    DataControlSource *sourceFrom(Resource *resource, wl_resource *source);
    DataControl *m_owner;
    wl_client *m_client;
};

// Serwer ext_data_control_manager_v1: narzędzia schowka bez okna – wl-copy/wl-paste (bez mignięcia okna),
// menedżery historii (cliphist: wl-paste --watch), synchronizacja schowka (KDE Connect). Widzą ten sam schowek co
// programy (kopię Kafla, src/clipboard.*); ustawiony przez narzędzie trafia do historii i programów jak skopiowany.
// Zaznaczenie (primary) przez to API nie jest obsługiwane – źródło dostaje od razu „cancelled”.
class DataControl : public QWaylandCompositorExtensionTemplate<DataControl>, public QtWaylandServer::ext_data_control_manager_v1
{
    Q_OBJECT
public:
    explicit DataControl(QWaylandObject *container = nullptr);
    void initialize() override;
    static const struct wl_interface *interface() { return QtWaylandServer::ext_data_control_manager_v1::interface(); }
    static QByteArray interfaceName() { return QtWaylandServer::ext_data_control_manager_v1::interfaceName(); }

    void adopt(DataControlSource *source);       // narzędzie ustawia schowek
    void sourceGone(DataControlSource *source);
    void deviceGone(DataControlDevice *device) { m_devices.removeAll(device); }

protected:
    void ext_data_control_manager_v1_create_data_source(Resource *resource, uint32_t id) override;
    void ext_data_control_manager_v1_get_data_device(Resource *resource, uint32_t id, wl_resource *seat) override;
    void ext_data_control_manager_v1_destroy(Resource *resource) override { wl_resource_destroy(resource->handle); }

private:
    void broadcast();
    QList<DataControlDevice *> m_devices;
    QList<DataControlSource *> m_sources;        // żyjące źródła (czytanie może przeżyć ich zniszczenie)
};
