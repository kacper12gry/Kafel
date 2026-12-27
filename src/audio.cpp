#include "audio.h"

#include <QHash>
#include <QJsonDocument>
#include <QFileInfo>
#include <QSocketNotifier>

#include <algorithm>
#include <cmath>
#include <cstring>

#include <pipewire/extensions/metadata.h>
#include <pipewire/pipewire.h>
#include <spa/param/audio/raw.h>
#include <spa/param/param.h>
#include <spa/param/profile.h>
#include <spa/param/props.h>
#include <spa/param/route.h>
#include <spa/pod/builder.h>
#include <spa/pod/iter.h>
#include <spa/pod/parser.h>
#include <spa/utils/json.h>

// ---------- opis stanu dla QML ----------

// PipeWire trzyma wzmocnienie liniowo, a suwaki (jak w PulseAudio) są sześcienne – bliżej tego, co słychać
double Audio::level(const QVector<float> &channels)
{
    const auto top = std::max_element(channels.begin(), channels.end());
    return top == channels.end() ? 0 : std::cbrt(double(std::max(0.f, *top)));
}

QVector<float> Audio::scaled(const QVector<float> &channels, double v, double maximum)
{
    const float gain = float(std::pow(std::clamp(v, 0.0, maximum), 3));
    QVector<float> out = channels;
    const auto top = std::max_element(channels.begin(), channels.end());
    const float old = top == channels.end() ? 0 : *top;
    for (float &c : out) c = old > 0 ? c / old * gain : gain;
    return out;
}

double Audio::balance(const QVector<float> &c)
{
    if (c.size() != 2 || std::max(c[0], c[1]) <= 0 || qFuzzyCompare(1 + c[0], 1 + c[1])) return 0;
    const double quiet = std::cbrt(double(std::max(0.f, std::min(c[0], c[1]))) / std::max(c[0], c[1]));
    return c[0] > c[1] ? quiet - 1 : 1 - quiet;
}

QVector<float> Audio::balanced(const QVector<float> &c, double b)
{
    if (c.size() != 2) return c;
    b = std::clamp(b, -1.0, 1.0);
    const float top = std::max(c[0], c[1]), quiet = top * float(std::pow(1 - std::abs(b), 3));
    return { b > 0 ? quiet : top, b < 0 ? quiet : top };
}

static bool hidden(const Audio::Strings &p)
{
    // pętle „ról” WirePlumbera (multimedia, alarmy…), mierniki poziomu i dźwięki Kafla to nie urządzenia ani programy
    const QString name = p.value(QStringLiteral("node.name"));
    return name.contains(QLatin1String("loopback.sink.role.")) || p.value(QStringLiteral("stream.monitor")) == QLatin1String("true")
        || p.value(QStringLiteral("media.name")) == QLatin1String("Peak detect") || name == QLatin1String("kafel-sounds");
}

Audio::State Audio::describe(const Graph &g)
{
    State s;
    QHash<QString, int> serials;
    for (auto it = g.nodes.begin(); it != g.nodes.end(); ++it) serials.insert(it->props.value(QStringLiteral("object.serial")), it.key());

    for (auto it = g.nodes.begin(); it != g.nodes.end(); ++it) {
        const Strings &p = it->props;
        const QString cls = p.value(QStringLiteral("media.class"));
        if (hidden(p)) continue;
        const auto first = [&](std::initializer_list<const char *> keys) {
            for (const char *k : keys) if (const QString v = p.value(QLatin1String(k)); !v.isEmpty()) return v;
            return QString(); };
        QVariantMap m { { "volume", level(it->volumes) }, { "muted", it->muted } };
        if (it->volumes.size() == 2) m.insert(QStringLiteral("balance"), balance(it->volumes));
        const bool output = cls == QLatin1String("Stream/Output/Audio");
        if (cls == QLatin1String("Stream/Input/Video")) {
            // obraz z kamery, a nie udostępniany ekran
            const bool camera = std::any_of(g.links.begin(), g.links.end(), [&](const QPair<int, int> &l) {
                return l.second == it.key() && g.nodes.value(l.first).props.value(QStringLiteral("media.role")) == QLatin1String("Camera"); });
            if (!camera) continue;
            m.insert(QStringLiteral("name"), first({ "application.name", "pipewire.access.portal.app_id", "node.description", "node.name" }));
            m.insert(QStringLiteral("icon"), first({ "application.icon-name", "pipewire.access.portal.app_id", "application.process.binary", "node.name" }).toLower());
            s.cameras << it.key();
            s.items.insert(QString::number(it.key()), m);
            continue;
        }
        if (output || cls == QLatin1String("Stream/Input/Audio")) {
            const QString name = first({ "application.name", "node.description", "node.name" }), title = p.value(QStringLiteral("media.name"));
            m.insert(QStringLiteral("name"), name);
            m.insert(QStringLiteral("detail"), title == name ? QString() : title);
            m.insert(QStringLiteral("icon"), first({ "application.icon-name", "pipewire.access.portal.app_id", "application.process.binary", "node.name" }).toLower());
            const QString target = g.targets.value(it.key());
            m.insert(QStringLiteral("target"), target.isEmpty() ? 0 : serials.value(target));
            (output ? s.streams : s.recorders) << it.key();
        } else {
            const bool sink = cls == QLatin1String("Audio/Sink");
            if (!sink && !cls.startsWith(QLatin1String("Audio/Source"))) continue;
            const QString nodeName = p.value(QStringLiteral("node.name"));
            const bool def = nodeName == (sink ? g.defaultSink : g.defaultSource);
            const Card card = g.cards.value(p.value(QStringLiteral("device.id"), QStringLiteral("-1")).toInt());
            const int device = p.value(QStringLiteral("card.profile.device"), QStringLiteral("-2")).toInt();
            QVariantList ports;
            int port = -1;
            QString label;
            for (const Route &r : card.active) if (r.output == sink && r.device == device) { port = r.index; label = r.label; }
            for (const Route &r : card.routes)
                if (r.output == sink && r.devices.contains(device) && (r.profiles.isEmpty() || r.profiles.contains(card.profile)) && (r.available || r.index == port))
                    ports << QVariantMap{ { "id", r.index }, { "label", r.label } };
            const QString full = first({ "node.description", "node.nick", "node.name" });
            const QString hardware = card.props.value(QStringLiteral("device.description"));
            m.insert(QStringLiteral("name"), label.isEmpty() ? full : label);
            m.insert(QStringLiteral("detail"), label.isEmpty() ? QString() : hardware.isEmpty() ? full : hardware);
            m.insert(QStringLiteral("isDefault"), def);
            m.insert(QStringLiteral("port"), port);
            m.insert(QStringLiteral("ports"), ports);
            if (def) (sink ? s.sink : s.source) = it.key();
            (sink ? s.sinks : s.sources) << it.key();
        }
        s.items.insert(QString::number(it.key()), m);
    }
    // stała kolejność: numery nadaje PipeWire i po każdym starcie są inne
    const auto order = [&](QVariantList &list, const char *key) {
        std::stable_sort(list.begin(), list.end(), [&](const QVariant &a, const QVariant &b) {
            const auto text = [&](const QVariant &id) { return key ? g.nodes.value(id.toInt()).props.value(QLatin1String(key)) : s.items.value(id.toString()).toMap().value(QStringLiteral("name")).toString(); };
            return QString::localeAwareCompare(text(a), text(b)) < 0; });
    };
    order(s.sinks, "node.name");                                        // nie nazwa z gniazdem – zmienia się po podłączeniu słuchawek
    order(s.sources, "node.name");
    order(s.streams, nullptr);
    order(s.recorders, nullptr);
    order(s.cameras, nullptr);
    for (auto it = g.cards.begin(); it != g.cards.end(); ++it) {
        QVariantList profiles;
        for (const Profile &p : it->profiles) if (p.available || p.index == it->profile) profiles << QVariantMap{ { "id", p.index }, { "label", p.label } };
        if (profiles.size() < 2) continue;
        s.cards << it.key();
        s.items.insert(QString::number(it.key()), QVariantMap{ { "name", it->props.value(QStringLiteral("device.description"), it->props.value(QStringLiteral("device.name"))) },
                                                               { "profile", it->profile }, { "profiles", profiles } });
    }
    return s;
}

bool Audio::rolesTangled(const Graph &g)
{
    const auto name = [&](int id) { return g.nodes.value(id).props.value(QStringLiteral("node.name")); };
    const auto role = [](const QString &n) { return n.contains(QLatin1String("loopback.sink.role.")); };
    const bool output = std::any_of(g.nodes.begin(), g.nodes.end(), [&](const Node &n) {
        const QString own = n.props.value(QStringLiteral("node.name"));
        return n.props.value(QStringLiteral("media.class")) == QLatin1String("Audio/Sink") && !role(own) && own != QLatin1String("auto_null"); });
    return output && std::any_of(g.links.begin(), g.links.end(), [&](const QPair<int, int> &l) { return role(name(l.first)) && role(name(l.second)); });
}

// ---------- połączenie z PipeWire ----------

struct Audio::Private {
    Audio *q;
    pw_loop *loop = nullptr;
    pw_context *context = nullptr;
    pw_core *core = nullptr;
    pw_registry *registry = nullptr;
    pw_metadata *metadata = nullptr;
    uint32_t metadataId = 0;
    QSocketNotifier *notifier = nullptr;
    spa_hook coreHook {}, registryHook {}, metadataHook {};
    int sync = -1, syncs = 0;

    struct Bound { Private *d; int id; pw_proxy *proxy; bool card; spa_hook hook {}; QMap<uint32_t, uint32_t> flags {}; };
    QMap<int, Bound *> bound;

    static const pw_core_events coreEvents;
    static const pw_registry_events registryEvents;
    static const pw_node_events nodeEvents;
    static const pw_device_events deviceEvents;
    static const pw_metadata_events metadataEvents;

    explicit Private(Audio *a) : q(a) {}
    ~Private() { disconnect(); }

    bool connect()
    {
        // bez serwera nie ma po co tworzyć kontekstu – przy każdej próbie pisałby błąd do logu
        QString dir = qEnvironmentVariable("PIPEWIRE_RUNTIME_DIR");
        if (dir.isEmpty()) dir = qEnvironmentVariable("XDG_RUNTIME_DIR");
        if (qEnvironmentVariableIsEmpty("PIPEWIRE_REMOTE") && !QFileInfo::exists(dir + QStringLiteral("/pipewire-0"))) return false;
        pw_init(nullptr, nullptr);
        loop = pw_loop_new(nullptr);
        context = loop ? pw_context_new(loop, nullptr, 0) : nullptr;
        core = context ? pw_context_connect(context, nullptr, 0) : nullptr;
        if (!core) { disconnect(); return false; }
        std::memset(&coreHook, 0, sizeof coreHook);
        std::memset(&registryHook, 0, sizeof registryHook);
        pw_core_add_listener(core, &coreHook, &coreEvents, this);
        registry = pw_core_get_registry(core, PW_VERSION_REGISTRY, 0);
        pw_registry_add_listener(registry, &registryHook, &registryEvents, this);
        syncs = 0;
        sync = pw_core_sync(core, PW_ID_CORE, 0);
        notifier = new QSocketNotifier(pw_loop_get_fd(loop), QSocketNotifier::Read);
        QObject::connect(notifier, &QSocketNotifier::activated, q, [this] { iterate(); });
        iterate();
        return true;
    }

    void disconnect()
    {
        delete notifier; notifier = nullptr;
        for (Bound *b : std::as_const(bound)) { spa_hook_remove(&b->hook); pw_proxy_destroy(b->proxy); delete b; }
        bound.clear();
        dropMetadata();
        if (registry) { spa_hook_remove(&registryHook); pw_proxy_destroy(reinterpret_cast<pw_proxy *>(registry)); registry = nullptr; }
        if (core) { spa_hook_remove(&coreHook); pw_core_disconnect(core); core = nullptr; }
        if (context) { pw_context_destroy(context); context = nullptr; }
        if (loop) { pw_loop_destroy(loop); loop = nullptr; }
    }

    void dropMetadata()
    {
        if (!metadata) return;
        spa_hook_remove(&metadataHook);
        pw_proxy_destroy(reinterpret_cast<pw_proxy *>(metadata));
        metadata = nullptr;
    }

    // także po własnych wywołaniach: pętla nie budzi się od nich sama
    void iterate()
    {
        if (!loop) return;
        pw_loop_enter(loop);
        for (int i = 0; i < 64 && pw_loop_iterate(loop, 0) > 0; ++i) {}
        pw_loop_leave(loop);
    }

    void touch() { if (!q->m_timer.isActive()) q->m_timer.start(); }

    static Strings strings(const spa_dict *dict)
    {
        Strings out;
        const spa_dict_item *item;
        if (dict) spa_dict_for_each(item, dict) out.insert(QString::fromUtf8(item->key), QString::fromUtf8(item->value));
        return out;
    }

    void added(uint32_t id, const char *type, const spa_dict *props)
    {
        const char *cls = props ? spa_dict_lookup(props, PW_KEY_MEDIA_CLASS) : nullptr;
        if (!strcmp(type, PW_TYPE_INTERFACE_Metadata)) {
            const char *name = props ? spa_dict_lookup(props, PW_KEY_METADATA_NAME) : nullptr;
            if (!name || strcmp(name, "default")) return;
            dropMetadata();
            metadata = static_cast<pw_metadata *>(pw_registry_bind(registry, id, type, PW_VERSION_METADATA, 0));
            if (!metadata) return;
            metadataId = id;
            std::memset(&metadataHook, 0, sizeof metadataHook);
            pw_metadata_add_listener(metadata, &metadataHook, &metadataEvents, this);
            return;
        }
        if (!strcmp(type, PW_TYPE_INTERFACE_Link)) {
            const char *from = props ? spa_dict_lookup(props, PW_KEY_LINK_OUTPUT_NODE) : nullptr, *to = props ? spa_dict_lookup(props, PW_KEY_LINK_INPUT_NODE) : nullptr;
            if (!from || !to) return;
            q->m_graph.links.insert(int(id), { atoi(from), atoi(to) });
            touch();
            return;
        }
        const bool node = !strcmp(type, PW_TYPE_INTERFACE_Node), card = !strcmp(type, PW_TYPE_INTERFACE_Device);
        if (!cls || !((node && ((strstr(cls, "Audio") && !strstr(cls, "Midi")) || !strcmp(cls, "Video/Source") || !strcmp(cls, "Stream/Input/Video"))) || (card && !strcmp(cls, "Audio/Device")))) return;
        auto *proxy = static_cast<pw_proxy *>(pw_registry_bind(registry, id, type, node ? PW_VERSION_NODE : PW_VERSION_DEVICE, 0));
        if (!proxy) return;
        auto *b = new Bound { this, int(id), proxy, card };
        bound.insert(int(id), b);
        if (node) {
            q->m_graph.nodes[int(id)].props = strings(props);
            pw_node_add_listener(reinterpret_cast<pw_node *>(proxy), &b->hook, &nodeEvents, b);
        } else {
            q->m_graph.cards[int(id)].props = strings(props);
            pw_device_add_listener(reinterpret_cast<pw_device *>(proxy), &b->hook, &deviceEvents, b);
        }
        touch();
    }

    // Obiekt ogłasza, które parametry się zmieniły (przełącza flagę SERIAL) – czytamy je wtedy. Subskrypcja gubi te,
    // których świeżo dodana karta jeszcze nie opublikowała.
    static void readParams(Bound *b, const spa_param_info *params, uint32_t count)
    {
        for (uint32_t i = 0; i < count; ++i) {
            const uint32_t id = params[i].id, flags = params[i].flags;
            const bool wanted = b->card ? id == SPA_PARAM_EnumProfile || id == SPA_PARAM_Profile || id == SPA_PARAM_EnumRoute || id == SPA_PARAM_Route : id == SPA_PARAM_Props;
            if (!wanted || b->flags.value(id, ~flags) == flags) continue;
            b->flags.insert(id, flags);
            if (!(flags & SPA_PARAM_INFO_READ)) continue;
            if (b->card) pw_device_enum_params(reinterpret_cast<pw_device *>(b->proxy), 0, id, 0, UINT32_MAX, nullptr);
            else pw_node_enum_params(reinterpret_cast<pw_node *>(b->proxy), 0, id, 0, UINT32_MAX, nullptr);
        }
    }

    void removed(uint32_t id)
    {
        if (metadata && id == metadataId) { dropMetadata(); q->m_graph.defaultSink.clear(); q->m_graph.defaultSource.clear(); q->m_graph.targets.clear(); }
        if (Bound *b = bound.take(int(id))) {
            spa_hook_remove(&b->hook);
            pw_proxy_destroy(b->proxy);
            delete b;
        }
        q->m_graph.nodes.remove(int(id));
        q->m_graph.cards.remove(int(id));
        q->m_graph.targets.remove(int(id));
        q->m_graph.links.remove(int(id));
        touch();
    }

    void nodeParam(int id, const spa_pod *param)
    {
        Node &n = q->m_graph.nodes[id];
        const spa_pod_prop *prop;
        const auto *obj = reinterpret_cast<const spa_pod_object *>(param);
        if (!param || !spa_pod_is_object(param)) return;
        SPA_POD_OBJECT_FOREACH(obj, prop) {
            if (prop->key == SPA_PROP_mute) { bool on; if (spa_pod_get_bool(&prop->value, &on) == 0) n.muted = on; }
            else if (prop->key == SPA_PROP_channelVolumes) {
                float v[SPA_AUDIO_MAX_CHANNELS];
                const uint32_t count = spa_pod_copy_array(&prop->value, SPA_TYPE_Float, v, SPA_AUDIO_MAX_CHANNELS);
                n.volumes = QVector<float>(v, v + count);
            }
        }
        touch();
    }

    static QVector<int> integers(const spa_pod *pod)
    {
        int32_t v[64];
        const uint32_t n = pod ? spa_pod_copy_array(pod, SPA_TYPE_Int, v, 64) : 0;
        return QVector<int>(v, v + n);
    }

    // index: numer wpisu w tym odczycie – zero zaczyna listę od nowa
    void cardParam(int id, uint32_t what, uint32_t position, const spa_pod *param)
    {
        Card &c = q->m_graph.cards[id];
        int32_t index = 0, device = -1;
        uint32_t direction = SPA_DIRECTION_OUTPUT, availability = SPA_PARAM_AVAILABILITY_unknown;
        const char *name = "", *description = nullptr;
        if (!param) return;
        if (what == SPA_PARAM_EnumProfile || what == SPA_PARAM_Profile) {
            if (spa_pod_parse_object(param, SPA_TYPE_OBJECT_ParamProfile, nullptr, SPA_PARAM_PROFILE_index, SPA_POD_Int(&index), SPA_PARAM_PROFILE_name, SPA_POD_OPT_String(&name),
                                     SPA_PARAM_PROFILE_description, SPA_POD_OPT_String(&description), SPA_PARAM_PROFILE_available, SPA_POD_OPT_Id(&availability)) < 0) return;
            if (what == SPA_PARAM_Profile) c.profile = index;
            else {
                if (position == 0) c.profiles.clear();
                c.profiles << Profile { index, QString::fromUtf8(description ? description : name), availability != SPA_PARAM_AVAILABILITY_no };
            }
        } else if (what == SPA_PARAM_EnumRoute || what == SPA_PARAM_Route) {
            const spa_pod *devices = nullptr, *profiles = nullptr;
            if (spa_pod_parse_object(param, SPA_TYPE_OBJECT_ParamRoute, nullptr, SPA_PARAM_ROUTE_index, SPA_POD_Int(&index), SPA_PARAM_ROUTE_direction, SPA_POD_OPT_Id(&direction),
                                     SPA_PARAM_ROUTE_device, SPA_POD_OPT_Int(&device), SPA_PARAM_ROUTE_name, SPA_POD_OPT_String(&name), SPA_PARAM_ROUTE_description, SPA_POD_OPT_String(&description),
                                     SPA_PARAM_ROUTE_available, SPA_POD_OPT_Id(&availability), SPA_PARAM_ROUTE_devices, SPA_POD_OPT_Pod(&devices), SPA_PARAM_ROUTE_profiles, SPA_POD_OPT_Pod(&profiles)) < 0) return;
            QVector<Route> &list = what == SPA_PARAM_Route ? c.active : c.routes;
            if (position == 0) list.clear();
            list << Route { index, device, direction == SPA_DIRECTION_OUTPUT, availability != SPA_PARAM_AVAILABILITY_no, QString::fromUtf8(description ? description : name), integers(devices), integers(profiles) };
        }
        touch();
    }

    void metadataValue(uint32_t subject, const char *key, const char *value)
    {
        Graph &g = q->m_graph;
        const auto name = [&] { return value ? QJsonDocument::fromJson(value).object().value(QLatin1String("name")).toString() : QString(); };
        if (!key) { if (subject) g.targets.remove(int(subject)); }              // wszystkie wpisy obiektu usunięte
        else if (!strcmp(key, "default.audio.sink")) g.defaultSink = name();
        else if (!strcmp(key, "default.audio.source")) g.defaultSource = name();
        else if (!strcmp(key, "target.object")) { if (value && strcmp(value, "-1")) g.targets.insert(int(subject), QString::fromUtf8(value)); else g.targets.remove(int(subject)); }
        else return;
        touch();
    }

    void set(uint32_t subject, const char *key, const char *type, const QByteArray &value)
    {
        if (metadata) pw_metadata_set_property(metadata, subject, key, value.isNull() ? nullptr : type, value.isNull() ? nullptr : value.constData());
        iterate();
    }
};

const pw_core_events Audio::Private::coreEvents = [] {
    pw_core_events e {};
    e.version = PW_VERSION_CORE_EVENTS;
    e.done = [](void *data, uint32_t id, int seq) {
        auto *d = static_cast<Private *>(data);
        if (id != PW_ID_CORE || seq != d->sync) return;
        // pierwsza runda: lista obiektów, druga: ich parametry
        if (++d->syncs < 2) { d->sync = pw_core_sync(d->core, PW_ID_CORE, 0); return; }
        d->q->m_known = true;
        d->touch();
    };
    e.error = [](void *data, uint32_t id, int, int res, const char *message) {
        auto *d = static_cast<Private *>(data);
        if (id != PW_ID_CORE || res != -EPIPE) return;                          // np. obiekt zniknął, zanim doszło polecenie
        qInfo("kafel: dźwięk: PipeWire rozłączony (%s)", message);
        d->q->m_retry.start(0);
    };
    return e;
}();

const pw_registry_events Audio::Private::registryEvents = [] {
    pw_registry_events e {};
    e.version = PW_VERSION_REGISTRY_EVENTS;
    e.global = [](void *data, uint32_t id, uint32_t, const char *type, uint32_t, const spa_dict *props) { static_cast<Private *>(data)->added(id, type, props); };
    e.global_remove = [](void *data, uint32_t id) { static_cast<Private *>(data)->removed(id); };
    return e;
}();

const pw_node_events Audio::Private::nodeEvents = [] {
    pw_node_events e {};
    e.version = PW_VERSION_NODE_EVENTS;
    e.info = [](void *data, const pw_node_info *info) {
        auto *b = static_cast<Bound *>(data);
        if (info->change_mask & PW_NODE_CHANGE_MASK_PARAMS) readParams(b, info->params, info->n_params);
        if (!(info->change_mask & PW_NODE_CHANGE_MASK_PROPS)) return;
        b->d->q->m_graph.nodes[b->id].props = strings(info->props);
        b->d->touch();
    };
    e.param = [](void *data, int, uint32_t id, uint32_t, uint32_t, const spa_pod *param) {
        auto *b = static_cast<Bound *>(data);
        if (id == SPA_PARAM_Props) b->d->nodeParam(b->id, param);
    };
    return e;
}();

const pw_device_events Audio::Private::deviceEvents = [] {
    pw_device_events e {};
    e.version = PW_VERSION_DEVICE_EVENTS;
    e.info = [](void *data, const pw_device_info *info) {
        auto *b = static_cast<Bound *>(data);
        if (info->change_mask & PW_DEVICE_CHANGE_MASK_PARAMS) readParams(b, info->params, info->n_params);
        if (!(info->change_mask & PW_DEVICE_CHANGE_MASK_PROPS)) return;
        b->d->q->m_graph.cards[b->id].props = strings(info->props);
        b->d->touch();
    };
    e.param = [](void *data, int, uint32_t id, uint32_t index, uint32_t, const spa_pod *param) {
        auto *b = static_cast<Bound *>(data);
        b->d->cardParam(b->id, id, index, param);
    };
    return e;
}();

const pw_metadata_events Audio::Private::metadataEvents = [] {
    pw_metadata_events e {};
    e.version = PW_VERSION_METADATA_EVENTS;
    e.property = [](void *data, uint32_t subject, const char *key, const char *, const char *value) { static_cast<Private *>(data)->metadataValue(subject, key, value); return 0; };
    return e;
}();

Audio::Audio(QObject *parent) : QObject(parent), d(new Private(this))
{
    m_timer.setSingleShot(true);
    m_timer.setInterval(15);                // seria zdarzeń = jedno odświeżenie
    connect(&m_timer, &QTimer::timeout, this, &Audio::publish);
    m_tangled.setSingleShot(true);
    connect(&m_tangled, &QTimer::timeout, this, [this] {
        m_repaired.start();
        emit repairWanted();
        m_tangled.start(60000);             // nie pomogło – ponów, ale nie w kółko
    });
    m_retry.setSingleShot(true);
    // PipeWire padł albo jeszcze nie wstał: próbujemy co kilka sekund
    connect(&m_retry, &QTimer::timeout, this, [this] {
        d->disconnect();
        m_graph = {};
        m_connected = d->connect();
        if (!m_connected) { m_known = true; m_retry.start(3000); }
        publish();
    });
}

Audio::~Audio() = default;

void Audio::start()
{
    if (m_started) return;
    m_started = true;
    m_retry.start(0);
}

void Audio::publish()
{
    m_timer.stop();
    // chwilowe splątanie w trakcie przełączania urządzeń WirePlumber rozwiązuje sam; naprawa najwyżej raz na minutę
    if (!rolesTangled(m_graph)) m_tangled.stop();
    else if (!m_tangled.isActive()) m_tangled.start(m_repaired.isValid() ? int(std::max<qint64>(2500, 60000 - m_repaired.elapsed())) : 2500);
    State s = describe(m_graph);
    const bool lists = s.sinks != m_state.sinks || s.sources != m_state.sources || s.streams != m_state.streams || s.recorders != m_state.recorders || s.cards != m_state.cards || s.cameras != m_state.cameras;
    m_state = std::move(s);
    emit changed();                         // najpierw dane, potem wiersze, które z nich korzystają
    if (lists) emit listsChanged();
}

// ---------- polecenia ----------

void Audio::apply(int id)
{
    const Node node = m_graph.nodes.value(id);
    Private::Bound *b = d->bound.value(id);
    if (!b) return;
    uint8_t buffer[2048];
    spa_pod_builder pod = SPA_POD_BUILDER_INIT(buffer, sizeof buffer);
    const auto props = [&](uint32_t what) {
        spa_pod_frame f;
        spa_pod_builder_push_object(&pod, &f, SPA_TYPE_OBJECT_Props, what);
        spa_pod_builder_add(&pod, SPA_PROP_mute, SPA_POD_Bool(node.muted), 0);
        if (!node.volumes.isEmpty())
            spa_pod_builder_add(&pod, SPA_PROP_channelVolumes, SPA_POD_Array(sizeof(float), SPA_TYPE_Float, uint32_t(node.volumes.size()), node.volumes.constData()), 0);
        return static_cast<spa_pod *>(spa_pod_builder_pop(&pod, &f));
    };
    // karta dźwiękowa: głośność należy do portu (głośniki i słuchawki mają osobne) i tak ją zapamiętuje WirePlumber
    const int cardId = node.props.value(QStringLiteral("device.id"), QStringLiteral("-1")).toInt(), device = node.props.value(QStringLiteral("card.profile.device"), QStringLiteral("-2")).toInt();
    const bool output = node.props.value(QStringLiteral("media.class")) == QLatin1String("Audio/Sink");
    if (Private::Bound *card = d->bound.value(cardId); card && card->card)
        for (const Route &r : m_graph.cards.value(cardId).active)
            if (r.device == device && r.output == output) {
                spa_pod_frame f;
                spa_pod_builder_push_object(&pod, &f, SPA_TYPE_OBJECT_ParamRoute, SPA_PARAM_Route);
                spa_pod_builder_add(&pod, SPA_PARAM_ROUTE_index, SPA_POD_Int(r.index), SPA_PARAM_ROUTE_device, SPA_POD_Int(device), 0);
                spa_pod_builder_prop(&pod, SPA_PARAM_ROUTE_props, 0);
                props(SPA_PARAM_Route);
                spa_pod_builder_add(&pod, SPA_PARAM_ROUTE_save, SPA_POD_Bool(true), 0);
                pw_device_set_param(reinterpret_cast<pw_device *>(card->proxy), SPA_PARAM_Route, 0, static_cast<spa_pod *>(spa_pod_builder_pop(&pod, &f)));
                d->iterate();
                return;
            }
    pw_node_set_param(reinterpret_cast<pw_node *>(b->proxy), SPA_PARAM_Props, 0, props(SPA_PARAM_Props));
    d->iterate();
}

void Audio::setVolume(int id, double v)
{
    if (!m_graph.nodes.contains(id)) return;
    Node &n = m_graph.nodes[id];
    if (n.volumes.isEmpty()) return;
    if (level(n.volumes) > 0) m_balance.insert(id, balance(n.volumes));
    const bool silent = level(n.volumes) <= 0;
    n.volumes = scaled(n.volumes, v, m_maximum);
    if (silent) n.volumes = balanced(n.volumes, m_balance.value(id));
    if (v > 0) n.muted = false;
    apply(id);
    publish();                              // od razu, bez czekania na potwierdzenie
}

void Audio::setBalance(int id, double b)
{
    if (!m_graph.nodes.contains(id)) return;
    Node &n = m_graph.nodes[id];
    if (n.volumes.size() != 2) return;
    m_balance.insert(id, b);
    n.volumes = balanced(n.volumes, b);
    apply(id);
    publish();
}

void Audio::setBoost(bool on)
{
    const double maximum = on ? 1.5 : 1;
    if (maximum == m_maximum) return;
    m_maximum = maximum;
    if (!on && volume() > 1) {
        const bool silent = muted();
        setVolume(sink(), 1);
        if (silent) setMuted(sink(), true);
    }
    emit changed();
}

void Audio::setMuted(int id, bool on)
{
    if (!m_graph.nodes.contains(id)) return;
    m_graph.nodes[id].muted = on;
    apply(id);
    publish();
}

void Audio::setDefault(int id)
{
    if (!m_graph.nodes.contains(id)) return;
    const Node &n = m_graph.nodes[id];
    const QString name = n.props.value(QStringLiteral("node.name"));
    const bool sink = n.props.value(QStringLiteral("media.class")) == QLatin1String("Audio/Sink");
    (sink ? m_graph.defaultSink : m_graph.defaultSource) = name;
    d->set(PW_ID_CORE, sink ? "default.configured.audio.sink" : "default.configured.audio.source", "Spa:String:JSON",
           QJsonDocument(QJsonObject{ { QStringLiteral("name"), name } }).toJson(QJsonDocument::Compact));
    publish();
}

void Audio::setPort(int id, int port)
{
    const Node node = m_graph.nodes.value(id);
    Private::Bound *card = d->bound.value(node.props.value(QStringLiteral("device.id"), QStringLiteral("-1")).toInt());
    if (!card || !card->card) return;
    uint8_t buffer[512];
    spa_pod_builder pod = SPA_POD_BUILDER_INIT(buffer, sizeof buffer);
    pw_device_set_param(reinterpret_cast<pw_device *>(card->proxy), SPA_PARAM_Route, 0, static_cast<spa_pod *>(spa_pod_builder_add_object(&pod, SPA_TYPE_OBJECT_ParamRoute, SPA_PARAM_Route,
        SPA_PARAM_ROUTE_index, SPA_POD_Int(port), SPA_PARAM_ROUTE_device, SPA_POD_Int(node.props.value(QStringLiteral("card.profile.device")).toInt()), SPA_PARAM_ROUTE_save, SPA_POD_Bool(true))));
    d->iterate();
}

void Audio::setProfile(int id, int profile)
{
    Private::Bound *card = d->bound.value(id);
    if (!card || !card->card) return;
    uint8_t buffer[512];
    spa_pod_builder pod = SPA_POD_BUILDER_INIT(buffer, sizeof buffer);
    pw_device_set_param(reinterpret_cast<pw_device *>(card->proxy), SPA_PARAM_Profile, 0, static_cast<spa_pod *>(spa_pod_builder_add_object(&pod, SPA_TYPE_OBJECT_ParamProfile, SPA_PARAM_Profile,
        SPA_PARAM_PROFILE_index, SPA_POD_Int(profile), SPA_PARAM_PROFILE_save, SPA_POD_Bool(true))));
    d->iterate();
}

void Audio::setTarget(int stream, int id)
{
    if (!m_graph.nodes.contains(stream)) return;
    const QByteArray serial = id ? m_graph.nodes.value(id).props.value(QStringLiteral("object.serial")).toLatin1() : QByteArray("-1");
    if (serial.isEmpty()) return;
    if (id) m_graph.targets.insert(stream, QString::fromLatin1(serial)); else m_graph.targets.remove(stream);
    d->set(uint32_t(stream), "target.node", "Spa:Id", id ? QByteArray::number(id) : QByteArray("-1"));
    d->set(uint32_t(stream), "target.object", "Spa:Id", serial);
    publish();
}
