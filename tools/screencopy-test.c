/* Narzędzie testowe: przechwytuje obraz wyjścia przez zwlr_screencopy_manager_v1 i zapisuje PPM.
 * Użycie: kafel-screencopy-test WYJŚCIE.ppm [liczba_klatek] [damage]
 * Kod wyjścia: 0 = zapisano, 2 = serwer odmówił (failed), 1 = błąd. */
#define _GNU_SOURCE
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>
#include <wayland-client.h>
#include "wlr-screencopy-unstable-v1-client-protocol.h"

static struct wl_shm *shm;
static struct wl_output *output;
static struct zwlr_screencopy_manager_v1 *mgr;
static uint32_t fmt, W, H, STRIDE;
static void *data;
static struct wl_buffer *buffer;
static int done, failed, frames_left = 1, use_damage;
static const char *outpath;

static void reg_global(void *d, struct wl_registry *r, uint32_t name, const char *iface, uint32_t ver)
{
	if (!strcmp(iface, "wl_shm")) shm = wl_registry_bind(r, name, &wl_shm_interface, 1);
	else if (!strcmp(iface, "wl_output") && !output) output = wl_registry_bind(r, name, &wl_output_interface, 1);
	else if (!strcmp(iface, "zwlr_screencopy_manager_v1"))
		mgr = wl_registry_bind(r, name, &zwlr_screencopy_manager_v1_interface, ver < 3 ? ver : 3);
}
static void reg_remove(void *d, struct wl_registry *r, uint32_t n) {}
static const struct wl_registry_listener reg_l = { reg_global, reg_remove };

static void f_buffer(void *d, struct zwlr_screencopy_frame_v1 *f, uint32_t format, uint32_t w, uint32_t h, uint32_t stride)
{
	fmt = format; W = w; H = h; STRIDE = stride;
}
static void make_buffer(struct zwlr_screencopy_frame_v1 *f)
{
	if (!buffer) {
		int fd = memfd_create("sc", 0);
		if (fd < 0 || ftruncate(fd, (off_t)STRIDE * H) < 0) exit(1);
		data = mmap(NULL, (size_t)STRIDE * H, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
		struct wl_shm_pool *pool = wl_shm_create_pool(shm, fd, STRIDE * H);
		buffer = wl_shm_pool_create_buffer(pool, 0, W, H, STRIDE, fmt);
		wl_shm_pool_destroy(pool);
		close(fd);
	}
	if (use_damage) zwlr_screencopy_frame_v1_copy_with_damage(f, buffer);
	else zwlr_screencopy_frame_v1_copy(f, buffer);
}
static void f_flags(void *d, struct zwlr_screencopy_frame_v1 *f, uint32_t fl) {}
static void f_ready(void *d, struct zwlr_screencopy_frame_v1 *f, uint32_t a, uint32_t b, uint32_t c) { done = 1; }
static void f_failed(void *d, struct zwlr_screencopy_frame_v1 *f) { failed = 1; }
static void f_damage(void *d, struct zwlr_screencopy_frame_v1 *f, uint32_t x, uint32_t y, uint32_t w, uint32_t h) {}
static void f_dmabuf(void *d, struct zwlr_screencopy_frame_v1 *f, uint32_t fo, uint32_t w, uint32_t h) {}
static void f_buffer_done(void *d, struct zwlr_screencopy_frame_v1 *f) { make_buffer(f); }
static const struct zwlr_screencopy_frame_v1_listener frame_l = {
	f_buffer, f_flags, f_ready, f_failed, f_damage, f_dmabuf, f_buffer_done };

int main(int argc, char **argv)
{
	if (argc < 2) return 1;
	outpath = argv[1];
	if (argc > 2) frames_left = atoi(argv[2]);
	if (argc > 3) use_damage = 1;
	struct wl_display *dpy = wl_display_connect(NULL);
	if (!dpy) { fprintf(stderr, "brak połączenia z Waylandem\n"); return 1; }
	struct wl_registry *reg = wl_display_get_registry(dpy);
	wl_registry_add_listener(reg, &reg_l, NULL);
	wl_display_roundtrip(dpy);
	if (!shm || !output || !mgr) { fprintf(stderr, "brak wl_shm/wl_output/zwlr_screencopy_manager_v1\n"); return 1; }

	while (frames_left-- > 0) {
		done = failed = 0;
		struct zwlr_screencopy_frame_v1 *f = zwlr_screencopy_manager_v1_capture_output(mgr, 0, output);
		zwlr_screencopy_frame_v1_add_listener(f, &frame_l, NULL);
		while (!done && !failed && wl_display_dispatch(dpy) >= 0) {}
		if (failed) { fprintf(stderr, "serwer odmówił przechwycenia\n"); return 2; }
		zwlr_screencopy_frame_v1_destroy(f);
	}
	FILE *o = fopen(outpath, "wb");
	fprintf(o, "P6\n%u %u\n255\n", W, H);
	for (uint32_t y = 0; y < H; y++) {
		unsigned char *row = (unsigned char *)data + (size_t)y * STRIDE;
		for (uint32_t x = 0; x < W; x++) { fputc(row[x * 4 + 2], o); fputc(row[x * 4 + 1], o); fputc(row[x * 4], o); }
	}
	fclose(o);
	fprintf(stderr, "zapisano %ux%u (%d klatek)\n", W, H, 1);
	return 0;
}
