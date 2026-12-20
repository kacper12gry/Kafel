#include "datacontrol.h"
#include "clipboard.h"

#include <QPointer>
#include <QSocketNotifier>
#include <QTimer>
#include <QtWaylandCompositor/QWaylandCompositor>

#include <cerrno>
#include <fcntl.h>
#include <thread>
#include <unistd.h>

namespace {

// Zapis danych schowka do rury narzędzia w osobnym wątku: odbiorca czyta we własnym tempie, Kafel nie czeka
void writeAsync(QByteArray bytes, int fd)
{
    std::thread([bytes = std::move(bytes), fd] {
        const int flags = fcntl(fd, F_GETFL);
        if (flags >= 0) fcntl(fd, F_SETFL, flags & ~O_NONBLOCK);
        qsizetype off = 0;
        while (off < bytes.size()) {
            const ssize_t n = ::write(fd, bytes.constData() + off, size_t(bytes.size() - off));
            if (n < 0 && errno == EINTR) continue;
            if (n <= 0) break;            // odbiorca zamknął rurę
            off += n;
        }
        ::close(fd);
    }).detach();
}

// Odczyt wszystkich typów MIME źródła narzędzia (po kolei, przez nieblokujące rury); potem dane idą do schowka Kafla
class SourceReader : public QObject
{
public:
    SourceReader(DataControl *owner, DataControlSource *source) : QObject(owner), m_owner(owner), m_source(source)
    {
        m_mimes = source->mimes;
        m_data = std::make_shared<QMimeData>();
        QTimer::singleShot(5000, this, [this] { finish(); });         // narzędzie nie odpowiada – bierzemy, co jest
        next();
    }
    void sourceGone(DataControlSource *s) { if (s == m_source) m_source = nullptr; }

private:
    void next()
    {
        if (!m_source || m_mimes.isEmpty()) { finish(); return; }
        m_mime = m_mimes.takeFirst();
        m_buf.clear();
        int fds[2];
        if (pipe2(fds, O_CLOEXEC | O_NONBLOCK) < 0) { finish(); return; }
        m_source->send(m_mime, fds[1]);
        ::close(fds[1]);
        m_fd = fds[0];
        m_notifier = new QSocketNotifier(m_fd, QSocketNotifier::Read, this);
        connect(m_notifier, &QSocketNotifier::activated, this, [this] { readSome(); });
    }
    void readSome()
    {
        char chunk[65536];
        for (;;) {
            const ssize_t n = ::read(m_fd, chunk, sizeof chunk);
            if (n > 0) {
                m_buf.append(chunk, n);
                m_total += n;
                if (m_total > ClipboardHistory::kMaxEntryBytes) { closeFd(); finish(); return; }
                continue;
            }
            if (n < 0 && (errno == EAGAIN || errno == EINTR)) return;
            break;                         // koniec danych tego typu
        }
        closeFd();
        if (!m_buf.isEmpty()) m_data->setData(m_mime, m_buf);
        next();
    }
    void closeFd()
    {
        if (m_notifier) { m_notifier->setEnabled(false); m_notifier->deleteLater(); m_notifier = nullptr; }
        if (m_fd >= 0) { ::close(m_fd); m_fd = -1; }
    }
    void finish()
    {
        if (m_done) return;
        m_done = true;
        closeFd();
        if (!m_data->formats().isEmpty()) ClipboardHistory::instance()->received(m_data.get());
        // dane są już u Kafla – narzędzie nie musi ich dłużej trzymać (wl-copy kończy pracę)
        if (m_source && m_owner) m_source->cancel();
        deleteLater();
    }

    QPointer<DataControl> m_owner;
    DataControlSource *m_source;
    QStringList m_mimes;
    QString m_mime;
    QByteArray m_buf;
    qsizetype m_total = 0;
    int m_fd = -1;
    QSocketNotifier *m_notifier = nullptr;
    std::shared_ptr<QMimeData> m_data;
    bool m_done = false;
};

} // namespace

// ================= źródło =================

DataControlSource::DataControlSource(DataControl *owner, wl_client *client, uint32_t id, int version)
    : QtWaylandServer::ext_data_control_source_v1(client, id, version), m_owner(owner)
{
}

void DataControlSource::ext_data_control_source_v1_offer(Resource *resource, const QString &mime_type)
{
    if (used) { wl_resource_post_error(resource->handle, error_invalid_offer, "źródło już użyte"); return; }
    if (!mimes.contains(mime_type)) mimes << mime_type;
}

void DataControlSource::ext_data_control_source_v1_destroy_resource(Resource *)
{
    m_owner->sourceGone(this);
    delete this;
}

// ================= oferta =================

void DataControlOffer::ext_data_control_offer_v1_receive(Resource *, const QString &mime_type, int32_t fd)
{
    if (m_data && m_data->hasFormat(mime_type)) writeAsync(m_data->data(mime_type), fd);
    else ::close(fd);
}

// ================= urządzenie =================

DataControlDevice::DataControlDevice(DataControl *owner, wl_client *client, uint32_t id, int version)
    : QtWaylandServer::ext_data_control_device_v1(client, id, version), m_owner(owner), m_client(client)
{
}

void DataControlDevice::offer(const std::shared_ptr<QMimeData> &data)
{
    if (!data || data->formats().isEmpty()) {
        send_selection(nullptr);
        return;
    }
    auto *o = new DataControlOffer(data);
    o->init(m_client, 0, resource()->version());     // id 0: obiekt tworzy serwer
    send_data_offer(o->resource()->handle);
    for (const QString &f : data->formats()) o->send_offer(o->resource()->handle, f);
    send_selection(o->resource()->handle);
}

DataControlSource *DataControlDevice::sourceFrom(Resource *resource, wl_resource *source)
{
    if (!source) return nullptr;
    auto *r = QtWaylandServer::ext_data_control_source_v1::Resource::fromResource(source);
    auto *s = r ? static_cast<DataControlSource *>(r->ext_data_control_source_v1_object) : nullptr;
    if (s && s->used) {
        wl_resource_post_error(resource->handle, error_used_source, "źródło już raz ustawione");
        return nullptr;
    }
    if (s) s->used = true;
    return s;
}

void DataControlDevice::ext_data_control_device_v1_set_selection(Resource *resource, wl_resource *source)
{
    if (!source) return;          // wyczyszczenie schowka przez narzędzie – Kafel zostawia bieżący (jak Klipper)
    if (DataControlSource *s = sourceFrom(resource, source)) m_owner->adopt(s);
}

void DataControlDevice::ext_data_control_device_v1_set_primary_selection(Resource *resource, wl_resource *source)
{
    if (DataControlSource *s = sourceFrom(resource, source)) s->cancel();
}

void DataControlDevice::ext_data_control_device_v1_destroy_resource(Resource *)
{
    m_owner->deviceGone(this);
    delete this;
}

// ================= menedżer =================

DataControl::DataControl(QWaylandObject *container) : QWaylandCompositorExtensionTemplate<DataControl>(container) {}

void DataControl::initialize()
{
    QWaylandCompositorExtensionTemplate::initialize();
    auto *compositor = qobject_cast<QWaylandCompositor *>(extensionContainer());
    if (!compositor) { qWarning("kafel: DataControl bez kompozytora"); return; }
    init(compositor->display(), 1);
    connect(ClipboardHistory::instance(), &ClipboardHistory::currentChanged, this, &DataControl::broadcast);
}

void DataControl::broadcast()
{
    const auto data = ClipboardHistory::instance()->current();
    for (DataControlDevice *d : std::as_const(m_devices)) d->offer(data);
}

void DataControl::ext_data_control_manager_v1_create_data_source(Resource *resource, uint32_t id)
{
    m_sources.append(new DataControlSource(this, resource->client(), id, resource->version()));
}

void DataControl::ext_data_control_manager_v1_get_data_device(Resource *resource, uint32_t id, wl_resource *)
{
    auto *d = new DataControlDevice(this, resource->client(), id, resource->version());
    m_devices.append(d);
    d->offer(ClipboardHistory::instance()->current());       // od razu bieżący schowek (wl-paste)
}

void DataControl::adopt(DataControlSource *source)
{
    if (source->mimes.isEmpty()) { source->cancel(); return; }
    new SourceReader(this, source);
}

void DataControl::sourceGone(DataControlSource *source)
{
    m_sources.removeAll(source);
    for (QObject *o : children())
        if (auto *r = dynamic_cast<SourceReader *>(o)) r->sourceGone(source);
}
