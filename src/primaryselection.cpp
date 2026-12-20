#include "primaryselection.h"

#include <QtWaylandCompositor/QWaylandClient>
#include <QtWaylandCompositor/QWaylandCompositor>
#include <QtWaylandCompositor/QWaylandSeat>
#include <QtWaylandCompositor/QWaylandSurface>

#include <unistd.h>

// ================= źródło =================

PrimarySource::PrimarySource(PrimarySelection *owner, wl_client *client, uint32_t id, int version)
    : QtWaylandServer::zwp_primary_selection_source_v1(client, id, version), m_owner(owner)
{
    m_owner->addSource(this);
}

void PrimarySource::zwp_primary_selection_source_v1_offer(Resource *, const QString &mime_type)
{
    if (!m_mimes.contains(mime_type)) m_mimes << mime_type;
}

void PrimarySource::zwp_primary_selection_source_v1_destroy(Resource *resource) { wl_resource_destroy(resource->handle); }

void PrimarySource::zwp_primary_selection_source_v1_destroy_resource(Resource *)
{
    m_owner->sourceGone(this);
    delete this;
}

// ================= oferta =================

void PrimaryOffer::zwp_primary_selection_offer_v1_receive(Resource *, const QString &mime_type, int32_t fd)
{
    // dane piszą się prosto od programu źródłowego do odbiorcy; nieaktualna oferta – odbiorca dostaje pusty strumień
    if (m_owner->alive(m_source) && m_source->mimeTypes().contains(mime_type)) m_source->send(mime_type, fd);
    close(fd);
}

void PrimaryOffer::zwp_primary_selection_offer_v1_destroy(Resource *resource) { wl_resource_destroy(resource->handle); }

void PrimaryOffer::zwp_primary_selection_offer_v1_destroy_resource(Resource *)
{
    m_owner->offerGone(this);
    delete this;
}

// ================= urządzenie (jedno na program i miejsce) =================

PrimaryDevice::PrimaryDevice(PrimarySelection *owner, wl_client *client, uint32_t id, int version)
    : QtWaylandServer::zwp_primary_selection_device_v1(client, id, version), m_owner(owner), m_client(client)
{
}

void PrimaryDevice::offer(PrimarySource *source)
{
    if (!source) {
        send_selection(nullptr);
        return;
    }
    auto *o = new PrimaryOffer(m_owner, source);
    o->init(m_client, 0, resource()->version());       // id 0: obiekt tworzy serwer
    m_owner->addOffer(o);
    send_data_offer(o->resource()->handle);
    for (const QString &m : source->mimeTypes()) o->send_offer(m);
    send_selection(o->resource()->handle);
}

void PrimaryDevice::zwp_primary_selection_device_v1_set_selection(Resource *, wl_resource *source, uint32_t)
{
    PrimarySource *s = nullptr;
    if (source)
        if (auto *r = QtWaylandServer::zwp_primary_selection_source_v1::Resource::fromResource(source))
            s = static_cast<PrimarySource *>(r->zwp_primary_selection_source_v1_object);
    m_owner->setSelection(this, s);
}

void PrimaryDevice::zwp_primary_selection_device_v1_destroy(Resource *resource) { wl_resource_destroy(resource->handle); }

void PrimaryDevice::zwp_primary_selection_device_v1_destroy_resource(Resource *)
{
    m_owner->deviceGone(this);
    delete this;
}

// ================= menedżer =================

PrimarySelection::PrimarySelection(QWaylandObject *container)
    : QWaylandCompositorExtensionTemplate<PrimarySelection>(container)
{
}

void PrimarySelection::initialize()
{
    QWaylandCompositorExtensionTemplate::initialize();
    auto *compositor = qobject_cast<QWaylandCompositor *>(extensionContainer());
    if (!compositor) { qWarning("kafel: PrimarySelection bez kompozytora"); return; }
    init(compositor->display(), 1);
}

wl_client *PrimarySelection::focusedClient() const
{
    auto *compositor = qobject_cast<QWaylandCompositor *>(extensionContainer());
    QWaylandSeat *seat = compositor ? compositor->defaultSeat() : nullptr;
    QWaylandSurface *s = seat ? seat->keyboardFocus() : nullptr;
    return s && s->client() ? s->client()->client() : nullptr;
}

void PrimarySelection::zwp_primary_selection_device_manager_v1_create_source(Resource *resource, uint32_t id)
{
    new PrimarySource(this, resource->client(), id, resource->version());
}

void PrimarySelection::zwp_primary_selection_device_manager_v1_get_device(Resource *resource, uint32_t id, wl_resource *)
{
    if (!m_hooked) {
        auto *compositor = qobject_cast<QWaylandCompositor *>(extensionContainer());
        if (compositor && compositor->defaultSeat()) {
            m_hooked = true;
            // fokus zmienia się przed kliknięciem w oknie – zaznaczenie dociera przed środkowym przyciskiem
            connect(compositor->defaultSeat(), &QWaylandSeat::keyboardFocusChanged, this,
                    [this](QWaylandSurface *now, QWaylandSurface *) { focusChanged(now); });
        }
    }
    auto *d = new PrimaryDevice(this, resource->client(), id, resource->version());
    m_devices.append(d);
    if (resource->client() == focusedClient()) d->offer(m_current);
}

void PrimarySelection::zwp_primary_selection_device_manager_v1_destroy(Resource *resource)
{
    wl_resource_destroy(resource->handle);
}

void PrimarySelection::setSelection(PrimaryDevice *device, PrimarySource *source)
{
    Q_UNUSED(device);
    if (source == m_current) return;
    if (m_current) m_current->cancel();       // poprzednie źródło: już nie jest zaznaczeniem
    m_current = source;
    offerTo(focusedClient());
}

void PrimarySelection::sourceGone(PrimarySource *source)
{
    m_sources.removeAll(source);
    for (PrimaryOffer *o : std::as_const(m_offers))
        if (o->source() == source) o->detach();
    if (m_current == source) {
        m_current = nullptr;
        offerTo(focusedClient());
    }
}

void PrimarySelection::focusChanged(QWaylandSurface *surface)
{
    if (surface && surface->client()) offerTo(surface->client()->client());
}

void PrimarySelection::offerTo(wl_client *client)
{
    if (!client) return;
    for (PrimaryDevice *d : std::as_const(m_devices))
        if (d->client() == client) d->offer(m_current);
}
