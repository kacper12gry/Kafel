#include "sounds.h"

#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QtEndian>

#include <atomic>
#include <cmath>
#include <cstring>

#include <pipewire/pipewire.h>
#include <spa/param/audio/format-utils.h>

static constexpr int MaxSeconds = 10;

Sounds::Clip Sounds::tone(const QString &name)
{
    struct Note { double at, hz; };
    // wznosząco – wiadomość, opadająco – ostrzeżenie, trzy nuty – skończone
    QVector<Note> notes { { 0, 659.26 }, { 0.11, 987.77 } };
    if (name.contains(QLatin1String("warning")) || name.contains(QLatin1String("error"))) notes = { { 0, 587.33 }, { 0.16, 440.0 } };
    else if (name.contains(QLatin1String("complete"))) notes = { { 0, 523.25 }, { 0.09, 659.26 }, { 0.18, 783.99 } };
    Clip clip;
    clip.samples.fill(0, int(clip.rate * (notes.last().at + 0.6)));
    for (const Note &n : notes) {
        for (int i = int(n.at * clip.rate); i < clip.samples.size(); ++i) {
            const double t = double(i) / clip.rate - n.at, w = 2 * M_PI * n.hz * t;
            const double envelope = std::min(1.0, t / 0.006) * std::exp(-t * 9);
            clip.samples[i] += float(0.28 * envelope * (std::sin(w) + 0.25 * std::sin(2 * w) + 0.08 * std::sin(3 * w)));
        }
    }
    const int fade = clip.rate / 50;                                    // bez trzasku na końcu
    for (int i = 0; i < fade; ++i) clip.samples[clip.samples.size() - 1 - i] *= float(i) / fade;
    return clip;
}

Sounds::Clip Sounds::wav(const QByteArray &data)
{
    Clip clip;
    const auto *p = reinterpret_cast<const uchar *>(data.constData());
    const qint64 size = data.size();
    if (size < 12 || std::memcmp(p, "RIFF", 4) || std::memcmp(p + 8, "WAVE", 4)) return clip;
    int format = 0, bits = 0;
    for (qint64 at = 12; at + 8 <= size;) {
        const qint64 length = std::min<qint64>(qFromLittleEndian<quint32>(p + at + 4), size - at - 8);
        const uchar *c = p + at + 8;
        if (!std::memcmp(p + at, "fmt ", 4) && length >= 16) {
            format = qFromLittleEndian<quint16>(c);
            clip.channels = qFromLittleEndian<quint16>(c + 2);
            clip.rate = int(qFromLittleEndian<quint32>(c + 4));
            bits = qFromLittleEndian<quint16>(c + 14);
            if (format == 0xfffe && length >= 26) format = qFromLittleEndian<quint16>(c + 24);      // WAVE_FORMAT_EXTENSIBLE
        } else if (!std::memcmp(p + at, "data", 4)) {
            const bool pcm = format == 1 && (bits == 8 || bits == 16 || bits == 24 || bits == 32), real = format == 3 && bits == 32;
            if ((!pcm && !real) || clip.channels < 1 || clip.channels > 2 || clip.rate < 8000 || clip.rate > 192000) return {};
            const int bytes = bits / 8;
            const qint64 frames = std::min<qint64>(length / (bytes * clip.channels), qint64(clip.rate) * MaxSeconds);
            clip.samples.resize(int(frames * clip.channels));
            for (int i = 0; i < clip.samples.size(); ++i) {
                const uchar *s = c + qint64(i) * bytes;
                float v = 0;
                if (real) { v = qFromLittleEndian<float>(s); if (!std::isfinite(v)) v = 0; }
                else if (bits == 8) v = (int(*s) - 128) / 128.f;
                else if (bits == 16) v = qFromLittleEndian<qint16>(s) / 32768.f;
                else if (bits == 24) v = float(qint32(quint32(s[0]) << 8 | quint32(s[1]) << 16 | quint32(s[2]) << 24)) / 2147483648.f;
                else v = float(qFromLittleEndian<qint32>(s)) / 2147483648.f;
                clip.samples[i] = std::clamp(v, -1.f, 1.f);
            }
            return clip;
        }
        at += 8 + length + (length & 1);
    }
    return {};
}

struct Sounds::Private {
    Sounds *q;
    Clip clip;
    qint64 position = 0;                                                // tylko wątek PipeWire
    pw_thread_loop *loop = nullptr;
    pw_stream *stream = nullptr;
    static const pw_stream_events events;

    void process()
    {
        pw_buffer *b = pw_stream_dequeue_buffer(stream);
        if (!b) return;
        spa_data &out = b->buffer->datas[0];
        const qint64 stride = qint64(sizeof(float)) * clip.channels;
        qint64 frames = out.data ? out.maxsize / stride : 0;
        if (b->requested) frames = std::min<qint64>(frames, qint64(b->requested));
        frames = std::min(frames, clip.samples.size() / clip.channels - position);
        if (frames > 0) std::memcpy(out.data, clip.samples.constData() + position * clip.channels, size_t(frames * stride));
        out.chunk->offset = 0;
        out.chunk->stride = int(stride);
        out.chunk->size = uint32_t(std::max<qint64>(0, frames) * stride);
        position += std::max<qint64>(0, frames);
        pw_stream_queue_buffer(stream, b);
        if (frames <= 0) pw_stream_flush(stream, true);
    }
    void finish() { QMetaObject::invokeMethod(q, [s = q] { s->stop(); }, Qt::QueuedConnection); }
};

const pw_stream_events Sounds::Private::events = [] {
    pw_stream_events e {};
    e.version = PW_VERSION_STREAM_EVENTS;
    e.process = [](void *data) { static_cast<Private *>(data)->process(); };
    e.drained = [](void *data) { static_cast<Private *>(data)->finish(); };
    e.state_changed = [](void *data, pw_stream_state, pw_stream_state now, const char *) { if (now == PW_STREAM_STATE_ERROR) static_cast<Private *>(data)->finish(); };
    return e;
}();

Sounds::Sounds(QObject *parent) : QObject(parent)
{
    m_guard.setSingleShot(true);
    connect(&m_guard, &QTimer::timeout, this, &Sounds::stop);           // brak karty: strumień czekałby bez końca
}

Sounds::~Sounds() { stop(); }

void Sounds::stop()
{
    m_guard.stop();
    if (m_player.state() != QProcess::NotRunning) { m_player.kill(); m_player.waitForFinished(200); }
    if (!d) return;
    pw_thread_loop_stop(d->loop);
    if (d->stream) pw_stream_destroy(d->stream);
    pw_thread_loop_destroy(d->loop);
    d.reset();
}

bool Sounds::start(Clip clip)
{
    if (clip.samples.isEmpty()) return false;
    const float gain = float(std::pow(m_volume, 3));                    // sześciennie, jak suwaki głośności
    for (float &s : clip.samples) s *= gain;
    pw_init(nullptr, nullptr);
    pw_thread_loop *loop = pw_thread_loop_new("kafel-dzwieki", nullptr);
    if (!loop) return true;
    d = std::make_unique<Private>();
    d->q = this;
    d->clip = std::move(clip);
    d->loop = loop;
    d->stream = pw_stream_new_simple(pw_thread_loop_get_loop(loop), "kafel-sounds",
        pw_properties_new(PW_KEY_MEDIA_TYPE, "Audio", PW_KEY_MEDIA_CATEGORY, "Playback", PW_KEY_MEDIA_ROLE, "Notification", PW_KEY_APP_NAME, "Kafel",
                          PW_KEY_NODE_NAME, "kafel-sounds", "state.restore-props", "false", nullptr), &Private::events, d.get());
    if (!d->stream) { stop(); return true; }
    uint8_t buffer[1024];
    spa_pod_builder b;
    spa_pod_builder_init(&b, buffer, sizeof buffer);
    spa_audio_info_raw info {};
    info.format = SPA_AUDIO_FORMAT_F32;
    info.rate = uint32_t(d->clip.rate);
    info.channels = uint32_t(d->clip.channels);
    info.position[0] = d->clip.channels == 1 ? SPA_AUDIO_CHANNEL_MONO : SPA_AUDIO_CHANNEL_FL;
    info.position[1] = SPA_AUDIO_CHANNEL_FR;
    const spa_pod *params[] = { spa_format_audio_raw_build(&b, SPA_PARAM_EnumFormat, &info) };
    if (pw_stream_connect(d->stream, PW_DIRECTION_OUTPUT, PW_ID_ANY, pw_stream_flags(PW_STREAM_FLAG_AUTOCONNECT | PW_STREAM_FLAG_MAP_BUFFERS | PW_STREAM_FLAG_RT_PROCESS), params, 1) < 0
        || pw_thread_loop_start(loop) < 0) { stop(); return true; }
    m_guard.start(int(d->clip.samples.size() / d->clip.channels * 1000LL / d->clip.rate) + 2000);
    return true;
}

void Sounds::play(const QString &name, const QString &file)
{
    if (d || m_player.state() != QProcess::NotRunning || m_volume <= 0) return;      // seria powiadomień gra raz
    const QFileInfo info(file);
    if (info.isAbsolute() && info.isFile() && info.size() < 20 * 1024 * 1024) {      // isFile: nie kolejki FIFO ani urządzenia
        QFile f(file);
        if (f.open(QIODevice::ReadOnly) && f.peek(4) == "RIFF" && start(wav(f.readAll()))) return;
        if (const QString player = QStandardPaths::findExecutable(QStringLiteral("pw-play")); !player.isEmpty()) {
            m_player.start(player, { QStringLiteral("--media-role=Notification"), QStringLiteral("--volume=%1").arg(std::pow(m_volume, 3), 0, 'f', 3),
                                     QStringLiteral("-P"), QStringLiteral("{ \"node.name\": \"kafel-sounds\" }"), info.absoluteFilePath() });
            m_guard.start(MaxSeconds * 1000);
            return;
        }
    }
    start(tone(name));
}
