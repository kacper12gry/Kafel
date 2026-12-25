#include "screencast.h"
#include "commandline.h"
#include "kms/kms.h"

#include <QImage>
#include <QQuickWindow>
#include <QWaylandCompositor>

#include <cstring>
#include <utility>
#include <time.h>
#include <wayland-server-core.h>
#include <wayland-server-protocol.h>

namespace {
QString exeOfClient(wl_client *client)
{
    pid_t pid = 0; uid_t uid = 0; gid_t gid = 0;
    wl_client_get_credentials(client, &pid, &uid, &gid);
    const QString name = CommandLine::programName(pid);
    return name.isEmpty() ? QStringLiteral("pid %1").arg(pid) : name;       // proces cudzy albo już zakończony
}
constexpr qint64 consentGap = 5000;      // ms bez obrazu, po których zgoda wygasa
}

// ---------- klatka ----------
ScreenCastFrame::ScreenCastFrame(ScreenCast *owner, wl_client *client, uint32_t id, int version, wl_resource *output,
                                 const QRect &logicalRegion, bool hasRegion, bool)
    : m_owner(owner)
{
    init(client, id, version);
    m_damageTimeout.setSingleShot(true);
    m_damageTimeout.setInterval(500);       // bez zmian obrazu i tak oddajemy klatkę co 0,5 s
    connect(&m_damageTimeout, &QTimer::timeout, this, [this] { if (m_waitingDamage) capture(); });

    m_exe = exeOfClient(client);
    m_output = QWaylandOutput::fromResource(output);
    auto *win = m_output ? qobject_cast<QQuickWindow *>(m_output->window()) : nullptr;
    if (!win || m_owner->blocked()) { qWarning("kafel: screencast: brak okna=%d zablokowane=%d", !win, m_owner->blocked()); fail(); return; }

    const qreal dpr = win->devicePixelRatio();
    QRect full(0, 0, qRound(win->width() * dpr), qRound(win->height() * dpr));
    m_region = full;
    if (hasRegion) {
        m_region = QRect(qRound(logicalRegion.x() * dpr), qRound(logicalRegion.y() * dpr),
                         qRound(logicalRegion.width() * dpr), qRound(logicalRegion.height() * dpr)).intersected(full);
        if (m_region.isEmpty()) { fail(); return; }
    }
    m_width = m_region.width(); m_height = m_region.height();
    send_buffer(WL_SHM_FORMAT_XRGB8888, uint(m_width), uint(m_height), uint(m_width * 4));
    if (resource()->version() >= 3) send_buffer_done();
}

ScreenCastFrame::~ScreenCastFrame()
{
    m_owner->frameGone(this);
    QObject::disconnect(m_swapConn);
    setBuffer(nullptr);
}

void ScreenCastFrame::setBuffer(wl_resource *buffer)
{
    if (m_buffer) wl_list_remove(&m_bufferGone.link);
    m_buffer = buffer;
    if (!buffer) return;
    m_bufferGone.frame = this;
    m_bufferGone.notify = [](wl_listener *l, void *) { static_cast<BufferGone *>(l)->frame->setBuffer(nullptr); };
    wl_resource_add_destroy_listener(buffer, &m_bufferGone);
}

void ScreenCastFrame::fail()
{
    qWarning("kafel: screencast: odmowa/błąd klatki (%s)", qPrintable(m_exe));
    if (m_failed || m_done) return;
    m_failed = true;
    send_failed();
}

void ScreenCastFrame::zwlr_screencopy_frame_v1_copy(Resource *, wl_resource *buffer) { begin(buffer, false); }
void ScreenCastFrame::zwlr_screencopy_frame_v1_copy_with_damage(Resource *, wl_resource *buffer) { begin(buffer, true); }
void ScreenCastFrame::zwlr_screencopy_frame_v1_destroy(Resource *resource) { wl_resource_destroy(resource->handle); }
void ScreenCastFrame::zwlr_screencopy_frame_v1_destroy_resource(Resource *) { delete this; }

void ScreenCastFrame::begin(wl_resource *buffer, bool withDamage)
{
    if (m_failed || m_done || m_used) {
        if (!m_failed) wl_resource_post_error(resource()->handle, ZWLR_SCREENCOPY_FRAME_V1_ERROR_ALREADY_USED, "bufor już przekazany");
        return;
    }
    wl_shm_buffer *shm = wl_shm_buffer_get(buffer);
    if (!shm || wl_shm_buffer_get_width(shm) != m_width || wl_shm_buffer_get_height(shm) != m_height
        || wl_shm_buffer_get_stride(shm) < m_width * 4
        || (wl_shm_buffer_get_format(shm) != WL_SHM_FORMAT_XRGB8888 && wl_shm_buffer_get_format(shm) != WL_SHM_FORMAT_ARGB8888)) {
        wl_resource_post_error(resource()->handle, ZWLR_SCREENCOPY_FRAME_V1_ERROR_INVALID_BUFFER, "nieprawidłowy bufor");
        return;
    }
    setBuffer(buffer);
    m_used = true;
    m_withDamage = withDamage;

    // zgoda użytkownika / lista dozwolonych programów
    const auto auth = m_owner->authorize(this, m_exe);
    if (auth == ScreenCast::Denied) { fail(); return; }
    if (auth == ScreenCast::Wait) { m_waitingConsent = true; return; }      // wznowimy po decyzji (resume)
    captureOrWait();
}

void ScreenCastFrame::captureOrWait()
{
    auto *win = m_output ? qobject_cast<QQuickWindow *>(m_output->window()) : nullptr;      // monitor mógł zostać odłączony
    if (!m_withDamage || !win) { capture(); return; }
    // czekamy na następną klatkę kompozytora (zmiana obrazu) albo 0,5 s
    m_waitingDamage = true;
    m_swapConn = connect(win, &QQuickWindow::frameSwapped, this, [this] { if (m_waitingDamage) capture(); }, Qt::QueuedConnection);
    m_damageTimeout.start();
}

void ScreenCastFrame::resume(bool allowed)
{
    if (!m_waitingConsent) return;
    m_waitingConsent = false;
    if (!allowed) { fail(); return; }
    captureOrWait();
}

void ScreenCastFrame::capture()
{
    m_waitingDamage = false;
    m_damageTimeout.stop();
    QObject::disconnect(m_swapConn);
    if (m_done || m_failed) return;
    auto *win = m_output ? qobject_cast<QQuickWindow *>(m_output->window()) : nullptr;
    wl_shm_buffer *shm = m_buffer ? wl_shm_buffer_get(m_buffer) : nullptr;
    if (!win || !shm || m_owner->blocked()) { fail(); return; }

#ifdef KAFEL_HAVE_KMS
    Kms::composeScene(win);          // program wyświetlany wprost: scena jest wtedy pusta
#endif
    QImage img = win->grabWindow();
    if (img.isNull()) { qWarning("kafel: screencast: grabWindow zwrócił pusty obraz"); fail(); return; }
    img = img.convertToFormat(QImage::Format_RGB32);
    if (m_region != QRect(QPoint(0, 0), img.size())) img = img.copy(m_region);
    if (img.width() != m_width || img.height() != m_height) { qWarning("kafel: screencast: rozmiar %dx%d != %dx%d", img.width(), img.height(), m_width, m_height); fail(); return; }

    wl_shm_buffer_begin_access(shm);
    auto *dst = static_cast<uchar *>(wl_shm_buffer_get_data(shm));
    const int stride = wl_shm_buffer_get_stride(shm);
    for (int y = 0; y < m_height; ++y)
        memcpy(dst + y * stride, img.constScanLine(y), size_t(m_width) * 4);
    wl_shm_buffer_end_access(shm);

    m_done = true;
    m_owner->noteCopy(m_exe);
    send_flags(0);
    if (m_withDamage) send_damage(0, 0, uint(m_width), uint(m_height));
    timespec ts {};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    send_ready(uint32_t(uint64_t(ts.tv_sec) >> 32), uint32_t(ts.tv_sec & 0xffffffff), uint32_t(ts.tv_nsec));
}

// ---------- menedżer ----------
ScreenCast::ScreenCast(QWaylandObject *container) : QWaylandCompositorExtensionTemplate<ScreenCast>(container)
{
    // przełącznik deweloperski (testy): pozwól każdemu programowi i zgódź się automatycznie
    // KAFEL_SCREENCAST_ALLOW_ANY=1: dowolny program + automatyczna zgoda; =2: dowolny program, ale zgoda jak zwykle
    const int dev = qEnvironmentVariableIntValue("KAFEL_SCREENCAST_ALLOW_ANY");
    m_dev = m_allowAny = dev == 1 || dev == 2;
    m_alwaysConsent = dev == 1;
    m_idleTimer.setInterval(1000);
    connect(&m_idleTimer, &QTimer::timeout, this, [this] {
        if (m_capturing && m_lastCopy.elapsed() > 2500) { m_capturing = false; m_by.clear(); emit capturingChanged(); }
        m_consents.removeIf([](auto it) { return it.value().elapsed() > consentGap; });
        if (!m_capturing && m_consents.isEmpty()) m_idleTimer.stop();
    });
    m_nextQuestion.setSingleShot(true);
    m_nextQuestion.setInterval(700);         // drugie kliknięcie w to samo miejsce nie może zatwierdzić następnego pytania
    connect(&m_nextQuestion, &QTimer::timeout, this, &ScreenCast::ask);
}

void ScreenCast::initialize()
{
    QWaylandCompositorExtensionTemplate::initialize();
    auto *compositor = qobject_cast<QWaylandCompositor *>(extensionContainer());
    if (!compositor) { qWarning("kafel: ScreenCast bez kompozytora"); return; }
    init(compositor->display(), 3);
}

ScreenCast::Auth ScreenCast::authorize(ScreenCastFrame *frame, const QString &exe)
{
    // portal Kafla nie używa wlr-screencopy (src/portal/) – ten serwer jest tylko dla programów spoza portalu
    // (grim, wf-recorder), gdy użytkownik na to pozwoli w Ustawieniach
    if (!m_allowAny) {
        QElapsedTimer &told = m_denied[exe];             // program, który próbuje w kółko: jedno powiadomienie na minutę
        if (!told.isValid() || told.elapsed() > 60000) { told.start(); emit captureDenied(exe); }
        return Denied;
    }
    if (m_alwaysConsent || m_consents.contains(exe)) return Allowed;
    m_waiting.append(frame);
    if (!m_nextQuestion.isActive()) ask();
    return Wait;
}

void ScreenCast::ask()
{
    if (!m_asked.isEmpty() || m_waiting.isEmpty()) return;
    m_asked = m_waiting.constFirst()->exe();
    emit consentRequested(m_asked);
}

void ScreenCast::consent(bool allow)
{
    // odpowiedź jest tylko dla programu z pytania; inne czekające dostaną własne
    const QString exe = std::exchange(m_asked, QString());
    QList<ScreenCastFrame *> answered;
    for (ScreenCastFrame *f : std::as_const(m_waiting)) if (f->exe() == exe) answered << f;
    for (ScreenCastFrame *f : std::as_const(answered)) m_waiting.removeAll(f);
    if (allow && !answered.isEmpty()) {                  // program, o który pytaliśmy, mógł się już skończyć
        m_consents[exe].start();
        if (!m_idleTimer.isActive()) m_idleTimer.start();
    }
    for (ScreenCastFrame *f : std::as_const(answered)) f->resume(allow);
    m_nextQuestion.start();
}

void ScreenCast::noteCopy(const QString &exe)
{
    if (const auto it = m_consents.find(exe); it != m_consents.end()) it->start();
    m_lastCopy.restart();
    if (!m_idleTimer.isActive()) m_idleTimer.start();
    if (!m_capturing) { m_capturing = true; m_by = exe; emit capturingChanged(); }
}

void ScreenCast::zwlr_screencopy_manager_v1_capture_output(Resource *resource, uint32_t frame, int32_t overlay, wl_resource *output)
{
    new ScreenCastFrame(this, resource->client(), frame, resource->version(), output, QRect(), false, overlay != 0);
}

void ScreenCast::zwlr_screencopy_manager_v1_capture_output_region(Resource *resource, uint32_t frame, int32_t overlay, wl_resource *output,
                                                                 int32_t x, int32_t y, int32_t w, int32_t h)
{
    new ScreenCastFrame(this, resource->client(), frame, resource->version(), output, QRect(x, y, w, h), true, overlay != 0);
}

void ScreenCast::zwlr_screencopy_manager_v1_destroy(Resource *resource) { wl_resource_destroy(resource->handle); }
