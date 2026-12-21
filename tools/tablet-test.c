/* Narzędzie testowe: okno xdg_toplevel (wl_shm) jak program do rysowania – słucha rysika (zwp_tablet_v2)
 * i wskaźnika (wl_pointer), żeby sprawdzić, że rysik nad oknem przychodzi tylko jako rysik.
 * Użycie: kafel-tablet-test [tytuł] [sekundy] [mouse|cursor|stale]
 *   mouse – program bez rysika (nie prosi o zwp_tablet_seat_v2): rysik powinien przyjść jako mysz
 *   cursor – po wejściu wskaźnika ustawia własną powierzchnię kursora (wl_pointer.set_cursor)
 *   stale – jak cursor, a 1 s po wyjściu wskaźnika ustawia kursor jeszcze raz ze starym numerem (jak GTK po
 *           zmianie rozmiaru okna) – Kafel nie może go pokazać nad innym oknem; wypisuje "stale_cursor"
 * Na wyjściu po jednym zdarzeniu w wierszu: "ready", "tablet NAZWA", "tool TYP", "cap N", "tool_done",
 * "prox_in", "prox_out", "motion x y", "pressure P", "tilt x y", "down", "up", "button KOD STAN", "frame",
 * "pointer_enter", "pointer_motion x y", "pointer_button KOD STAN", "pointer_leave".
 * Kod wyjścia: 2 = brak zwp_tablet_manager_v2, 1 = błąd. */
#define _GNU_SOURCE
#include <poll.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
#include <wayland-client.h>
#include "xdg-shell-client-protocol.h"
#include "tablet-unstable-v2-client-protocol.h"

static struct wl_compositor *comp;
static struct wl_shm *shm;
static struct wl_seat *seat;
static struct xdg_wm_base *wm;
static struct zwp_tablet_manager_v2 *tablet_mgr;
static int W = 400, H = 300, configured;
static int cursor_mode;                 /* 1 = cursor, 2 = stale */
static struct wl_surface *cursor_surf;
static uint32_t enter_serial;
static struct timespec left_at;
static int stale_pending;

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
	else if (!strcmp(iface, "wl_seat")) seat = wl_registry_bind(r, name, &wl_seat_interface, ver < 5 ? ver : 5);
	else if (!strcmp(iface, "xdg_wm_base")) wm = wl_registry_bind(r, name, &xdg_wm_base_interface, 1);
	else if (!strcmp(iface, "zwp_tablet_manager_v2"))
		tablet_mgr = wl_registry_bind(r, name, &zwp_tablet_manager_v2_interface, 1);
}
static void reg_remove(void *d, struct wl_registry *r, uint32_t n) {}
static const struct wl_registry_listener reg_l = { reg_global, reg_remove };

static void wm_ping(void *d, struct xdg_wm_base *b, uint32_t serial) { xdg_wm_base_pong(b, serial); }
static const struct xdg_wm_base_listener wm_l = { wm_ping };

static void xs_configure(void *d, struct xdg_surface *s, uint32_t serial)
{
	xdg_surface_ack_configure(s, serial);
	configured = 1;
}
static const struct xdg_surface_listener xs_l = { xs_configure };

static void tl_configure(void *d, struct xdg_toplevel *t, int32_t w, int32_t h, struct wl_array *st) {}
static void tl_close(void *d, struct xdg_toplevel *t) { exit(0); }
static const struct xdg_toplevel_listener tl_l = { tl_configure, tl_close };

/* --- wl_pointer: nad oknem rysik nie powinien tu nic wysyłać --- */
static void p_enter(void *d, struct wl_pointer *p, uint32_t serial, struct wl_surface *s, wl_fixed_t x, wl_fixed_t y)
{
	enter_serial = serial;
	if (cursor_mode) wl_pointer_set_cursor(p, serial, cursor_surf, 2, 2);
	out("pointer_enter");
}
static void p_leave(void *d, struct wl_pointer *p, uint32_t serial, struct wl_surface *s)
{
	out("pointer_leave");
	if (cursor_mode == 2) { clock_gettime(CLOCK_MONOTONIC, &left_at); stale_pending = 1; }
}
static void p_motion(void *d, struct wl_pointer *p, uint32_t t, wl_fixed_t x, wl_fixed_t y)
{
	out("pointer_motion %.0f %.0f", wl_fixed_to_double(x), wl_fixed_to_double(y));
}
static void p_button(void *d, struct wl_pointer *p, uint32_t serial, uint32_t t, uint32_t b, uint32_t st)
{
	out("pointer_button %u %u", b, st);
}
static void p_axis(void *d, struct wl_pointer *p, uint32_t t, uint32_t a, wl_fixed_t v) {}
static void p_frame(void *d, struct wl_pointer *p) {}
static void p_axis_source(void *d, struct wl_pointer *p, uint32_t s) {}
static void p_axis_stop(void *d, struct wl_pointer *p, uint32_t t, uint32_t a) {}
static void p_axis_discrete(void *d, struct wl_pointer *p, uint32_t a, int32_t v) {}
static const struct wl_pointer_listener p_l = { p_enter, p_leave, p_motion, p_button, p_axis,
                                                p_frame, p_axis_source, p_axis_stop, p_axis_discrete };

/* --- tablet --- */
static void tb_name(void *d, struct zwp_tablet_v2 *t, const char *name) { out("tablet %s", name); }
static void tb_id(void *d, struct zwp_tablet_v2 *t, uint32_t vid, uint32_t pid) { out("tablet_id %04x:%04x", vid, pid); }
static void tb_path(void *d, struct zwp_tablet_v2 *t, const char *path) { out("tablet_path %s", path); }
static void tb_done(void *d, struct zwp_tablet_v2 *t) { out("tablet_done"); }
static void tb_removed(void *d, struct zwp_tablet_v2 *t) { out("tablet_removed"); zwp_tablet_v2_destroy(t); }
static const struct zwp_tablet_v2_listener tb_l = { tb_name, tb_id, tb_path, tb_done, tb_removed };

static void tt_type(void *d, struct zwp_tablet_tool_v2 *t, uint32_t type) { out("tool %x", type); }
static void tt_serial(void *d, struct zwp_tablet_tool_v2 *t, uint32_t hi, uint32_t lo) { out("tool_serial %u", lo); }
static void tt_hwid(void *d, struct zwp_tablet_tool_v2 *t, uint32_t hi, uint32_t lo) {}
static void tt_cap(void *d, struct zwp_tablet_tool_v2 *t, uint32_t cap) { out("cap %u", cap); }
static void tt_done(void *d, struct zwp_tablet_tool_v2 *t) { out("tool_done"); }
static void tt_removed(void *d, struct zwp_tablet_tool_v2 *t) { out("tool_removed"); zwp_tablet_tool_v2_destroy(t); }
static void tt_prox_in(void *d, struct zwp_tablet_tool_v2 *t, uint32_t serial, struct zwp_tablet_v2 *tablet,
                       struct wl_surface *s)
{
	out("prox_in");
}
static void tt_prox_out(void *d, struct zwp_tablet_tool_v2 *t) { out("prox_out"); }
static void tt_down(void *d, struct zwp_tablet_tool_v2 *t, uint32_t serial) { out("down"); }
static void tt_up(void *d, struct zwp_tablet_tool_v2 *t) { out("up"); }
static void tt_motion(void *d, struct zwp_tablet_tool_v2 *t, wl_fixed_t x, wl_fixed_t y)
{
	out("motion %.0f %.0f", wl_fixed_to_double(x), wl_fixed_to_double(y));
}
static void tt_pressure(void *d, struct zwp_tablet_tool_v2 *t, uint32_t p) { out("pressure %u", p); }
static void tt_distance(void *d, struct zwp_tablet_tool_v2 *t, uint32_t v) {}
static void tt_tilt(void *d, struct zwp_tablet_tool_v2 *t, wl_fixed_t x, wl_fixed_t y)
{
	out("tilt %.0f %.0f", wl_fixed_to_double(x), wl_fixed_to_double(y));
}
static void tt_rotation(void *d, struct zwp_tablet_tool_v2 *t, wl_fixed_t deg) {}
static void tt_slider(void *d, struct zwp_tablet_tool_v2 *t, int32_t pos) {}
static void tt_wheel(void *d, struct zwp_tablet_tool_v2 *t, wl_fixed_t deg, int32_t clicks) {}
static void tt_button(void *d, struct zwp_tablet_tool_v2 *t, uint32_t serial, uint32_t b, uint32_t st)
{
	out("button %u %u", b, st);
}
static void tt_frame(void *d, struct zwp_tablet_tool_v2 *t, uint32_t time) { out("frame"); }
static const struct zwp_tablet_tool_v2_listener tt_l = {
	tt_type, tt_serial, tt_hwid, tt_cap, tt_done, tt_removed, tt_prox_in, tt_prox_out, tt_down, tt_up,
	tt_motion, tt_pressure, tt_distance, tt_tilt, tt_rotation, tt_slider, tt_wheel, tt_button, tt_frame };

static void ts_tablet(void *d, struct zwp_tablet_seat_v2 *s, struct zwp_tablet_v2 *t)
{
	zwp_tablet_v2_add_listener(t, &tb_l, NULL);
}
static void ts_tool(void *d, struct zwp_tablet_seat_v2 *s, struct zwp_tablet_tool_v2 *t)
{
	zwp_tablet_tool_v2_add_listener(t, &tt_l, NULL);
}
static void ts_pad(void *d, struct zwp_tablet_seat_v2 *s, struct zwp_tablet_pad_v2 *p) {}
static const struct zwp_tablet_seat_v2_listener ts_l = { ts_tablet, ts_tool, ts_pad };

static struct wl_buffer *make_buffer_sized(int w, int h, uint32_t color)
{
	int stride = w * 4, size = stride * h;
	int fd = memfd_create("tablet-test-cursor", 0);
	if (fd < 0 || ftruncate(fd, size) < 0) return NULL;
	uint32_t *px = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	if (px == MAP_FAILED) return NULL;
	for (int i = 0; i < w * h; ++i) px[i] = color;
	struct wl_shm_pool *pool = wl_shm_create_pool(shm, fd, size);
	struct wl_buffer *b = wl_shm_pool_create_buffer(pool, 0, w, h, stride, WL_SHM_FORMAT_ARGB8888);
	wl_shm_pool_destroy(pool);
	close(fd);
	return b;
}

static struct wl_buffer *make_buffer(void)
{
	int stride = W * 4, size = stride * H;
	int fd = memfd_create("tablet-test", 0);
	if (fd < 0 || ftruncate(fd, size) < 0) return NULL;
	uint32_t *px = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	if (px == MAP_FAILED) return NULL;
	for (int i = 0; i < W * H; ++i) px[i] = 0xff508030;
	struct wl_shm_pool *pool = wl_shm_create_pool(shm, fd, size);
	struct wl_buffer *b = wl_shm_pool_create_buffer(pool, 0, W, H, stride, WL_SHM_FORMAT_XRGB8888);
	wl_shm_pool_destroy(pool);
	close(fd);
	return b;
}

int main(int argc, char **argv)
{
	const char *title = argc > 1 ? argv[1] : "tablet-test";
	int seconds = argc > 2 ? atoi(argv[2]) : 60;
	struct wl_display *dpy = wl_display_connect(NULL);
	if (!dpy) { fprintf(stderr, "brak połączenia Wayland\n"); return 1; }
	struct wl_registry *reg = wl_display_get_registry(dpy);
	wl_registry_add_listener(reg, &reg_l, NULL);
	wl_display_roundtrip(dpy);
	if (!comp || !shm || !wm || !seat) { fprintf(stderr, "brak wl_compositor/wl_shm/xdg_wm_base/wl_seat\n"); return 1; }
	if (!tablet_mgr) { fprintf(stderr, "brak zwp_tablet_manager_v2\n"); return 2; }
	xdg_wm_base_add_listener(wm, &wm_l, NULL);

	const char *mode = argc > 3 ? argv[3] : "";
	cursor_mode = !strcmp(mode, "cursor") ? 1 : !strcmp(mode, "stale") ? 2 : 0;
	if (cursor_mode) {
		cursor_surf = wl_compositor_create_surface(comp);
		wl_surface_attach(cursor_surf, make_buffer_sized(16, 16, 0xffff00ff), 0, 0);
		wl_surface_damage(cursor_surf, 0, 0, 16, 16);
		wl_surface_commit(cursor_surf);
	}
	struct wl_pointer *pointer = wl_seat_get_pointer(seat);
	wl_pointer_add_listener(pointer, &p_l, NULL);
	if (strcmp(mode, "mouse")) {
		struct zwp_tablet_seat_v2 *ts = zwp_tablet_manager_v2_get_tablet_seat(tablet_mgr, seat);
		zwp_tablet_seat_v2_add_listener(ts, &ts_l, NULL);
	}

	struct wl_surface *surf = wl_compositor_create_surface(comp);
	struct xdg_surface *xs = xdg_wm_base_get_xdg_surface(wm, surf);
	xdg_surface_add_listener(xs, &xs_l, NULL);
	struct xdg_toplevel *tl = xdg_surface_get_toplevel(xs);
	xdg_toplevel_add_listener(tl, &tl_l, NULL);
	xdg_toplevel_set_title(tl, title);
	xdg_toplevel_set_app_id(tl, title);
	wl_surface_commit(surf);
	while (!configured && wl_display_dispatch(dpy) >= 0) {}

	struct wl_buffer *buf = make_buffer();
	if (!buf) { fprintf(stderr, "brak bufora\n"); return 1; }
	wl_surface_attach(surf, buf, 0, 0);
	wl_surface_damage(surf, 0, 0, W, H);
	wl_surface_commit(surf);
	wl_display_roundtrip(dpy);
	out("ready");

	time_t end = time(NULL) + seconds;
	struct pollfd pfd = { wl_display_get_fd(dpy), POLLIN, 0 };
	while (time(NULL) < end) {
		wl_display_flush(dpy);
		if (poll(&pfd, 1, 100) > 0 && wl_display_dispatch(dpy) < 0) return 1;
		if (stale_pending) {
			struct timespec now;
			clock_gettime(CLOCK_MONOTONIC, &now);
			if ((now.tv_sec - left_at.tv_sec) * 1000 + (now.tv_nsec - left_at.tv_nsec) / 1000000 >= 1000) {
				stale_pending = 0;
				wl_pointer_set_cursor(pointer, enter_serial, cursor_surf, 2, 2);
				out("stale_cursor");
			}
		}
	}
	return 0;
}
