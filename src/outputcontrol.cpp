#include "outputcontrol.h"

#include <QDBusConnection>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMetaObject>
#include <QtMath>

#ifdef KAFEL_HAVE_WLOUTPUT
#include <QtGui/qguiapplication_platform.h>
#include <poll.h>
#include <wayland-client.h>
extern "C" {
#include "wlr-output-management-unstable-v1-client-protocol.h"
}
#endif

OutputControl::OutputControl(QObject *parent) : QObject(parent)
{
    m_revertTimer.setSingleShot(true);
    m_revertTimer.setInterval(20000);
    connect(&m_revertTimer, &QTimer::timeout, this, &OutputControl::onRevertTimeout);
}

OutputControl::~OutputControl()
{
#ifdef KAFEL_HAVE_WLOUTPUT
    m_run = false;
    if (m_thread.joinable()) m_thread.join();
#endif
}

#ifndef KAFEL_HAVE_WLOUTPUT
bool OutputControl::start() { return false; }
QString OutputControl::describe() const { return QStringLiteral("[]"); }
bool OutputControl::applyMode(const QString &, int, int, double, bool, bool) { return false; }
bool OutputControl::SetMode(const QString &, int, int, double, bool) { return false; }
void OutputControl::Confirm() {}
void OutputControl::Revert() {}
void OutputControl::finishPending(bool) {}
void OutputControl::onRevertTimeout() {}
void OutputControl::applySaved() {}
#else

namespace {
using HeadInfo = OutputControl::HeadInfo;
using ModeInfo = OutputControl::ModeInfo;

// --- tryb ---
void modeSize(void *d, zwlr_output_mode_v1 *, int32_t w, int32_t h) { auto *m = static_cast<ModeInfo *>(d); m->w = w; m->h = h; }
void modeRefresh(void *d, zwlr_output_mode_v1 *, int32_t r) { static_cast<ModeInfo *>(d)->refresh = r; }
void modePreferred(void *d, zwlr_output_mode_v1 *) { static_cast<ModeInfo *>(d)->preferred = true; }
void modeFinished(void *, zwlr_output_mode_v1 *) {}
const zwlr_output_mode_v1_listener modeListener { modeSize, modeRefresh, modePreferred, modeFinished };

// --- wyjście ---
void headName(void *d, zwlr_output_head_v1 *, const char *n) { static_cast<HeadInfo *>(d)->name = QString::fromUtf8(n); }
void headDesc(void *d, zwlr_output_head_v1 *, const char *n) { static_cast<HeadInfo *>(d)->description = QString::fromUtf8(n); }
void headPhys(void *, zwlr_output_head_v1 *, int32_t, int32_t) {}
void headMode(void *d, zwlr_output_head_v1 *, zwlr_output_mode_v1 *mode)
{
    auto *h = static_cast<HeadInfo *>(d);
    auto *mi = new ModeInfo;
    mi->mode = mode;
    zwlr_output_mode_v1_add_listener(mode, &modeListener, mi);
    h->modes.push_back(mi);
}
void headEnabled(void *d, zwlr_output_head_v1 *, int32_t e) { static_cast<HeadInfo *>(d)->enabled = e != 0; }
void headCurrent(void *d, zwlr_output_head_v1 *, zwlr_output_mode_v1 *m) { static_cast<HeadInfo *>(d)->current = m; }
void headPosition(void *, zwlr_output_head_v1 *, int32_t, int32_t) {}
void headTransform(void *, zwlr_output_head_v1 *, int32_t) {}
void headScale(void *, zwlr_output_head_v1 *, wl_fixed_t) {}
void headFinished(void *d, zwlr_output_head_v1 *) { static_cast<HeadInfo *>(d)->finished = true; }
void headMake(void *, zwlr_output_head_v1 *, const char *) {}
void headModel(void *, zwlr_output_head_v1 *, const char *) {}
void headSerial(void *, zwlr_output_head_v1 *, const char *) {}
void headAdaptive(void *, zwlr_output_head_v1 *, uint32_t) {}
const zwlr_output_head_v1_listener headListener {
    headName, headDesc, headPhys, headMode, headEnabled, headCurrent, headPosition, headTransform, headScale,
    headFinished, headMake, headModel, headSerial, headAdaptive
};

// --- menedżer ---
void mgrHead(void *d, zwlr_output_manager_v1 *, zwlr_output_head_v1 *head)
{
    auto *oc = static_cast<OutputControl *>(d);
    auto *h = new HeadInfo;
    h->owner = oc; h->head = head;
    oc->m_heads.append(h);
    zwlr_output_head_v1_add_listener(head, &headListener, h);
}
void mgrDone(void *d, zwlr_output_manager_v1 *, uint32_t serial) { static_cast<OutputControl *>(d)->wlDone(serial); }
void mgrFinished(void *, zwlr_output_manager_v1 *) {}
const zwlr_output_manager_v1_listener mgrListener { mgrHead, mgrDone, mgrFinished };

void regGlobal(void *d, wl_registry *reg, uint32_t name, const char *iface, uint32_t version)
{
    auto **mgr = static_cast<zwlr_output_manager_v1 **>(d);
    if (strcmp(iface, zwlr_output_manager_v1_interface.name) == 0)
        *mgr = static_cast<zwlr_output_manager_v1 *>(wl_registry_bind(reg, name, &zwlr_output_manager_v1_interface, qMin<uint32_t>(version, 4)));
}
void regRemove(void *, wl_registry *, uint32_t) {}
const wl_registry_listener regListener { regGlobal, regRemove };

// --- konfiguracja ---
void cfgSucceeded(void *d, zwlr_output_configuration_v1 *c) { zwlr_output_configuration_v1_destroy(c); static_cast<OutputControl *>(d)->wlConfigResult(true); }
void cfgFailed(void *d, zwlr_output_configuration_v1 *c) { zwlr_output_configuration_v1_destroy(c); static_cast<OutputControl *>(d)->wlConfigResult(false); }
void cfgCancelled(void *d, zwlr_output_configuration_v1 *c) { zwlr_output_configuration_v1_destroy(c); static_cast<OutputControl *>(d)->wlConfigResult(false); }
const zwlr_output_configuration_v1_listener cfgListener { cfgSucceeded, cfgFailed, cfgCancelled };
}

bool OutputControl::start()
{
    auto *wl = qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>();
    if (!wl || !wl->display()) return false;
    m_display = wl->display();
    m_queue = wl_display_create_queue(m_display);
    auto *wrapper = static_cast<wl_display *>(wl_proxy_create_wrapper(m_display));
    wl_proxy_set_queue(reinterpret_cast<wl_proxy *>(wrapper), m_queue);
    wl_registry *reg = wl_display_get_registry(wrapper);
    wl_proxy_wrapper_destroy(wrapper);
    wl_registry_add_listener(reg, &regListener, &m_manager);
    wl_display_roundtrip_queue(m_display, m_queue);
    if (!m_manager) { wl_registry_destroy(reg); return false; }
    zwlr_output_manager_v1_add_listener(m_manager, &mgrListener, this);
    wl_display_roundtrip_queue(m_display, m_queue);
    wl_display_roundtrip_queue(m_display, m_queue);     // head -> mode/current_mode -> done

    m_available = true;
    m_run = true;
    m_thread = std::thread([this] { loop(); });

    auto bus = QDBusConnection::sessionBus();
    if (bus.isConnected()) {
        bus.registerService(QStringLiteral("org.kafel.Shell"));
        bus.registerObject(QStringLiteral("/org/kafel/Output"), this, QDBusConnection::ExportAllSlots | QDBusConnection::ExportAllSignals);
    }
    QMetaObject::invokeMethod(this, &OutputControl::applySaved, Qt::QueuedConnection);
    return true;
}

void OutputControl::loop()
{
    while (m_run) {
        while (wl_display_prepare_read_queue(m_display, m_queue) != 0)
            wl_display_dispatch_queue_pending(m_display, m_queue);
        wl_display_flush(m_display);
        pollfd pfd { wl_display_get_fd(m_display), POLLIN, 0 };
        if (poll(&pfd, 1, 300) > 0) wl_display_read_events(m_display);
        else wl_display_cancel_read(m_display);
        wl_display_dispatch_queue_pending(m_display, m_queue);
    }
}

void OutputControl::wlDone(uint32_t serial)
{
    {
        QMutexLocker l(&m_mutex);
        m_serial = serial;
        m_gotDone = true;
        // usuń zakończone wyjścia
        for (int i = m_heads.size() - 1; i >= 0; --i)
            if (m_heads[i]->finished) {
                zwlr_output_head_v1_release(m_heads[i]->head);
                qDeleteAll(m_heads[i]->modes);
                delete m_heads.takeAt(i);
            }
    }
    emit changed();
}

QString OutputControl::describe() const
{
    QMutexLocker l(const_cast<QMutex *>(&m_mutex));
    QJsonArray arr;
    for (const HeadInfo *h : m_heads) {
        QJsonObject o { { "name", h->name }, { "description", h->description }, { "enabled", h->enabled } };
        QJsonArray modes;
        for (const ModeInfo *m : h->modes) {
            if (m->w <= 0) continue;
            QJsonObject mo { { "w", m->w }, { "h", m->h }, { "hz", m->refresh / 1000.0 }, { "preferred", m->preferred } };
            modes.append(mo);
            if (m->mode == h->current) o["current"] = QJsonObject { { "w", m->w }, { "h", m->h }, { "hz", m->refresh / 1000.0 } };
        }
        o["modes"] = modes;
        arr.append(o);
    }
    return QString::fromUtf8(QJsonDocument(arr).toJson(QJsonDocument::Compact));
}

bool OutputControl::applyMode(const QString &head, int w, int h, double hz, bool custom, bool requireConfirm)
{
    QMutexLocker l(&m_mutex);
    if (!m_manager || !m_pendingHead.isEmpty()) return false;       // jedna zmiana naraz
    HeadInfo *target = nullptr;
    for (HeadInfo *hi : m_heads) if (hi->name == head && hi->enabled) target = hi;
    if (!target) return false;

    zwlr_output_mode_v1 *mode = nullptr;
    int bestDiff = 1 << 30;
    for (ModeInfo *m : target->modes)
        if (m->w == w && m->h == h) {
            const int d = qAbs(m->refresh - int(hz * 1000));
            if (d < bestDiff) { bestDiff = d; mode = m->mode; }
        }
    if (!mode && !custom) return false;
    if (mode && bestDiff > 600) { if (!custom) return false; mode = nullptr; }

    // zapamiętaj bieżący tryb do cofnięcia
    m_prev.clear();
    for (ModeInfo *m : target->modes)
        if (m->mode == target->current)
            m_prev = { { "head", head }, { "w", m->w }, { "h", m->h }, { "hz", m->refresh / 1000.0 } };

    auto *cfg = zwlr_output_manager_v1_create_configuration(m_manager, m_serial);
    zwlr_output_configuration_v1_add_listener(cfg, &cfgListener, this);
    for (HeadInfo *hi : m_heads) {
        if (!hi->enabled) { zwlr_output_configuration_v1_disable_head(cfg, hi->head); continue; }
        auto *ch = zwlr_output_configuration_v1_enable_head(cfg, hi->head);
        if (hi == target) {
            if (mode) zwlr_output_configuration_head_v1_set_mode(ch, mode);
            else zwlr_output_configuration_head_v1_set_custom_mode(ch, w, h, int(hz * 1000));
        }
    }
    m_pendingHead = head; m_pendingW = w; m_pendingH = h; m_pendingHz = hz;
    m_pendingConfirm = requireConfirm;
    zwlr_output_configuration_v1_apply(cfg);
    wl_display_flush(m_display);
    return true;
}

void OutputControl::wlConfigResult(bool ok)
{
    QMetaObject::invokeMethod(this, [this, ok] { finishPending(ok); }, Qt::QueuedConnection);
}

void OutputControl::finishPending(bool ok)
{
    const bool hadMsg = m_pendingMsg.type() != QDBusMessage::InvalidMessage;
    if (hadMsg) {
        QDBusConnection::sessionBus().send(m_pendingMsg.createReply(ok));
        m_pendingMsg = QDBusMessage();
    }
    if (ok) { m_lastHead = m_pendingHead; m_lastW = m_pendingW; m_lastH = m_pendingH; m_lastHz = m_pendingHz; }
    if (ok && m_pendingConfirm) m_revertTimer.start();
    if (ok && !m_pendingConfirm) emit modeConfirmed(m_pendingHead, m_pendingW, m_pendingH, m_pendingHz);
    if (!ok) m_prev.clear();
    m_pendingHead.clear();
}

bool OutputControl::SetMode(const QString &head, int width, int height, double hz, bool custom)
{
    if (m_revertTimer.isActive()) Confirm();            // poprzednia zmiana jest uznana za przyjętą
    m_pendingMsg = message();
    setDelayedReply(true);
    if (!applyMode(head, width, height, hz, custom, true)) {
        QDBusConnection::sessionBus().send(m_pendingMsg.createReply(false));
        m_pendingMsg = QDBusMessage();
    }
    return false;       // faktyczna odpowiedź idzie przez finishPending
}

void OutputControl::Confirm()
{
    if (!m_revertTimer.isActive()) return;
    m_revertTimer.stop();
    m_prev.clear();
    // tryb jest już zapisany jako „oczekujący” – zapis do ustawień robi Kafel (main)
    emit modeConfirmed(m_lastHead, m_lastW, m_lastH, m_lastHz);
}

void OutputControl::Revert()
{
    m_revertTimer.stop();
    onRevertTimeout();
}

void OutputControl::onRevertTimeout()
{
    if (m_prev.isEmpty()) return;
    const QVariantMap p = m_prev;
    m_prev.clear();
    qInfo("kafel: brak potwierdzenia zmiany rozdzielczości – przywracam %dx%d", p["w"].toInt(), p["h"].toInt());
    applyMode(p["head"].toString(), p["w"].toInt(), p["h"].toInt(), p["hz"].toDouble(), true, false);
}

void OutputControl::applySaved()
{
    if (m_savedApplied || m_saved.isEmpty()) return;
    m_savedApplied = true;
    applyMode(m_saved["head"].toString(), m_saved["w"].toInt(), m_saved["h"].toInt(), m_saved["hz"].toDouble(), false, false);
}
#endif
