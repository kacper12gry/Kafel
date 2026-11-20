/* Narzędzie testowe: okno xdg_toplevel (szare, wl_shm) z zwp_idle_inhibitor_v1 – jak odtwarzacz wideo.
 * Użycie: kafel-idle-inhibit-test [tytuł] [sekundy] [minimalizuj_po_s]
 *   (domyślnie 30 s; inhibitor tworzony zaraz po zmapowaniu; opcjonalnie xdg_toplevel.set_minimized po czasie)
 * Kod wyjścia: 0 = okno i inhibitor utworzone, 2 = brak zwp_idle_inhibit_manager_v1, 1 = błąd. */
#define _GNU_SOURCE
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
#include <wayland-client.h>
#include "xdg-shell-client-protocol.h"
#include "idle-inhibit-unstable-v1-client-protocol.h"

static struct wl_compositor *comp;
static struct wl_shm *shm;
static struct xdg_wm_base *wm;
static struct zwp_idle_inhibit_manager_v1 *inh_mgr;
static int W = 320, H = 200, configured;

static void reg_global(void *d, struct wl_registry *r, uint32_t name, const char *iface, uint32_t ver)
{
	if (!strcmp(iface, "wl_compositor")) comp = wl_registry_bind(r, name, &wl_compositor_interface, 4);
	else if (!strcmp(iface, "wl_shm")) shm = wl_registry_bind(r, name, &wl_shm_interface, 1);
	else if (!strcmp(iface, "xdg_wm_base")) wm = wl_registry_bind(r, name, &xdg_wm_base_interface, 1);
	else if (!strcmp(iface, "zwp_idle_inhibit_manager_v1"))
		inh_mgr = wl_registry_bind(r, name, &zwp_idle_inhibit_manager_v1_interface, 1);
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

static struct wl_buffer *make_buffer(void)
{
	int stride = W * 4, size = stride * H;
	int fd = memfd_create("idle-test", 0);
	if (fd < 0 || ftruncate(fd, size) < 0) return NULL;
	void *p = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	if (p == MAP_FAILED) return NULL;
	memset(p, 0x80, size);
	struct wl_shm_pool *pool = wl_shm_create_pool(shm, fd, size);
	struct wl_buffer *b = wl_shm_pool_create_buffer(pool, 0, W, H, stride, WL_SHM_FORMAT_XRGB8888);
	wl_shm_pool_destroy(pool);
	close(fd);
	return b;
}

int main(int argc, char **argv)
{
	const char *title = argc > 1 ? argv[1] : "idle-inhibit-test";
	int seconds = argc > 2 ? atoi(argv[2]) : 30;
	int minimize_after = argc > 3 ? atoi(argv[3]) : -1;
	struct wl_display *dpy = wl_display_connect(NULL);
	if (!dpy) { fprintf(stderr, "brak połączenia Wayland\n"); return 1; }
	struct wl_registry *reg = wl_display_get_registry(dpy);
	wl_registry_add_listener(reg, &reg_l, NULL);
	wl_display_roundtrip(dpy);
	if (!comp || !shm || !wm) { fprintf(stderr, "brak wl_compositor/wl_shm/xdg_wm_base\n"); return 1; }
	if (!inh_mgr) { fprintf(stderr, "brak zwp_idle_inhibit_manager_v1\n"); return 2; }
	xdg_wm_base_add_listener(wm, &wm_l, NULL);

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
	zwp_idle_inhibit_manager_v1_create_inhibitor(inh_mgr, surf);
	wl_display_flush(dpy);
	printf("okno i inhibitor utworzone\n");
	fflush(stdout);

	time_t start = time(NULL), end = start + seconds;
	struct pollfd pfd = { wl_display_get_fd(dpy), POLLIN, 0 };
	while (time(NULL) < end) {
		if (minimize_after >= 0 && time(NULL) >= start + minimize_after) {
			xdg_toplevel_set_minimized(tl);
			minimize_after = -1;
			printf("minimalizacja\n");
			fflush(stdout);
		}
		wl_display_flush(dpy);
		if (poll(&pfd, 1, 200) > 0 && wl_display_dispatch(dpy) < 0) return 1;
	}
	return 0;
}
