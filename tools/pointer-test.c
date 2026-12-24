/* Narzędzie testowe: okno xdg_toplevel (wl_shm) jak gra – prosi o zablokowany albo zamknięty w oknie wskaźnik
 * (zwp_pointer_constraints_v1, persistent) i ruch względny (zwp_relative_pointer_v1).
 * Użycie: kafel-pointer-test lock|confine|free [tytuł] [sekundy] [hint]
 *   hint – przy blokadzie podpowiedź położenia kursora po odblokowaniu: punkt (40, 30) w oknie
 * Na wyjściu po jednym zdarzeniu w wierszu: "ready", "enter x y", "leave", "motion x y", "rel dx dy udx udy",
 * "locked", "unlocked", "confined", "unconfined",
 * "source źródło", "discrete oś ząbki", "stop oś", "swipe-begin palce", "swipe dx dy", "swipe-end anulowany",
 * "pinch-begin palce", "pinch skala obrót", "pinch-end anulowany", "hold-begin palce", "hold-end anulowany",
 * "touch-down palec", "touch-up palec", "touch-cancel",
 * "button kod stan", "axis oś wartość", "repeat tempo opóźnienie", "mods wciśnięte zablokowane". Kod wyjścia: 2 = brak protokołów, 1 = błąd. */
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
#include "pointer-constraints-unstable-v1-client-protocol.h"
#include "relative-pointer-unstable-v1-client-protocol.h"
#include "pointer-gestures-unstable-v1-client-protocol.h"

static struct wl_compositor *comp;
static struct wl_shm *shm;
static struct wl_seat *seat;
static struct xdg_wm_base *wm;
static struct zwp_pointer_constraints_v1 *constraints;
static struct zwp_relative_pointer_manager_v1 *rel_mgr;
static struct zwp_pointer_gestures_v1 *gestures;
static int W = 400, H = 300, configured;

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
	else if (!strcmp(iface, "zwp_pointer_constraints_v1"))
		constraints = wl_registry_bind(r, name, &zwp_pointer_constraints_v1_interface, 1);
	else if (!strcmp(iface, "zwp_relative_pointer_manager_v1"))
		rel_mgr = wl_registry_bind(r, name, &zwp_relative_pointer_manager_v1_interface, 1);
	else if (!strcmp(iface, "zwp_pointer_gestures_v1"))
		gestures = wl_registry_bind(r, name, &zwp_pointer_gestures_v1_interface, ver < 3 ? ver : 3);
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

static void p_enter(void *d, struct wl_pointer *p, uint32_t serial, struct wl_surface *s, wl_fixed_t x, wl_fixed_t y)
{
	wl_pointer_set_cursor(p, serial, NULL, 0, 0);      /* gra: bez kursora */
	out("enter %.0f %.0f", wl_fixed_to_double(x), wl_fixed_to_double(y));
}
static void p_leave(void *d, struct wl_pointer *p, uint32_t serial, struct wl_surface *s) { out("leave"); }
static void p_motion(void *d, struct wl_pointer *p, uint32_t t, wl_fixed_t x, wl_fixed_t y)
{
	out("motion %.0f %.0f", wl_fixed_to_double(x), wl_fixed_to_double(y));
}
static void p_button(void *d, struct wl_pointer *p, uint32_t serial, uint32_t t, uint32_t b, uint32_t st) { out("button %u %u", b, st); }
static void p_axis(void *d, struct wl_pointer *p, uint32_t t, uint32_t a, wl_fixed_t v) { out("axis %u %.1f", a, wl_fixed_to_double(v)); }
static void p_frame(void *d, struct wl_pointer *p) {}
static void p_axis_source(void *d, struct wl_pointer *p, uint32_t s) { out("source %u", s); }
static void p_axis_stop(void *d, struct wl_pointer *p, uint32_t t, uint32_t a) { out("stop %u", a); }
static void p_axis_discrete(void *d, struct wl_pointer *p, uint32_t a, int32_t v) { out("discrete %u %d", a, v); }
static const struct wl_pointer_listener p_l = { p_enter, p_leave, p_motion, p_button, p_axis,
                                                p_frame, p_axis_source, p_axis_stop, p_axis_discrete };

static void t_down(void *d, struct wl_touch *t, uint32_t s, uint32_t tm, struct wl_surface *u, int32_t id, wl_fixed_t x, wl_fixed_t y) { out("touch-down %d", id); }
static void t_up(void *d, struct wl_touch *t, uint32_t s, uint32_t tm, int32_t id) { out("touch-up %d", id); }
static void t_motion(void *d, struct wl_touch *t, uint32_t tm, int32_t id, wl_fixed_t x, wl_fixed_t y) {}
static void t_frame(void *d, struct wl_touch *t) {}
static void t_cancel(void *d, struct wl_touch *t) { out("touch-cancel"); }
static const struct wl_touch_listener t_l = { t_down, t_up, t_motion, t_frame, t_cancel };

static void k_keymap(void *d, struct wl_keyboard *k, uint32_t f, int32_t fd, uint32_t size) { close(fd); out("keymap"); }
static void k_enter(void *d, struct wl_keyboard *k, uint32_t s, struct wl_surface *u, struct wl_array *a) { out("focus"); }
static void k_leave(void *d, struct wl_keyboard *k, uint32_t s, struct wl_surface *u) {}
static void k_key(void *d, struct wl_keyboard *k, uint32_t s, uint32_t t, uint32_t key, uint32_t st) { out("key %u %u", key, st); }
static void k_mods(void *d, struct wl_keyboard *k, uint32_t s, uint32_t dep, uint32_t lat, uint32_t lock, uint32_t grp)
{
	out("mods %u %u", dep, lock);
}
static void k_repeat(void *d, struct wl_keyboard *k, int32_t rate, int32_t delay) { out("repeat %d %d", rate, delay); }
static const struct wl_keyboard_listener k_l = { k_keymap, k_enter, k_leave, k_key, k_mods, k_repeat };

/* druga klawiatura tego samego programu (jak w Firefoksie), usuwana po klawiszu B: "key2 kod stan" */
static struct wl_keyboard *kb2;
static void k2_keymap(void *d, struct wl_keyboard *k, uint32_t f, int32_t fd, uint32_t size) { close(fd); }
static void k2_mods(void *d, struct wl_keyboard *k, uint32_t s, uint32_t dep, uint32_t lat, uint32_t lock, uint32_t grp) {}
static void k2_repeat(void *d, struct wl_keyboard *k, int32_t rate, int32_t delay) {}
static void k2_enter(void *d, struct wl_keyboard *k, uint32_t s, struct wl_surface *u, struct wl_array *a) {}
static void k2_key(void *d, struct wl_keyboard *k, uint32_t s, uint32_t t, uint32_t key, uint32_t st)
{
	out("key2 %u %u", key, st);
	if (key == 48 && !st) { wl_keyboard_release(kb2); kb2 = NULL; }
}
static const struct wl_keyboard_listener k2_l = { k2_keymap, k2_enter, k_leave, k2_key, k2_mods, k2_repeat };

static void rel_motion(void *d, struct zwp_relative_pointer_v1 *r, uint32_t hi, uint32_t lo,
                       wl_fixed_t dx, wl_fixed_t dy, wl_fixed_t udx, wl_fixed_t udy)
{
	out("rel %.1f %.1f %.1f %.1f", wl_fixed_to_double(dx), wl_fixed_to_double(dy),
	    wl_fixed_to_double(udx), wl_fixed_to_double(udy));
}
static const struct zwp_relative_pointer_v1_listener rel_l = { rel_motion };

static void sw_begin(void *d, struct zwp_pointer_gesture_swipe_v1 *g, uint32_t s, uint32_t t, struct wl_surface *u, uint32_t n) { out("swipe-begin %u", n); }
static void sw_update(void *d, struct zwp_pointer_gesture_swipe_v1 *g, uint32_t t, wl_fixed_t dx, wl_fixed_t dy) { out("swipe %.1f %.1f", wl_fixed_to_double(dx), wl_fixed_to_double(dy)); }
static void sw_end(void *d, struct zwp_pointer_gesture_swipe_v1 *g, uint32_t s, uint32_t t, int32_t c) { out("swipe-end %d", c); }
static const struct zwp_pointer_gesture_swipe_v1_listener sw_l = { sw_begin, sw_update, sw_end };
static void pn_begin(void *d, struct zwp_pointer_gesture_pinch_v1 *g, uint32_t s, uint32_t t, struct wl_surface *u, uint32_t n) { out("pinch-begin %u", n); }
static void pn_update(void *d, struct zwp_pointer_gesture_pinch_v1 *g, uint32_t t, wl_fixed_t dx, wl_fixed_t dy, wl_fixed_t sc, wl_fixed_t rot) { out("pinch %.2f %.1f", wl_fixed_to_double(sc), wl_fixed_to_double(rot)); }
static void pn_end(void *d, struct zwp_pointer_gesture_pinch_v1 *g, uint32_t s, uint32_t t, int32_t c) { out("pinch-end %d", c); }
static const struct zwp_pointer_gesture_pinch_v1_listener pn_l = { pn_begin, pn_update, pn_end };
static void hd_begin(void *d, struct zwp_pointer_gesture_hold_v1 *g, uint32_t s, uint32_t t, struct wl_surface *u, uint32_t n) { out("hold-begin %u", n); }
static void hd_end(void *d, struct zwp_pointer_gesture_hold_v1 *g, uint32_t s, uint32_t t, int32_t c) { out("hold-end %d", c); }
static const struct zwp_pointer_gesture_hold_v1_listener hd_l = { hd_begin, hd_end };

static void lk_locked(void *d, struct zwp_locked_pointer_v1 *l) { out("locked"); }
static void lk_unlocked(void *d, struct zwp_locked_pointer_v1 *l) { out("unlocked"); }
static const struct zwp_locked_pointer_v1_listener lk_l = { lk_locked, lk_unlocked };

static void cf_confined(void *d, struct zwp_confined_pointer_v1 *c) { out("confined"); }
static void cf_unconfined(void *d, struct zwp_confined_pointer_v1 *c) { out("unconfined"); }
static const struct zwp_confined_pointer_v1_listener cf_l = { cf_confined, cf_unconfined };

static struct wl_buffer *make_buffer(void)
{
	int stride = W * 4, size = stride * H;
	int fd = memfd_create("pointer-test", 0);
	if (fd < 0 || ftruncate(fd, size) < 0) return NULL;
	uint32_t *px = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	if (px == MAP_FAILED) return NULL;
	for (int i = 0; i < W * H; ++i) px[i] = 0xff305080;
	struct wl_shm_pool *pool = wl_shm_create_pool(shm, fd, size);
	struct wl_buffer *b = wl_shm_pool_create_buffer(pool, 0, W, H, stride, WL_SHM_FORMAT_XRGB8888);
	wl_shm_pool_destroy(pool);
	close(fd);
	return b;
}

int main(int argc, char **argv)
{
	const int free_ptr = argc > 1 && !strcmp(argv[1], "free");
	const int confine = argc > 1 && !strcmp(argv[1], "confine");
	const char *title = argc > 2 ? argv[2] : "pointer-test";
	int seconds = argc > 3 ? atoi(argv[3]) : 60;
	const int hint = argc > 4 && !strcmp(argv[4], "hint");
	struct wl_display *dpy = wl_display_connect(NULL);
	if (!dpy) { fprintf(stderr, "brak połączenia Wayland\n"); return 1; }
	struct wl_registry *reg = wl_display_get_registry(dpy);
	wl_registry_add_listener(reg, &reg_l, NULL);
	wl_display_roundtrip(dpy);
	if (!comp || !shm || !wm || !seat) { fprintf(stderr, "brak wl_compositor/wl_shm/xdg_wm_base/wl_seat\n"); return 1; }
	if (!constraints || !rel_mgr) { fprintf(stderr, "brak zwp_pointer_constraints_v1/zwp_relative_pointer_manager_v1\n"); return 2; }
	xdg_wm_base_add_listener(wm, &wm_l, NULL);

	struct wl_pointer *pointer = wl_seat_get_pointer(seat);
	wl_pointer_add_listener(pointer, &p_l, NULL);
	struct zwp_relative_pointer_v1 *rel = zwp_relative_pointer_manager_v1_get_relative_pointer(rel_mgr, pointer);
	zwp_relative_pointer_v1_add_listener(rel, &rel_l, NULL);

	if (gestures) {
		zwp_pointer_gesture_swipe_v1_add_listener(zwp_pointer_gestures_v1_get_swipe_gesture(gestures, pointer), &sw_l, NULL);
		zwp_pointer_gesture_pinch_v1_add_listener(zwp_pointer_gestures_v1_get_pinch_gesture(gestures, pointer), &pn_l, NULL);
		if (zwp_pointer_gestures_v1_get_version(gestures) >= 3)
			zwp_pointer_gesture_hold_v1_add_listener(zwp_pointer_gestures_v1_get_hold_gesture(gestures, pointer), &hd_l, NULL);
	}

	wl_keyboard_add_listener(wl_seat_get_keyboard(seat), &k_l, NULL);
	wl_touch_add_listener(wl_seat_get_touch(seat), &t_l, NULL);
	if (getenv("KAFEL_TEST_KEYBOARDS")) { kb2 = wl_seat_get_keyboard(seat); wl_keyboard_add_listener(kb2, &k2_l, NULL); }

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
	if (free_ptr) {
		/* bez ograniczeń: tylko zdarzenia myszy i klawiatury */
	} else if (confine) {
		struct zwp_confined_pointer_v1 *c = zwp_pointer_constraints_v1_confine_pointer(
			constraints, surf, pointer, NULL, ZWP_POINTER_CONSTRAINTS_V1_LIFETIME_PERSISTENT);
		zwp_confined_pointer_v1_add_listener(c, &cf_l, NULL);
	} else {
		struct zwp_locked_pointer_v1 *l = zwp_pointer_constraints_v1_lock_pointer(
			constraints, surf, pointer, NULL, ZWP_POINTER_CONSTRAINTS_V1_LIFETIME_PERSISTENT);
		zwp_locked_pointer_v1_add_listener(l, &lk_l, NULL);
		if (hint) zwp_locked_pointer_v1_set_cursor_position_hint(l, wl_fixed_from_int(40), wl_fixed_from_int(30));
	}
	wl_surface_commit(surf);
	wl_display_flush(dpy);
	out("ready");

	time_t end = time(NULL) + seconds;
	struct pollfd pfd = { wl_display_get_fd(dpy), POLLIN, 0 };
	while (time(NULL) < end) {
		wl_display_flush(dpy);
		if (poll(&pfd, 1, 200) > 0 && wl_display_dispatch(dpy) < 0) return 1;
	}
	return 0;
}
