/* Narzędzie testowe bezpośredniego wyświetlania: okno na pełnym ekranie z buforami dmabuf (udmabuf, układ liniowy).
 * Użycie: kafel-scanout-test TYTUŁ [XR24|AR24|XB24] [RRGGBB] [klatki, 0 = bez końca] [opaque] [half]
 *   buf=SZERxWYS – rozmiar bufora, dst=X,Y,SZER,WYS – film w podpowierzchni (wp_viewport skaluje) nad tłem bg=RRGGBB
 *   NV12 – kolor przeliczony na BT.709 w zakresie ograniczonym (bufor poniżej 720 linii: BT.601)
 *   async – zamiana obrazu bez czekania na odświeżenie (wp_tearing_control_v1)
 *   opaque – AR24 z podanym obszarem nieprzezroczystym, half – bufor o połowie wysokości ekranu
 * Rysuje jednolity kolor, a w lewym górnym rogu pasek zmienny co klatkę. Wyjście: feedback (tranche „scanout”),
 * na końcu „summary klatki=… fps=… brak_bufora=…” (brak_bufora: wywołanie frame bez wolnego bufora). */
#define _GNU_SOURCE
#include <drm_fourcc.h>
#include <fcntl.h>
#include <linux/udmabuf.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
#include <wayland-client.h>
#include "xdg-shell-client-protocol.h"
#include "linux-dmabuf-v1-client-protocol.h"
#include "viewporter-client-protocol.h"
#include "tearing-control-v1-client-protocol.h"

static struct wl_compositor *comp;
static struct wl_subcompositor *subcomp;
static struct wl_shm *shm;
static struct wp_viewporter *viewporter;
static struct wp_tearing_control_manager_v1 *tearm;
static int async;
static struct xdg_wm_base *wm;
static struct zwp_linux_dmabuf_v1 *dmabuf;
static struct wl_surface *surf;
static int BW, BH, dst[4], bg;
static int W, H, configured, frames, limit, missed, half, opaque, waiting;
static uint32_t format = DRM_FORMAT_XRGB8888, color = 0xff0000;
static struct timespec t0;
static struct buf { struct wl_buffer *wl; uint32_t *px; int stride, busy; } bufs[4];

static void reg_global(void *d, struct wl_registry *r, uint32_t name, const char *iface, uint32_t ver)
{
	if (!strcmp(iface, "wl_compositor")) comp = wl_registry_bind(r, name, &wl_compositor_interface, 4);
	else if (!strcmp(iface, "wl_subcompositor")) subcomp = wl_registry_bind(r, name, &wl_subcompositor_interface, 1);
	else if (!strcmp(iface, "wl_shm")) shm = wl_registry_bind(r, name, &wl_shm_interface, 1);
	else if (!strcmp(iface, "wp_tearing_control_manager_v1")) tearm = wl_registry_bind(r, name, &wp_tearing_control_manager_v1_interface, 1);
	else if (!strcmp(iface, "wp_viewporter")) viewporter = wl_registry_bind(r, name, &wp_viewporter_interface, 1);
	else if (!strcmp(iface, "xdg_wm_base")) wm = wl_registry_bind(r, name, &xdg_wm_base_interface, 1);
	else if (!strcmp(iface, "zwp_linux_dmabuf_v1")) dmabuf = wl_registry_bind(r, name, &zwp_linux_dmabuf_v1_interface, 4);
}
static void reg_remove(void *d, struct wl_registry *r, uint32_t n) {}
static const struct wl_registry_listener reg_l = { reg_global, reg_remove };
static void wm_ping(void *d, struct xdg_wm_base *b, uint32_t serial) { xdg_wm_base_pong(b, serial); }
static const struct xdg_wm_base_listener wm_l = { wm_ping };
static void xs_configure(void *d, struct xdg_surface *s, uint32_t serial) { xdg_surface_ack_configure(s, serial); configured = 1; }
static const struct xdg_surface_listener xs_l = { xs_configure };
static void tl_configure(void *d, struct xdg_toplevel *t, int32_t w, int32_t h, struct wl_array *st) { if (w > 0 && !W) { W = w; H = h; } }
static void tl_close(void *d, struct xdg_toplevel *t) { exit(0); }
static const struct xdg_toplevel_listener tl_l = { tl_configure, tl_close };

/* feedback */
static int tranches, scanout, formats;
static void fb_done(void *d, struct zwp_linux_dmabuf_feedback_v1 *f)
{
	printf("feedback tranche=%d scanout=%d formaty=%d\n", tranches, scanout, formats);
	fflush(stdout);
	tranches = scanout = formats = 0;
}
static void fb_table(void *d, struct zwp_linux_dmabuf_feedback_v1 *f, int32_t fd, uint32_t size) { close(fd); }
static void fb_main(void *d, struct zwp_linux_dmabuf_feedback_v1 *f, struct wl_array *a) {}
static void fb_tdone(void *d, struct zwp_linux_dmabuf_feedback_v1 *f) { tranches++; }
static void fb_target(void *d, struct zwp_linux_dmabuf_feedback_v1 *f, struct wl_array *a) {}
static void fb_formats(void *d, struct zwp_linux_dmabuf_feedback_v1 *f, struct wl_array *a) { if (!tranches) formats = a->size / 2; }
static void fb_flags(void *d, struct zwp_linux_dmabuf_feedback_v1 *f, uint32_t flags) { if (flags & 1) scanout++; }
static const struct zwp_linux_dmabuf_feedback_v1_listener fb_l = { fb_done, fb_table, fb_main, fb_tdone, fb_target, fb_formats, fb_flags };

static void draw(void);
static void buf_release(void *d, struct wl_buffer *b)
{
	((struct buf *)d)->busy = 0;
	if (waiting) { waiting = 0; draw(); }
}
static const struct wl_buffer_listener buf_l = { buf_release };

static void create(struct buf *b)
{
	const int nv12 = format == DRM_FORMAT_NV12, h = BH;
	b->stride = (BW * (nv12 ? 1 : 4) + 255) & ~255;
	const size_t size = ((size_t)b->stride * h * (nv12 ? 3 : 2) / 2 + 4095) & ~4095UL;
	int mem = memfd_create("scanout", MFD_ALLOW_SEALING | MFD_CLOEXEC), dev = open("/dev/udmabuf", O_RDWR | O_CLOEXEC);
	if (mem < 0 || dev < 0 || ftruncate(mem, size) || fcntl(mem, F_ADD_SEALS, F_SEAL_SHRINK)) { perror("udmabuf"); exit(1); }
	struct udmabuf_create c = { .memfd = mem, .flags = UDMABUF_FLAGS_CLOEXEC, .offset = 0, .size = size };
	const int fd = ioctl(dev, UDMABUF_CREATE, &c);
	if (fd < 0) { perror("UDMABUF_CREATE"); exit(1); }
	b->px = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, mem, 0);
	uint32_t c32 = color;
	if (format == DRM_FORMAT_XBGR8888) c32 = (color & 0xff00) | (color >> 16) | (color & 0xff) << 16;
	if (nv12) {
		const double r = (color >> 16) / 255.0, g = (color >> 8 & 255) / 255.0, bl = (color & 255) / 255.0;
		const double kr = BH < 720 ? 0.299 : 0.2126, kb = BH < 720 ? 0.114 : 0.0722, l = kr * r + (1 - kr - kb) * g + kb * bl;
		memset(b->px, (int)(16 + 219 * l + 0.5), (size_t)b->stride * h);
		unsigned char *c = (unsigned char *)b->px + (size_t)b->stride * h;
		for (size_t i = 0; i < (size_t)b->stride * h / 2; i += 2) {
			c[i] = (int)(128 + 224 * (bl - l) / (2 * (1 - kb)) + 0.5);
			c[i + 1] = (int)(128 + 224 * (r - l) / (2 * (1 - kr)) + 0.5);
		}
	} else
		for (size_t i = 0; i < size / 4; ++i) b->px[i] = 0xff000000 | c32;
	struct zwp_linux_buffer_params_v1 *p = zwp_linux_dmabuf_v1_create_params(dmabuf);
	zwp_linux_buffer_params_v1_add(p, fd, 0, 0, b->stride, 0, 0);
	if (nv12) zwp_linux_buffer_params_v1_add(p, fd, 1, b->stride * h, b->stride, 0, 0);
	b->wl = zwp_linux_buffer_params_v1_create_immed(p, BW, h, format, 0);
	zwp_linux_buffer_params_v1_destroy(p);
	wl_buffer_add_listener(b->wl, &buf_l, b);
	close(fd); close(mem); close(dev);
}

static void finish(int sig)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	const double s = (t.tv_sec - t0.tv_sec) + (t.tv_nsec - t0.tv_nsec) / 1e9;
	printf("summary klatki=%d fps=%.1f brak_bufora=%d\n", frames, frames / s, missed);
	fflush(stdout);
	_exit(0);
}

static void frame_done(void *d, struct wl_callback *cb, uint32_t t) { wl_callback_destroy(cb); draw(); }
static const struct wl_callback_listener frame_l = { frame_done };
static void draw(void)
{
	struct buf *b = NULL;
	for (int i = 0; i < 4 && !b; ++i) if (!bufs[i].busy) b = &bufs[i];
	if (!b) { missed++; waiting = 1; return; }
	for (int y = 0; y < 8; ++y)
		for (int x = 0; x < (format == DRM_FORMAT_NV12 ? 16 : 64); ++x) b->px[y * b->stride / 4 + x] = 0xff000000 | (frames * 0x010307 & 0xffffff);
	b->busy = 1;
	wl_surface_attach(surf, b->wl, 0, 0);
	wl_surface_damage_buffer(surf, 0, 0, BW, BH);
	wl_callback_add_listener(wl_surface_frame(surf), &frame_l, NULL);
	wl_surface_commit(surf);
	if (++frames == limit) finish(0);
}

int main(int argc, char **argv)
{
	for (int i = 2; i < argc; ++i) {
		if (!strcmp(argv[i], "opaque")) opaque = 1;
		else if (!strcmp(argv[i], "half")) half = 1;
		else if (!strcmp(argv[i], "async")) async = 1;
		else if (sscanf(argv[i], "buf=%dx%d", &BW, &BH) == 2) {}
		else if (sscanf(argv[i], "dst=%d,%d,%d,%d", &dst[0], &dst[1], &dst[2], &dst[3]) == 4) {}
		else if (sscanf(argv[i], "bg=%x", (unsigned *)&bg) == 1) {}
		else if (i == 2) format = fourcc_code(argv[i][0], argv[i][1], argv[i][2], argv[i][3]);
		else if (i == 3) color = strtoul(argv[i], NULL, 16);
		else if (i == 4) limit = atoi(argv[i]);
	}
	struct wl_display *dpy = wl_display_connect(NULL);
	if (!dpy) { fprintf(stderr, "brak kompozytora\n"); return 1; }
	struct wl_registry *reg = wl_display_get_registry(dpy);
	wl_registry_add_listener(reg, &reg_l, NULL);
	wl_display_roundtrip(dpy);
	if (!comp || !wm || !dmabuf) { fprintf(stderr, "brak protokołu\n"); return 2; }
	xdg_wm_base_add_listener(wm, &wm_l, NULL);
	surf = wl_compositor_create_surface(comp);
	struct xdg_surface *xs = xdg_wm_base_get_xdg_surface(wm, surf);
	xdg_surface_add_listener(xs, &xs_l, NULL);
	struct xdg_toplevel *tl = xdg_surface_get_toplevel(xs);
	xdg_toplevel_add_listener(tl, &tl_l, NULL);
	xdg_toplevel_set_title(tl, argc > 1 ? argv[1] : "scanout");
	xdg_toplevel_set_app_id(tl, "kafel-scanout-test");
	xdg_toplevel_set_fullscreen(tl, NULL);
	struct zwp_linux_dmabuf_feedback_v1 *fb = zwp_linux_dmabuf_v1_get_surface_feedback(dmabuf, surf);
	zwp_linux_dmabuf_feedback_v1_add_listener(fb, &fb_l, NULL);
	wl_surface_commit(surf);
	while ((!configured || !W) && wl_display_dispatch(dpy) >= 0) {}
	if (!BW) { BW = W; BH = half ? H / 2 : H; }
	struct wl_surface *top = surf;
	if (dst[2]) {
		/* tło: piksel z wl_shm rozciągnięty na cały ekran, film w podpowierzchni */
		int fd = memfd_create("tlo", MFD_CLOEXEC);
		uint32_t px = 0xff000000 | bg;
		if (write(fd, &px, 4) != 4) return 1;
		struct wl_shm_pool *pool = wl_shm_create_pool(shm, fd, 4);
		surf = wl_compositor_create_surface(comp);
		struct wl_subsurface *sub = wl_subcompositor_get_subsurface(subcomp, surf, top);
		wl_subsurface_set_desync(sub);
		wl_subsurface_set_position(sub, dst[0], dst[1]);
		wp_viewport_set_destination(wp_viewporter_get_viewport(viewporter, surf), dst[2], dst[3]);
		wp_viewport_set_destination(wp_viewporter_get_viewport(viewporter, top), W, H);
		wl_surface_attach(top, wl_shm_pool_create_buffer(pool, 0, 1, 1, 4, WL_SHM_FORMAT_ARGB8888), 0, 0);
		wl_surface_damage_buffer(top, 0, 0, 1, 1);
		wl_surface_commit(top);
	}
	if (async) {
		if (!tearm) { fprintf(stderr, "brak wp_tearing_control_manager_v1\n"); return 2; }
		wp_tearing_control_v1_set_presentation_hint(wp_tearing_control_manager_v1_get_tearing_control(tearm, surf), WP_TEARING_CONTROL_V1_PRESENTATION_HINT_ASYNC);
	}
	if (opaque) {
		struct wl_region *r = wl_compositor_create_region(comp);
		wl_region_add(r, 0, 0, W, H);
		wl_surface_set_opaque_region(surf, r);
	}
	for (int i = 0; i < 4; ++i) create(&bufs[i]);
	signal(SIGTERM, finish);
	signal(SIGINT, finish);
	clock_gettime(CLOCK_MONOTONIC, &t0);
	draw();
	while (wl_display_dispatch(dpy) >= 0) {}
	fprintf(stderr, "koniec połączenia: %d\n", wl_display_get_error(dpy));
	return 1;
}
