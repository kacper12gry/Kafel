/* Narzędzie testowe: okno xdg_toplevel (wl_shm) rysujące co klatkę (wl_surface.frame), z prośbą o czas wyświetlenia
 * każdej klatki (wp_presentation_feedback) – jak odtwarzacz wideo.
 * Użycie: kafel-presentation-test [tytuł] [klatki] [quit]
 *   quit – dwa commity z prośbą o czas i od razu koniec programu (jak zamknięcie odtwarzacza w trakcie)
 * Na początku dwa commity jeden po drugim (pierwszy powinien dostać discarded). Na wyjściu: "clock ID",
 * "ready", "presented SEK NSEK ODŚWIEŻANIE_NS SEKWENCJA FLAGI", "discarded", na końcu
 * "summary presented=N discarded=M". Kod wyjścia: 2 = brak wp_presentation, 1 = błąd. */
#define _GNU_SOURCE
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
#include <wayland-client.h>
#include "xdg-shell-client-protocol.h"
#include "presentation-time-client-protocol.h"

static struct wl_compositor *comp;
static struct wl_shm *shm;
static struct xdg_wm_base *wm;
static struct wp_presentation *pres;
static int W = 320, H = 240, configured, presented, discarded, frames_left, frame_done = 1;
static struct wl_buffer *bufs[2];

static void out(const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	vprintf(fmt, ap);
	va_end(ap);
	putchar('\n');
	fflush(stdout);
}

static void reg_global(void *d, struct wl_registry *r, uint32_t name, const char *iface, uint32_t ver)
{
	if (!strcmp(iface, "wl_compositor")) comp = wl_registry_bind(r, name, &wl_compositor_interface, 4);
	else if (!strcmp(iface, "wl_shm")) shm = wl_registry_bind(r, name, &wl_shm_interface, 1);
	else if (!strcmp(iface, "xdg_wm_base")) wm = wl_registry_bind(r, name, &xdg_wm_base_interface, 1);
	else if (!strcmp(iface, "wp_presentation")) pres = wl_registry_bind(r, name, &wp_presentation_interface, 1);
}
static void reg_remove(void *d, struct wl_registry *r, uint32_t n) {}
static const struct wl_registry_listener reg_l = { reg_global, reg_remove };

static void pres_clock(void *d, struct wp_presentation *p, uint32_t clk) { out("clock %u", clk); }
static const struct wp_presentation_listener pres_l = { pres_clock };

static void wm_ping(void *d, struct xdg_wm_base *b, uint32_t serial) { xdg_wm_base_pong(b, serial); }
static const struct xdg_wm_base_listener wm_l = { wm_ping };
static void xs_configure(void *d, struct xdg_surface *s, uint32_t serial) { xdg_surface_ack_configure(s, serial); configured = 1; }
static const struct xdg_surface_listener xs_l = { xs_configure };
static void tl_configure(void *d, struct xdg_toplevel *t, int32_t w, int32_t h, struct wl_array *st) {}
static void tl_close(void *d, struct xdg_toplevel *t) { exit(0); }
static const struct xdg_toplevel_listener tl_l = { tl_configure, tl_close };

static void fb_sync_output(void *d, struct wp_presentation_feedback *f, struct wl_output *o) {}
static void fb_presented(void *d, struct wp_presentation_feedback *f, uint32_t sec_hi, uint32_t sec_lo, uint32_t nsec,
                         uint32_t refresh, uint32_t seq_hi, uint32_t seq_lo, uint32_t flags)
{
	out("presented %llu %u %u %llu %u", ((unsigned long long)sec_hi << 32) | sec_lo, nsec, refresh,
	    ((unsigned long long)seq_hi << 32) | seq_lo, flags);
	presented++;
	wp_presentation_feedback_destroy(f);
}
static void fb_discarded(void *d, struct wp_presentation_feedback *f)
{
	out("discarded");
	discarded++;
	wp_presentation_feedback_destroy(f);
}
static const struct wp_presentation_feedback_listener fb_l = { fb_sync_output, fb_presented, fb_discarded };

static struct wl_buffer *make_buffer(uint32_t color)
{
	int stride = W * 4, size = stride * H;
	int fd = memfd_create("presentation-test", 0);
	if (fd < 0 || ftruncate(fd, size) < 0) return NULL;
	uint32_t *px = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	if (px == MAP_FAILED) return NULL;
	for (int i = 0; i < W * H; ++i) px[i] = color;
	struct wl_shm_pool *pool = wl_shm_create_pool(shm, fd, size);
	struct wl_buffer *b = wl_shm_pool_create_buffer(pool, 0, W, H, stride, WL_SHM_FORMAT_XRGB8888);
	wl_shm_pool_destroy(pool);
	close(fd);
	return b;
}

static struct wl_surface *surf;
static int counter;

static void frame_cb(void *d, struct wl_callback *cb, uint32_t t);
static const struct wl_callback_listener frame_l = { frame_cb };

static void draw(void)
{
	struct wp_presentation_feedback *f = wp_presentation_feedback(pres, surf);
	wp_presentation_feedback_add_listener(f, &fb_l, NULL);
	struct wl_callback *cb = wl_surface_frame(surf);
	wl_callback_add_listener(cb, &frame_l, NULL);
	wl_surface_attach(surf, bufs[counter++ & 1], 0, 0);
	wl_surface_damage(surf, 0, 0, W, H);
	wl_surface_commit(surf);
	frame_done = 0;
}

static void frame_cb(void *d, struct wl_callback *cb, uint32_t t)
{
	wl_callback_destroy(cb);
	frame_done = 1;
	if (frames_left-- > 0) draw();
}

int main(int argc, char **argv)
{
	const char *title = argc > 1 ? argv[1] : "presentation-test";
	frames_left = argc > 2 ? atoi(argv[2]) : 120;
	struct wl_display *dpy = wl_display_connect(NULL);
	if (!dpy) { fprintf(stderr, "brak połączenia Wayland\n"); return 1; }
	struct wl_registry *reg = wl_display_get_registry(dpy);
	wl_registry_add_listener(reg, &reg_l, NULL);
	wl_display_roundtrip(dpy);
	if (!comp || !shm || !wm) { fprintf(stderr, "brak wl_compositor/wl_shm/xdg_wm_base\n"); return 1; }
	if (!pres) { fprintf(stderr, "brak wp_presentation\n"); return 2; }
	wp_presentation_add_listener(pres, &pres_l, NULL);
	xdg_wm_base_add_listener(wm, &wm_l, NULL);
	bufs[0] = make_buffer(0xff2060c0);
	bufs[1] = make_buffer(0xffc06020);

	surf = wl_compositor_create_surface(comp);
	struct xdg_surface *xs = xdg_wm_base_get_xdg_surface(wm, surf);
	xdg_surface_add_listener(xs, &xs_l, NULL);
	struct xdg_toplevel *tl = xdg_surface_get_toplevel(xs);
	xdg_toplevel_add_listener(tl, &tl_l, NULL);
	xdg_toplevel_set_title(tl, title);
	xdg_toplevel_set_app_id(tl, title);
	wl_surface_commit(surf);
	while (!configured && wl_display_dispatch(dpy) >= 0) {}
	wl_display_roundtrip(dpy);
	out("ready");

	/* dwa commity naraz: treść pierwszego zastąpiona, zanim trafi na ekran */
	struct wp_presentation_feedback *f0 = wp_presentation_feedback(pres, surf);
	wp_presentation_feedback_add_listener(f0, &fb_l, NULL);
	wl_surface_attach(surf, bufs[1], 0, 0);
	wl_surface_damage(surf, 0, 0, W, H);
	wl_surface_commit(surf);
	if (argc > 3 && !strcmp(argv[3], "quit")) {
		draw();
		wl_display_flush(dpy);
		out("quit");
		return 0;          /* bez czekania na odpowiedź – Kafel sprząta po zamkniętym programie */
	}
	draw();

	time_t end = time(NULL) + 30;
	while ((frames_left > 0 || presented + discarded < counter + 1) && time(NULL) < end)
		if (wl_display_dispatch(dpy) < 0) return 1;
	out("summary presented=%d discarded=%d", presented, discarded);
	return 0;
}
