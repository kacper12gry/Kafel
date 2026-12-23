/* Narzędzie testowe wp_fifo_v1 i wp_commit_timing_v1: klatki wysłane naprzód, bez czekania na wl_surface.frame.
 * Użycie: kafel-fifo-test [tytuł]
 *   fifo   – 30 klatek naraz z set_barrier + wait_barrier: każda ma się pokazać (żadna „discarded”), po jednej na odświeżenie
 *   free   – 30 klatek naraz bez bariery: pokazuje się tylko ostatnia
 *   timing – klatka z czasem za 300 ms: nie wcześniej, a za nią zwykła, która nie może jej wyprzedzić
 *   hidden – powierzchnia, której nie widać: kolejka i tak idzie naprzód (bufory wracają)
 *   quit   – pełna kolejka i od razu koniec programu
 * Wyjście: wiersz „nazwa klucz=wartość…”. Kod: 2 = brak protokołu, 1 = błąd. */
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
#include "fifo-v1-client-protocol.h"
#include "commit-timing-v1-client-protocol.h"


static struct wl_compositor *comp;
static struct wl_shm *shm;
static struct xdg_wm_base *wm;
static struct wp_presentation *pres;
static struct wp_fifo_manager_v1 *fm;
static struct wp_commit_timing_manager_v1 *tm;
static struct wl_display *dpy;
static struct wl_surface *surf;
static int W = 160, H = 120, configured;
#define N 30
static struct wl_buffer *bufs[N];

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
	else if (!strcmp(iface, "wp_fifo_manager_v1")) fm = wl_registry_bind(r, name, &wp_fifo_manager_v1_interface, 1);
	else if (!strcmp(iface, "wp_commit_timing_manager_v1")) tm = wl_registry_bind(r, name, &wp_commit_timing_manager_v1_interface, 1);
}
static void reg_remove(void *d, struct wl_registry *r, uint32_t n) {}
static const struct wl_registry_listener reg_l = { reg_global, reg_remove };

static void wm_ping(void *d, struct xdg_wm_base *b, uint32_t serial) { xdg_wm_base_pong(b, serial); }
static const struct xdg_wm_base_listener wm_l = { wm_ping };
static void xs_configure(void *d, struct xdg_surface *s, uint32_t serial) { xdg_surface_ack_configure(s, serial); configured = 1; }
static const struct xdg_surface_listener xs_l = { xs_configure };
static void tl_configure(void *d, struct xdg_toplevel *t, int32_t w, int32_t h, struct wl_array *st) {}
static void tl_close(void *d, struct xdg_toplevel *t) { exit(0); }
static const struct xdg_toplevel_listener tl_l = { tl_configure, tl_close };

struct shot { long long at; unsigned long long seq; unsigned refresh; int state; };       /* state: 1 presented, 2 discarded */
static struct shot shots[N];
static void fb_sync_output(void *d, struct wp_presentation_feedback *f, struct wl_output *o) {}
static void fb_presented(void *d, struct wp_presentation_feedback *f, uint32_t hi, uint32_t lo, uint32_t nsec, uint32_t refresh,
                         uint32_t shi, uint32_t slo, uint32_t flags)
{
	struct shot *s = d;
	s->at = (long long)(((unsigned long long)hi << 32) | lo) * 1000000000LL + nsec;
	s->seq = ((unsigned long long)shi << 32) | slo; s->refresh = refresh; s->state = 1;
	wp_presentation_feedback_destroy(f);
}
static void fb_discarded(void *d, struct wp_presentation_feedback *f) { ((struct shot *)d)->state = 2; wp_presentation_feedback_destroy(f); }
static const struct wp_presentation_feedback_listener fb_l = { fb_sync_output, fb_presented, fb_discarded };

static int released;
static void buf_release(void *d, struct wl_buffer *b) { released++; }
static const struct wl_buffer_listener buf_l = { buf_release };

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

static long long now_ns(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000000000LL + t.tv_nsec; }

static void frame(int i)
{
	struct wp_presentation_feedback *f = wp_presentation_feedback(pres, surf);
	shots[i].state = 0;
	wp_presentation_feedback_add_listener(f, &fb_l, &shots[i]);
	wl_surface_attach(surf, bufs[i], 0, 0);
	wl_surface_damage(surf, 0, 0, W, H);
}
static void on_timer(void *d, struct wl_callback *c, uint32_t t) { wl_callback_destroy(c); *(int *)d = 1; }
static const struct wl_callback_listener sync_l = { on_timer };

/* czeka, aż n klatek dostanie odpowiedź (albo minie limit) */
static int wait_shots(int n, int seconds)
{
	long long end = now_ns() + seconds * 1000000000LL;
	for (;;) {
		int done = 0;
		for (int i = 0; i < n; ++i) done += shots[i].state != 0;
		if (done == n) return 1;
		if (now_ns() > end) return 0;
		int back = 0;
		wl_callback_add_listener(wl_display_sync(dpy), &sync_l, &back);
		while (!back) if (wl_display_dispatch(dpy) < 0) exit(1);
		usleep(2000);
	}
}

static void report(const char *name, int all)
{
	int shown = 0, dropped = 0, order = 1, same = 0, first = -1, last = -1;
	for (int i = 0; i < N; ++i) {
		if (shots[i].state == 2) dropped++;
		if (shots[i].state != 1) continue;
		if (last >= 0) { if (shots[i].at < shots[last].at) order = 0; if (shots[i].at == shots[last].at) same++; }
		if (first < 0) first = i;
		last = i; shown++;
	}
	double ms = shown > 1 ? (shots[last].at - shots[first].at) / 1e6 / (shown - 1) : 0;
	out("%s all=%d shown=%d dropped=%d order=%d same=%d avg_ms=%.2f refresh_ms=%.2f seq=%llu", name, all, shown, dropped, order, same, ms,
	    last >= 0 ? shots[last].refresh / 1e6 : 0, shown > 1 ? shots[last].seq - shots[first].seq : 0);
}

int main(int argc, char **argv)
{
	const char *title = argc > 1 ? argv[1] : "fifo-test";
	dpy = wl_display_connect(NULL);
	if (!dpy) { fprintf(stderr, "brak połączenia Wayland\n"); return 1; }
	struct wl_registry *reg = wl_display_get_registry(dpy);
	wl_registry_add_listener(reg, &reg_l, NULL);
	wl_display_roundtrip(dpy);
	if (!comp || !shm || !wm || !pres) { fprintf(stderr, "brak podstawowych protokołów\n"); return 1; }
	if (!fm || !tm) { fprintf(stderr, "brak wp_fifo_manager_v1 albo wp_commit_timing_manager_v1\n"); return 2; }
	xdg_wm_base_add_listener(wm, &wm_l, NULL);
	for (int i = 0; i < N; ++i) bufs[i] = make_buffer(0xff000000u | (i * 8) << 16 | (255 - i * 8) << 8 | 0x40);

	surf = wl_compositor_create_surface(comp);
	struct xdg_surface *xs = xdg_wm_base_get_xdg_surface(wm, surf);
	xdg_surface_add_listener(xs, &xs_l, NULL);
	struct xdg_toplevel *tl = xdg_surface_get_toplevel(xs);
	xdg_toplevel_add_listener(tl, &tl_l, NULL);
	xdg_toplevel_set_title(tl, title);
	xdg_toplevel_set_app_id(tl, title);
	wl_surface_commit(surf);
	while (!configured && wl_display_dispatch(dpy) >= 0) {}
	struct wp_fifo_v1 *fifo = wp_fifo_manager_v1_get_fifo(fm, surf);
	struct wp_commit_timer_v1 *timer = wp_commit_timing_manager_v1_get_timer(tm, surf);
	frame(0); wl_surface_commit(surf);
	wait_shots(1, 5);
	usleep(800000);                                         /* animacja otwierania okna */

	for (int i = 0; i < N; ++i) { frame(i); wp_fifo_v1_wait_barrier(fifo); wp_fifo_v1_set_barrier(fifo); wl_surface_commit(surf); }
	int all = wait_shots(N, 10);
	report("fifo", all);

	for (int i = 0; i < N; ++i) { frame(i); wl_surface_commit(surf); }
	all = wait_shots(N, 5);
	report("free", all);

	long long target = now_ns() + 300000000LL;
	memset(shots, 0, sizeof shots);
	frame(0);
	wp_commit_timer_v1_set_timestamp(timer, (uint32_t)((target / 1000000000LL) >> 32), (uint32_t)(target / 1000000000LL), target % 1000000000LL);
	wp_fifo_v1_set_barrier(fifo);
	wl_surface_commit(surf);
	frame(1); wp_fifo_v1_wait_barrier(fifo); wl_surface_commit(surf);
	all = wait_shots(2, 5);
	out("timing all=%d late_ms=%.2f next_ms=%.2f", all, (shots[0].at - target) / 1e6, (shots[1].at - shots[0].at) / 1e6);

	/* commity bez nowej treści: bariera też musi opaść */
	memset(shots, 0, sizeof shots);
	for (int i = 0; i < 5; ++i) { wp_fifo_v1_wait_barrier(fifo); wp_fifo_v1_set_barrier(fifo); wl_surface_commit(surf); }
	frame(0); wp_fifo_v1_wait_barrier(fifo); wl_surface_commit(surf);
	out("empty all=%d", wait_shots(1, 3));

	struct wl_surface *hid = wl_compositor_create_surface(comp);
	struct wp_fifo_v1 *hf = wp_fifo_manager_v1_get_fifo(fm, hid);
	struct wl_buffer *hb[4];
	released = 0;
	long long t0 = now_ns();
	for (int i = 0; i < 4; ++i) {
		hb[i] = make_buffer(0xffffffff);
		wl_buffer_add_listener(hb[i], &buf_l, NULL);
		wl_surface_attach(hid, hb[i], 0, 0);
		wp_fifo_v1_wait_barrier(hf); wp_fifo_v1_set_barrier(hf);
		wl_surface_commit(hid);
	}
	while (released < 3 && now_ns() - t0 < 3000000000LL) { wl_display_roundtrip(dpy); usleep(5000); }
	out("hidden released=%d ms=%.0f", released, (now_ns() - t0) / 1e6);
	wl_surface_destroy(hid);                                /* z kolejką i wp_fifo, który żyje dalej */
	wp_fifo_v1_destroy(hf);
	wl_display_roundtrip(dpy);

	for (int i = 0; i < N; ++i) { frame(i); wp_fifo_v1_wait_barrier(fifo); wp_fifo_v1_set_barrier(fifo); wl_surface_commit(surf); }
	wl_display_flush(dpy);
	out("quit");
	return 0;
}
