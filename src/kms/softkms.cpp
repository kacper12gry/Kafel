// Tryb programowy (awaryjny): Kafel rysuje procesorem do prostych buforów DRM („dumb buffers”) przez
// platformę linuxfb z Qt – bez EGL/GBM, więc działa także tam, gdzie tryb KMS na GPU się nie uruchomił.
// Karta i wejście jak w trybie KMS: libseat (open() w seat.cpp) i KmsInput.
//
// linuxfb po każdej klatce czeka na koniec przełączenia bufora pętlą drmHandleEvent, zakładając blokujący odczyt.
// Kartę od logind dostajemy z O_NONBLOCK – pętla kręciłaby się wtedy na pełnym CPU do synchronizacji pionowej,
// a po zmianie konsoli (zdarzenie nie przychodzi) bez końca, blokując Kafla. Przechwycony drmHandleEvent czeka
// przez poll() i gdy zdarzenie nie przyjdzie w 100 ms, sam kończy przełączenie (wywołuje obsługę linuxfb).
//
// linuxfb ustawia tryb ekranu tylko raz, przy starcie. Po powrocie z innej konsoli (Ctrl+Alt+F*) karta może
// pokazywać obraz konsoli albo inny tryb, a samo przełączanie buforów (page flip) tego nie naprawi. Dlatego
// zapamiętujemy ostatnie drmModeSetCrtc i ostatni wyświetlony bufor (przechwycone wywołania libdrm z wtyczki
// linuxfb – definicje w pliku wykonywalnym przesłaniają te z biblioteki) i po wznowieniu ustawiamy je ponownie.

#include "kms.h"

#include <QByteArray>
#include <QElapsedTimer>
#include <QVector>

#include <cstdio>
#include <dlfcn.h>
#include <poll.h>
#include <xf86drm.h>
#include <xf86drmMode.h>

namespace {

struct Crtc {
    bool valid = false;
    int fd = -1;
    uint32_t crtc = 0, fb = 0, x = 0, y = 0;
    QVector<uint32_t> connectors;
    drmModeModeInfo mode {};
};

Crtc g_crtc;
void *g_flipData = nullptr;      // dane obsługi ostatniego zleconego przełączenia bufora (linuxfb: wyjście)
QElapsedTimer g_flipTimer;       // od zlecenia albo ostatniego zakończenia przełączenia
constexpr int kFlipTimeoutMs = 100;

bool active() { return Kms::software(); }

} // namespace

namespace Kms {

bool software() { return qEnvironmentVariableIntValue("KAFEL_KMS_SOFTWARE") == 1; }

void restoreSoftwareMode()
{
    if (!g_crtc.valid)
        return;
    using Fn = int (*)(int, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t *, int, drmModeModeInfoPtr);
    static Fn real = reinterpret_cast<Fn>(dlsym(RTLD_NEXT, "drmModeSetCrtc"));
    if (real && real(g_crtc.fd, g_crtc.crtc, g_crtc.fb, g_crtc.x, g_crtc.y, g_crtc.connectors.data(),
                     int(g_crtc.connectors.size()), &g_crtc.mode) != 0)
        fprintf(stderr, "kafel: tryb programowy: nie udało się przywrócić trybu ekranu\n");
}

bool setSoftwareGamma(double r, double g, double b)
{
    if (!g_crtc.valid)
        return false;
    drmModeCrtc *crtc = drmModeGetCrtc(g_crtc.fd, g_crtc.crtc);
    if (!crtc) return false;
    const int size = crtc->gamma_size;
    drmModeFreeCrtc(crtc);
    if (size < 2) return false;
    QVector<uint16_t> red(size), green(size), blue(size);
    for (int i = 0; i < size; ++i) {
        const double v = double(i) / (size - 1) * 65535.0;
        red[i] = uint16_t(qBound(0.0, v * r, 65535.0));
        green[i] = uint16_t(qBound(0.0, v * g, 65535.0));
        blue[i] = uint16_t(qBound(0.0, v * b, 65535.0));
    }
    return drmModeCrtcSetGamma(g_crtc.fd, g_crtc.crtc, uint32_t(size), red.data(), green.data(), blue.data()) == 0;
}

void setSoftwareOutputsPower(bool on)
{
    if (!g_crtc.valid)
        return;
    for (uint32_t conn : std::as_const(g_crtc.connectors)) {
        drmModeObjectProperties *props = drmModeObjectGetProperties(g_crtc.fd, conn, DRM_MODE_OBJECT_CONNECTOR);
        if (!props) continue;
        for (uint32_t i = 0; i < props->count_props; ++i) {
            drmModePropertyRes *p = drmModeGetProperty(g_crtc.fd, props->props[i]);
            if (!p) continue;
            if (qstrcmp(p->name, "DPMS") == 0)
                drmModeConnectorSetProperty(g_crtc.fd, conn, p->prop_id, on ? DRM_MODE_DPMS_ON : DRM_MODE_DPMS_OFF);
            drmModeFreeProperty(p);
        }
        drmModeFreeObjectProperties(props);
    }
}

}

extern "C" {

__attribute__((visibility("default"))) int drmModeSetCrtc(int fd, uint32_t crtcId, uint32_t bufferId, uint32_t x,
                                                          uint32_t y, uint32_t *connectors, int count,
                                                          drmModeModeInfoPtr mode)
{
    using Fn = int (*)(int, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t *, int, drmModeModeInfoPtr);
    static Fn real = reinterpret_cast<Fn>(dlsym(RTLD_NEXT, "drmModeSetCrtc"));
    const int rc = real(fd, crtcId, bufferId, x, y, connectors, count, mode);
    if (rc == 0 && active() && bufferId && mode && count > 0) {
        g_crtc.valid = true;
        g_crtc.fd = fd;
        g_crtc.crtc = crtcId;
        g_crtc.fb = bufferId;
        g_crtc.x = x;
        g_crtc.y = y;
        g_crtc.connectors = QVector<uint32_t>(connectors, connectors + count);
        g_crtc.mode = *mode;
    }
    return rc;
}

__attribute__((visibility("default"))) int drmModePageFlip(int fd, uint32_t crtcId, uint32_t fbId, uint32_t flags,
                                                           void *userData)
{
    using Fn = int (*)(int, uint32_t, uint32_t, uint32_t, void *);
    static Fn real = reinterpret_cast<Fn>(dlsym(RTLD_NEXT, "drmModePageFlip"));
    const int rc = real(fd, crtcId, fbId, flags, userData);
    if (rc == 0 && active()) {
        g_flipData = userData;
        g_flipTimer.start();
        if (g_crtc.valid && crtcId == g_crtc.crtc)
            g_crtc.fb = fbId;   // po wznowieniu pokażemy ostatnią klatkę, nie pierwszą
    }
    return rc;
}

namespace {
// obsługa linuxfb opakowana: każde zakończone przełączenie liczy czas oczekiwania od nowa
void (*g_qtFlipHandler)(int, unsigned int, unsigned int, unsigned int, void *) = nullptr;
void flipDone(int fd, unsigned int seq, unsigned int sec, unsigned int usec, void *data)
{
    g_flipTimer.start();
    if (g_qtFlipHandler)
        g_qtFlipHandler(fd, seq, sec, usec, data);
}
}

// linuxfb woła to wyłącznie w pętli czekania na przełączenie bufora – każde wywołanie znaczy, że Qt czeka
__attribute__((visibility("default"))) int drmHandleEvent(int fd, drmEventContextPtr context)
{
    using Fn = int (*)(int, drmEventContextPtr);
    static Fn real = reinterpret_cast<Fn>(dlsym(RTLD_NEXT, "drmHandleEvent"));
    if (!active() || !context)
        return real(fd, context);
    if (!g_flipTimer.isValid())
        g_flipTimer.start();
    const qint64 left = qMax<qint64>(0, kFlipTimeoutMs - g_flipTimer.elapsed());
    pollfd p { fd, POLLIN, 0 };
    if (::poll(&p, 1, int(left)) > 0 && (p.revents & POLLIN)) {
        drmEventContext wrapped = *context;
        g_qtFlipHandler = context->page_flip_handler;
        if (wrapped.page_flip_handler)
            wrapped.page_flip_handler = flipDone;
        return real(fd, &wrapped);
    }
    if (g_flipTimer.elapsed() < kFlipTimeoutMs)
        return 0;
    // przez 100 ms żadnego zdarzenia (inna konsola przejęła kartę albo zdarzenie się zgubiło) – kończymy
    // przełączenie sami, żeby Kafel nie stanął; licznik buforów linuxfb przesuwa się jak po zwykłym zdarzeniu
    if (g_flipData && context->page_flip_handler) {
        g_flipTimer.start();
        context->page_flip_handler(fd, 0, 0, 0, g_flipData);
    }
    return 0;
}

}
