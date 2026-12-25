#include "pipewirestream.h"

#include <QSocketNotifier>

#include <cerrno>
#include <cstring>
#include <ctime>
#include <mutex>

#include <pipewire/pipewire.h>
#include <spa/param/video/format-utils.h>
#include <spa/param/buffers.h>
#include <spa/param/param.h>
#include <spa/buffer/meta.h>
#include <spa/pod/builder.h>
#include <spa/utils/result.h>

// Połączenie z PipeWire: pętla w wątku głównym Qt, wspólne dla strumieni (trzymają je). Gdy PipeWire się skończy (restart
// po aktualizacji), następny strumień dostaje nowe.
struct PipeWireConnection {
    pw_loop *loop = nullptr;
    pw_context *context = nullptr;
    pw_core *core = nullptr;
    spa_hook listener {};
    std::unique_ptr<QSocketNotifier> notifier;
    bool lost = false;

    ~PipeWireConnection()
    {
        notifier.reset();
        if (core) {
            spa_hook_remove(&listener);
            pw_core_disconnect(core);
        }
        if (context) pw_context_destroy(context);
        if (loop) pw_loop_destroy(loop);
    }
    // pętla PipeWire nie budzi się sama po naszych wywołaniach z wątku głównego – obsługujemy zaległe zdarzenia
    void iterate()
    {
        pw_loop_enter(loop);
        pw_loop_iterate(loop, 0);
        pw_loop_leave(loop);
    }
};

namespace {

std::shared_ptr<PipeWireConnection> connection()
{
    static auto &current = *new std::shared_ptr<PipeWireConnection>;       // bez sprzątania przy końcu programu
    if (current && !current->lost) return current;
    static std::once_flag once;
    std::call_once(once, [] { pw_init(nullptr, nullptr); });
    auto c = std::make_shared<PipeWireConnection>();
    c->loop = pw_loop_new(nullptr);
    c->context = c->loop ? pw_context_new(c->loop, nullptr, 0) : nullptr;
    c->core = c->context ? pw_context_connect(c->context, nullptr, 0) : nullptr;
    if (!c->core) {
        qWarning("kafel: PipeWire niedostępny – udostępnianie ekranu nie zadziała");
        return {};
    }
    static const pw_core_events events = [] {
        pw_core_events e {};
        e.version = PW_VERSION_CORE_EVENTS;
        e.error = [](void *data, uint32_t id, int, int res, const char *) {
            if (id == PW_ID_CORE && res == -EPIPE) static_cast<PipeWireConnection *>(data)->lost = true;
        };
        return e;
    }();
    pw_core_add_listener(c->core, &c->listener, &events, c.get());
    c->notifier = std::make_unique<QSocketNotifier>(pw_loop_get_fd(c->loop), QSocketNotifier::Read);
    QObject::connect(c->notifier.get(), &QSocketNotifier::activated, [c = c.get()] { c->iterate(); });
    qInfo("kafel: PipeWire połączony (biblioteka %s)", pw_get_library_version());
    current = c;
    return c;
}

const spa_pod *buildFormat(spa_pod_builder *b, QSize size, int maxFps)
{
    spa_rectangle rect = SPA_RECTANGLE(uint32_t(size.width()), uint32_t(size.height()));
    spa_fraction zero = SPA_FRACTION(0, 1);
    spa_fraction maxRate = SPA_FRACTION(uint32_t(maxFps), 1);
    spa_fraction minRate = SPA_FRACTION(1, 1);
    return static_cast<const spa_pod *>(spa_pod_builder_add_object(b,
        SPA_TYPE_OBJECT_Format, SPA_PARAM_EnumFormat,
        SPA_FORMAT_mediaType, SPA_POD_Id(SPA_MEDIA_TYPE_video),
        SPA_FORMAT_mediaSubtype, SPA_POD_Id(SPA_MEDIA_SUBTYPE_raw),
        SPA_FORMAT_VIDEO_format, SPA_POD_Id(SPA_VIDEO_FORMAT_BGRx),
        SPA_FORMAT_VIDEO_size, SPA_POD_Rectangle(&rect),
        SPA_FORMAT_VIDEO_framerate, SPA_POD_Fraction(&zero),
        SPA_FORMAT_VIDEO_maxFramerate, SPA_POD_CHOICE_RANGE_Fraction(&maxRate, &minRate, &maxRate)));
}

} // namespace

bool PipeWireStream::available()
{
    return connection() != nullptr;
}

PipeWireStream::PipeWireStream(const QString &name, QSize size, int maxFps, QObject *parent)
    : QObject(parent), m_connection(connection()), m_size(size), m_maxFps(maxFps)
{
    if (!m_connection || size.isEmpty())
        return;
    pw_properties *props = pw_properties_new(PW_KEY_MEDIA_CLASS, "Video/Source",
                                             PW_KEY_MEDIA_ROLE, "Screen",
                                             PW_KEY_NODE_NAME, "kafel-screencast",
                                             PW_KEY_NODE_DESCRIPTION, name.toUtf8().constData(),
                                             nullptr);
    m_stream = pw_stream_new(m_connection->core, "kafel-screencast", props);
    if (!m_stream) {
        qWarning("kafel: PipeWire: nie udało się utworzyć strumienia");
        return;
    }
    static pw_stream_events events = [] {
        pw_stream_events e {};
        e.version = PW_VERSION_STREAM_EVENTS;
        e.state_changed = [](void *d, pw_stream_state o, pw_stream_state s, const char *err) {
            PipeWireStream::onStateChanged(d, int(o), int(s), err);
        };
        e.param_changed = &PipeWireStream::onParamChanged;
        e.process = &PipeWireStream::onProcess;
        return e;
    }();
    m_listener = new spa_hook {};
    pw_stream_add_listener(m_stream, m_listener, &events, this);

    uint8_t buffer[1024];
    spa_pod_builder b = SPA_POD_BUILDER_INIT(buffer, sizeof buffer);
    const spa_pod *params[1] = { buildFormat(&b, m_size, m_maxFps) };
    const int rc = pw_stream_connect(m_stream, PW_DIRECTION_OUTPUT, PW_ID_ANY,
                                     pw_stream_flags(PW_STREAM_FLAG_DRIVER | PW_STREAM_FLAG_MAP_BUFFERS), params, 1);
    if (rc < 0) {
        qWarning("kafel: PipeWire: połączenie strumienia nieudane: %s", spa_strerror(rc));
        pw_stream_destroy(m_stream);
        m_stream = nullptr;
        return;
    }
    m_connection->iterate();
}

PipeWireStream::~PipeWireStream()
{
    if (m_stream) {
        spa_hook_remove(m_listener);
        pw_stream_destroy(m_stream);
        m_connection->iterate();
    }
    delete m_listener;
}

void PipeWireStream::onStateChanged(void *data, int, int state, const char *error)
{
    auto *self = static_cast<PipeWireStream *>(data);
    switch (pw_stream_state(state)) {
    case PW_STREAM_STATE_PAUSED:
        // węzeł istnieje – identyfikator znany; odbiorca jeszcze nie pobiera klatek
        if (self->m_nodeId == 0xffffffff) {
            self->m_nodeId = pw_stream_get_node_id(self->m_stream);
            QMetaObject::invokeMethod(self, [self] { emit self->ready(self->m_nodeId); }, Qt::QueuedConnection);
        }
        self->m_streaming = false;
        break;
    case PW_STREAM_STATE_STREAMING:
        self->m_streaming = true;
        QMetaObject::invokeMethod(self, [self] { emit self->frameNeeded(); }, Qt::QueuedConnection);
        break;
    case PW_STREAM_STATE_ERROR:
        qWarning("kafel: PipeWire: błąd strumienia: %s", error ? error : "?");
        Q_FALLTHROUGH();
    case PW_STREAM_STATE_UNCONNECTED:
        self->m_streaming = false;
        QMetaObject::invokeMethod(self, [self] { emit self->closed(); }, Qt::QueuedConnection);
        break;
    default:
        break;
    }
}

void PipeWireStream::onParamChanged(void *data, uint32_t id, const spa_pod *param)
{
    auto *self = static_cast<PipeWireStream *>(data);
    if (id != SPA_PARAM_Format || !param)
        return;
    spa_video_info_raw info {};
    if (spa_format_video_raw_parse(param, &info) < 0)
        return;
    self->m_size = QSize(int(info.size.width), int(info.size.height));
    self->m_negotiated = true;
    const int stride = SPA_ROUND_UP_N(self->m_size.width() * 4, 4);

    uint8_t buffer[1024];
    spa_pod_builder b = SPA_POD_BUILDER_INIT(buffer, sizeof buffer);
    const spa_pod *params[2];
    params[0] = static_cast<const spa_pod *>(spa_pod_builder_add_object(&b,
        SPA_TYPE_OBJECT_ParamBuffers, SPA_PARAM_Buffers,
        SPA_PARAM_BUFFERS_buffers, SPA_POD_CHOICE_RANGE_Int(4, 2, 16),
        SPA_PARAM_BUFFERS_blocks, SPA_POD_Int(1),
        SPA_PARAM_BUFFERS_size, SPA_POD_Int(stride * self->m_size.height()),
        SPA_PARAM_BUFFERS_stride, SPA_POD_Int(stride),
        SPA_PARAM_BUFFERS_dataType, SPA_POD_CHOICE_FLAGS_Int((1 << SPA_DATA_MemFd) | (1 << SPA_DATA_MemPtr))));
    params[1] = static_cast<const spa_pod *>(spa_pod_builder_add_object(&b,
        SPA_TYPE_OBJECT_ParamMeta, SPA_PARAM_Meta,
        SPA_PARAM_META_type, SPA_POD_Id(SPA_META_Header),
        SPA_PARAM_META_size, SPA_POD_Int(sizeof(spa_meta_header))));
    pw_stream_update_params(self->m_stream, params, 2);
    QMetaObject::invokeMethod(self, [self] { emit self->frameNeeded(); }, Qt::QueuedConnection);
}

void PipeWireStream::updateFormat()
{
    uint8_t buffer[1024];
    spa_pod_builder b = SPA_POD_BUILDER_INIT(buffer, sizeof buffer);
    const spa_pod *params[1] = { buildFormat(&b, m_size, m_maxFps) };
    m_negotiated = false;
    pw_stream_update_params(m_stream, params, 1);
    m_connection->iterate();
}

void PipeWireStream::pushFrame(QByteArray pixels, QSize size, int stride, bool bottomUp)
{
    if (!m_stream)
        return;
    if (size != m_size) {
        // okno zmieniło rozmiar: nowy format; klatki pomijamy, aż odbiorca go przyjmie
        m_size = size;
        updateFormat();
        return;
    }
    m_frame = std::move(pixels);
    m_frameSize = size;
    m_frameStride = stride;
    m_frameBottomUp = bottomUp;
    m_haveFrame = true;
    if (m_streaming && m_negotiated) {
        pw_stream_trigger_process(m_stream);
        m_connection->iterate();
    }
}

void PipeWireStream::onProcess(void *data)
{
    static_cast<PipeWireStream *>(data)->process();
}

void PipeWireStream::process()
{
    if (!m_haveFrame || m_frameSize != m_size)
        return;
    pw_buffer *buf = pw_stream_dequeue_buffer(m_stream);
    if (!buf)
        return;     // odbiorca nie nadąża – klatka przepada
    spa_buffer *sb = buf->buffer;
    spa_data &d = sb->datas[0];
    if (!d.data) {
        pw_stream_queue_buffer(m_stream, buf);
        return;
    }
    const int w = m_size.width(), h = m_size.height();
    const int stride = SPA_ROUND_UP_N(w * 4, 4);
    if (uint32_t(stride * h) > d.maxsize) {
        d.chunk->size = 0;
        pw_stream_queue_buffer(m_stream, buf);
        return;
    }
    auto *dst = static_cast<uchar *>(d.data);
    const auto *src = reinterpret_cast<const uchar *>(m_frame.constData());
    for (int y = 0; y < h; ++y) {
        const int sy = m_frameBottomUp ? h - 1 - y : y;
        memcpy(dst + y * stride, src + sy * m_frameStride, size_t(w) * 4);
    }
    d.chunk->offset = 0;
    d.chunk->size = uint32_t(stride * h);
    d.chunk->stride = stride;
    d.chunk->flags = SPA_CHUNK_FLAG_NONE;
    if (auto *header = static_cast<spa_meta_header *>(spa_buffer_find_meta_data(sb, SPA_META_Header, sizeof(spa_meta_header)))) {
        timespec ts {};
        clock_gettime(CLOCK_MONOTONIC, &ts);
        header->pts = int64_t(ts.tv_sec) * 1000000000 + ts.tv_nsec;
        header->flags = 0;
        header->seq = header->seq + 1;
        header->dts_offset = 0;
    }
    pw_stream_queue_buffer(m_stream, buf);
    m_haveFrame = false;
}
