/* Narzędzie testowe: okno xdg_toplevel z buforem jednopikselowym (wp_single_pixel_buffer_manager_v1) rozciągniętym
 * przez wp_viewporter – jak tło w odtwarzaczu. Po 2 s kolor zmienia się na drugi (nowy bufor).
 * Użycie: kafel-pixel-test [tytuł] [sekundy] [RRGGBBAA] [RRGGBBAA]   (domyślnie czerwony, potem niebieski)
 * Na wyjściu: "ready", "changed". Kod wyjścia: 2 = brak protokołu, 1 = błąd. */
#define _GNU_SOURCE
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <wayland-client.h>
#include "xdg-shell-client-protocol.h"
#include "viewporter-client-protocol.h"
#include "single-pixel-buffer-v1-client-protocol.h"

static struct wl_compositor *comp;
static struct xdg_wm_base *wm;
static struct wp_viewporter *viewporter;
static struct wp_single_pixel_buffer_manager_v1 *spb;
static int configured;

static void reg_global(void *d, struct wl_registry *r, uint32_t name, const char *iface, uint32_t ver)
{
	if (!strcmp(iface, "wl_compositor")) comp = wl_registry_bind(r, name, &wl_compositor_interface, 4);
	else if (!strcmp(iface, "xdg_wm_base")) wm = wl_registry_bind(r, name, &xdg_wm_base_interface, 1);
	else if (!strcmp(iface, "wp_viewporter")) viewporter = wl_registry_bind(r, name, &wp_viewporter_interface, 1);
	else if (!strcmp(iface, "wp_single_pixel_buffer_manager_v1"))
		spb = wl_registry_bind(r, name, &wp_single_pixel_buffer_manager_v1_interface, 1);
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

/* RRGGBBAA (premnożone) → bufor */
static struct wl_buffer *pixel(const char *hex)
{
	unsigned long v = strtoul(hex, NULL, 16);
	uint32_t c[4] = { (v >> 24) & 0xff, (v >> 16) & 0xff, (v >> 8) & 0xff, v & 0xff };
	for (int i = 0; i < 4; ++i) c[i] = c[i] * 0x01010101u;     /* 0xff → 0xffffffff */
	return wp_single_pixel_buffer_manager_v1_create_u32_rgba_buffer(spb, c[0], c[1], c[2], c[3]);
}

int main(int argc, char **argv)
{
	const char *title = argc > 1 ? argv[1] : "pixel-test";
	int seconds = argc > 2 ? atoi(argv[2]) : 30;
	const char *first = argc > 3 ? argv[3] : "ff0000ff";
	const char *second = argc > 4 ? argv[4] : "0000ffff";
	struct wl_display *dpy = wl_display_connect(NULL);
	if (!dpy) { fprintf(stderr, "brak połączenia Wayland\n"); return 1; }
	struct wl_registry *reg = wl_display_get_registry(dpy);
	wl_registry_add_listener(reg, &reg_l, NULL);
	wl_display_roundtrip(dpy);
	if (!comp || !wm || !viewporter) { fprintf(stderr, "brak wl_compositor/xdg_wm_base/wp_viewporter\n"); return 1; }
	if (!spb) { fprintf(stderr, "brak wp_single_pixel_buffer_manager_v1\n"); return 2; }
	xdg_wm_base_add_listener(wm, &wm_l, NULL);

	struct wl_surface *surf = wl_compositor_create_surface(comp);
	struct wp_viewport *vp = wp_viewporter_get_viewport(viewporter, surf);
	struct xdg_surface *xs = xdg_wm_base_get_xdg_surface(wm, surf);
	xdg_surface_add_listener(xs, &xs_l, NULL);
	struct xdg_toplevel *tl = xdg_surface_get_toplevel(xs);
	xdg_toplevel_add_listener(tl, &tl_l, NULL);
	xdg_toplevel_set_title(tl, title);
	xdg_toplevel_set_app_id(tl, title);
	wl_surface_commit(surf);
	while (!configured && wl_display_dispatch(dpy) >= 0) {}

	wp_viewport_set_destination(vp, 300, 200);
	wl_surface_attach(surf, pixel(first), 0, 0);
	wl_surface_damage(surf, 0, 0, 300, 200);
	wl_surface_commit(surf);
	wl_display_roundtrip(dpy);
	printf("ready\n");
	fflush(stdout);

	time_t start = time(NULL), end = start + seconds;
	int changed = 0;
	struct pollfd pfd = { wl_display_get_fd(dpy), POLLIN, 0 };
	while (time(NULL) < end) {
		if (!changed && time(NULL) >= start + 2) {
			wl_surface_attach(surf, pixel(second), 0, 0);
			wl_surface_damage(surf, 0, 0, 300, 200);
			wl_surface_commit(surf);
			wl_display_roundtrip(dpy);
			printf("changed\n");
			fflush(stdout);
			changed = 1;
		}
		wl_display_flush(dpy);
		if (poll(&pfd, 1, 200) > 0 && wl_display_dispatch(dpy) < 0) return 1;
	}
	return 0;
}
