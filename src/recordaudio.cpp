#include "recordaudio.h"
#include "translator.h"

#include <QtEndian>

#include <algorithm>
#include <cmath>

#include <pipewire/pipewire.h>
#include <spa/param/audio/format-utils.h>

void RecordAudio::Ring::push(const float *samples, int frames)
{
    if (m_read > 0) { m_data.erase(m_data.begin(), m_data.begin() + qsizetype(m_read)); m_read = 0; }
    m_data.insert(m_data.end(), samples, samples + size_t(frames) * Channels);
    if (buffered() > Rate) m_data.erase(m_data.begin(), m_data.end() - qsizetype(Rate) * Channels);      // nikt nie czyta
}

void RecordAudio::Ring::mix(float *out, int frames)
{
    if (!m_primed && buffered() < Prime) return;
    m_primed = true;
    if (buffered() > frames + Limit) m_read = m_data.size() - size_t(frames + Prime) * Channels;
    const int n = std::min(frames, buffered());
    for (int i = 0; i < n * Channels; ++i) out[i] += m_data[m_read + size_t(i)];
    m_read += size_t(n) * Channels;
    if (n < frames) m_primed = false;               // zabrakło: znów najpierw zapas, inaczej trzask co cykl
}

QByteArray RecordAudio::toS16(const std::vector<float> &samples)
{
    QByteArray out(qsizetype(samples.size()) * 2, Qt::Uninitialized);
    for (size_t i = 0; i < samples.size(); ++i) {
        const float v = std::isfinite(samples[i]) ? std::clamp(samples[i], -1.f, 1.f) : 0.f;
        qToLittleEndian(qint16(std::lround(v * 32767.f)), out.data() + i * 2);
    }
    return out;
}

struct RecordAudio::Private {
    struct Source {
        Private *d = nullptr;
        pw_stream *stream = nullptr;
        Ring ring;
    };
    pw_thread_loop *loop = nullptr;
    Source sources[2];

    static void process(void *data)
    {
        auto *s = static_cast<Source *>(data);
        pw_buffer *b = pw_stream_dequeue_buffer(s->stream);
        if (!b) return;
        const spa_data &in = b->buffer->datas[0];
        if (in.data && in.chunk && in.chunk->offset <= in.maxsize) {
            const uint32_t size = std::min(in.chunk->size, in.maxsize - in.chunk->offset);
            s->ring.push(reinterpret_cast<const float *>(static_cast<const char *>(in.data) + in.chunk->offset), int(size / (sizeof(float) * Channels)));
        }
        pw_stream_queue_buffer(s->stream, b);
    }
    bool open(Source &s, bool monitor)
    {
        static const pw_stream_events events = [] {
            pw_stream_events e {};
            e.version = PW_VERSION_STREAM_EVENTS;
            e.process = &Private::process;
            return e;
        }();
        const QByteArray name = tl("Nagrywanie ekranu").toUtf8();
        pw_properties *props = pw_properties_new(PW_KEY_MEDIA_TYPE, "Audio", PW_KEY_MEDIA_CATEGORY, "Capture", PW_KEY_MEDIA_ROLE, "Production",
                                                 PW_KEY_APP_NAME, "Kafel", PW_KEY_NODE_NAME, monitor ? "kafel-nagranie-komputer" : "kafel-nagranie-mikrofon",
                                                 PW_KEY_NODE_DESCRIPTION, name.constData(), "state.restore-props", "false", nullptr);
        if (monitor) pw_properties_set(props, PW_KEY_STREAM_CAPTURE_SINK, "true");
        s.d = this;
        s.stream = pw_stream_new_simple(pw_thread_loop_get_loop(loop), name.constData(), props, &events, &s);
        if (!s.stream) return false;
        uint8_t buffer[1024];
        spa_pod_builder b;
        spa_pod_builder_init(&b, buffer, sizeof buffer);
        spa_audio_info_raw info {};
        info.format = SPA_AUDIO_FORMAT_F32;
        info.rate = Rate;
        info.channels = Channels;
        info.position[0] = SPA_AUDIO_CHANNEL_FL;
        info.position[1] = SPA_AUDIO_CHANNEL_FR;
        const spa_pod *params[] = { spa_format_audio_raw_build(&b, SPA_PARAM_EnumFormat, &info) };
        // bez RT_PROCESS: process() w wątku pętli, więc read() może ją zatrzymać blokadą pętli
        return pw_stream_connect(s.stream, PW_DIRECTION_INPUT, PW_ID_ANY, pw_stream_flags(PW_STREAM_FLAG_AUTOCONNECT | PW_STREAM_FLAG_MAP_BUFFERS), params, 1) >= 0;
    }
};

RecordAudio::RecordAudio(bool system, bool microphone) : d(std::make_unique<Private>())
{
    if (!system && !microphone) return;
    pw_init(nullptr, nullptr);
    d->loop = pw_thread_loop_new("kafel-nagranie", nullptr);
    if (!d->loop) return;
    bool opened = false;
    if (system) opened |= d->open(d->sources[0], true);
    if (microphone) opened |= d->open(d->sources[1], false);
    if (opened && pw_thread_loop_start(d->loop) == 0) return;
    for (auto &s : d->sources) if (s.stream) pw_stream_destroy(s.stream);
    pw_thread_loop_destroy(d->loop);
    d->loop = nullptr;
}

RecordAudio::~RecordAudio()
{
    if (!d->loop) return;
    pw_thread_loop_stop(d->loop);
    for (auto &s : d->sources) if (s.stream) pw_stream_destroy(s.stream);
    pw_thread_loop_destroy(d->loop);
}

bool RecordAudio::ok() const { return d->loop != nullptr; }

QByteArray RecordAudio::read(int frames)
{
    std::vector<float> mixed(size_t(frames) * Channels, 0.f);
    if (d->loop) {
        pw_thread_loop_lock(d->loop);
        for (auto &s : d->sources) if (s.stream) s.ring.mix(mixed.data(), frames);
        pw_thread_loop_unlock(d->loop);
    }
    return toS16(mixed);
}

void RecordAudio::drop()
{
    if (!d->loop) return;
    pw_thread_loop_lock(d->loop);
    for (auto &s : d->sources) s.ring.clear();
    pw_thread_loop_unlock(d->loop);
}
