/* Narzędzie testowe schowka (wl_data_device) – okno xdg_toplevel, bez zewnętrznych programów (wl-clipboard).
 * Użycie:
 *   kafel-clipboard-test copy TEKST [sekundy] [secret|dwa] – kopiuje (po otrzymaniu fokusu) i kończy się po czasie,
 *                                                          źródło znika; secret = x-kde-passwordManagerHint
 *                                                          dwa = to samo źródło ustawione dwa razy (jak Firefox)
 *   kafel-clipboard-test target PLIK [sekundy] [tekst]  – okno do wklejania: zapisuje do PLIKU „start: …” (schowek
 *                                                          zastany po otrzymaniu fokusu) i „wklejono: …” po Ctrl+V
 *                                                          lub Ctrl+Shift+V; z „tekst” – także pole tekstowe
 *                                                          (zwp_text_input_v3): „tekst: …” (commit_string) i
 *                                                          „klawisz: N” (klawisze z kodem, np. Backspace = 14)
 *   kafel-clipboard-test drop|late [sekundy]             – okno, które prosi o schowek i od razu zamyka rurę (drop) albo
 *                                                          najpierw czeka na odpowiedź kompozytora, a dopiero potem czyta (late)
 *   kafel-clipboard-test tool-copy TEKST | tool-drop      – narzędzie bez okna (ext-data-control): kopiuje jednym write;
 *                                                          przerywa czytanie po 10 bajtach (jak „wl-paste | head -c 10”)
 * TEKST „@200000” = tyle bajtów (więcej, niż mieści rura). drop, late i tool-drop wypisują „odczytano N” i kończą się
 * błędem, gdy kompozytor padł albo nie odpowiada przez 5 s.
 * Kod wyjścia: 0 = w porządku, 1 = błąd. */
#define _GNU_SOURCE
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
#include <wayland-client.h>
#include "xdg-shell-client-protocol.h"
#include "text-input-unstable-v3-client-protocol.h"
#include "ext-data-control-v1-client-protocol.h"

#define MIME_UTF8 "text/plain;charset=utf-8"
#define KEY_V 47            /* evdev */
#define MOD_CTRL 4          /* maska Control w standardowej mapie xkb */

static struct wl_compositor *comp;
static struct wl_shm *shm;
static struct xdg_wm_base *wm;
static struct wl_seat *seat;
static struct wl_data_device_manager *ddm;
static struct zwp_text_input_manager_v3 *tim;
static struct zwp_text_input_v3 *ti;
static int want_text;
static struct wl_data_device *dd;
static struct wl_display *dpy;
static int configured, focused, done;
static uint32_t enter_serial, mods;
static const char *copy_text, *out_path;
static int secret, twice;
static struct wl_data_offer *selection;
static int start_written;
static struct ext_data_control_manager_v1 *dcm;
static struct ext_data_control_offer_v1 *tool_selection;

static void reg_global(void *d, struct wl_registry *r, uint32_t name, const char *iface, uint32_t ver)
{
	if (!strcmp(iface, "wl_compositor")) comp = wl_registry_bind(r, name, &wl_compositor_interface, 4);
	else if (!strcmp(iface, "wl_shm")) shm = wl_registry_bind(r, name, &wl_shm_interface, 1);
	else if (!strcmp(iface, "xdg_wm_base")) wm = wl_registry_bind(r, name, &xdg_wm_base_interface, 1);
	else if (!strcmp(iface, "wl_seat") && !seat) seat = wl_registry_bind(r, name, &wl_seat_interface, 1);
	else if (!strcmp(iface, "zwp_text_input_manager_v3")) tim = wl_registry_bind(r, name, &zwp_text_input_manager_v3_interface, 1);
	else if (!strcmp(iface, "ext_data_control_manager_v1")) dcm = wl_registry_bind(r, name, &ext_data_control_manager_v1_interface, 1);
	else if (!strcmp(iface, "wl_data_device_manager")) ddm = wl_registry_bind(r, name, &wl_data_device_manager_interface, ver < 3 ? ver : 3);
}
static void reg_remove(void *d, struct wl_registry *r, uint32_t n) {}
static const struct wl_registry_listener reg_l = { reg_global, reg_remove };

static void wm_ping(void *d, struct xdg_wm_base *b, uint32_t serial) { xdg_wm_base_pong(b, serial); }
static const struct xdg_wm_base_listener wm_l = { wm_ping };
static void xs_configure(void *d, struct xdg_surface *s, uint32_t serial) { xdg_surface_ack_configure(s, serial); configured = 1; }
static const struct xdg_surface_listener xs_l = { xs_configure };
static void tl_configure(void *d, struct xdg_toplevel *t, int32_t w, int32_t h, struct wl_array *st) {}
static void tl_close(void *d, struct xdg_toplevel *t) { done = 1; }
static const struct xdg_toplevel_listener tl_l = { tl_configure, tl_close };

/* --- odczyt schowka --- */
static void append_line(const char *prefix, const char *text)
{
	FILE *f = fopen(out_path, "a");
	if (!f) return;
	fprintf(f, "%s%s\n", prefix, text);
	fclose(f);
}

static char *receive_text(struct wl_data_offer *offer)
{
	int p[2];
	if (!offer || pipe2(p, O_CLOEXEC) < 0) return NULL;
	wl_data_offer_receive(offer, MIME_UTF8, p[1]);
	close(p[1]);
	wl_display_flush(dpy);
	size_t len = 0, cap = 256;
	char *buf = malloc(cap);
	struct pollfd pfd = { p[0], POLLIN, 0 };
	for (;;) {
		/* źródłem bywa inny program: obsługujemy też zdarzenia, żeby nie zablokować wymiany */
		if (poll(&pfd, 1, 3000) <= 0) break;
		if (len + 128 > cap) buf = realloc(buf, cap *= 2);
		ssize_t n = read(p[0], buf + len, cap - len - 1);
		if (n <= 0) break;
		len += (size_t)n;
	}
	close(p[0]);
	buf[len] = 0;
	return buf;
}

static void offer_offer(void *d, struct wl_data_offer *o, const char *mime) {}
static const struct wl_data_offer_listener offer_l = { offer_offer };

static void dd_data_offer(void *d, struct wl_data_device *dev, struct wl_data_offer *o)
{
	wl_data_offer_add_listener(o, &offer_l, NULL);
}
static void dd_enter(void *d, struct wl_data_device *dev, uint32_t s, struct wl_surface *sf, wl_fixed_t x, wl_fixed_t y, struct wl_data_offer *o) {}
static void dd_leave(void *d, struct wl_data_device *dev) {}
static void dd_motion(void *d, struct wl_data_device *dev, uint32_t t, wl_fixed_t x, wl_fixed_t y) {}
static void dd_drop(void *d, struct wl_data_device *dev) {}
static void dd_selection(void *d, struct wl_data_device *dev, struct wl_data_offer *o)
{
	if (selection && selection != o) wl_data_offer_destroy(selection);
	selection = o;
}
static const struct wl_data_device_listener dd_l = { dd_data_offer, dd_enter, dd_leave, dd_motion, dd_drop, dd_selection };

/* --- źródło (copy) --- */
static void src_target(void *d, struct wl_data_source *s, const char *mime) {}
static void src_send(void *d, struct wl_data_source *s, const char *mime, int32_t fd)
{
	if (!strcmp(mime, "x-kde-passwordManagerHint")) { (void)!write(fd, "secret", 6); }
	else { (void)!write(fd, copy_text, strlen(copy_text)); }
	close(fd);
}
static void src_cancelled(void *d, struct wl_data_source *s) { wl_data_source_destroy(s); }
static const struct wl_data_source_listener src_l = { src_target, src_send, src_cancelled };

/* --- odporność: odbiorca, który przerywa albo zwleka --- */
static void silent(int sig)
{
	static const char msg[] = "kompozytor nie odpowiada od 5 s\n";
	(void)!write(1, msg, sizeof msg - 1);
	_exit(3);
}

/* limit < 0: wszystko, 0: nic; prosi już wywołujący. Kod wyjścia programu: 0 = kompozytor działa */
static int take(int fd, long limit, int ask_first)
{
	static char buf[65536];
	long total = 0;
	signal(SIGALRM, silent);
	alarm(5);
	if (ask_first && wl_display_roundtrip(dpy) < 0) { printf("kompozytor padł\n"); return 1; }
	while (limit < 0 || total < limit) {
		const long want = limit < 0 || limit - total > (long)sizeof buf ? (long)sizeof buf : limit - total;
		const ssize_t n = read(fd, buf, (size_t)want);
		if (n <= 0) break;
		total += n;
	}
	close(fd);
	printf("odczytano %ld\n", total);
	usleep(300000);          /* zapis do zamkniętej rury zdąży się zdarzyć */
	const int ok = wl_display_roundtrip(dpy) >= 0;
	if (!ok) printf("kompozytor padł\n");
	return ok ? 0 : 1;
}

/* --- narzędzie bez okna (ext_data_control_v1) --- */
static void tool_offer_mime(void *d, struct ext_data_control_offer_v1 *o, const char *mime) {}
static const struct ext_data_control_offer_v1_listener tool_offer_l = { tool_offer_mime };
static void tool_data_offer(void *d, struct ext_data_control_device_v1 *dev, struct ext_data_control_offer_v1 *o)
{
	ext_data_control_offer_v1_add_listener(o, &tool_offer_l, NULL);
}
static void tool_selected(void *d, struct ext_data_control_device_v1 *dev, struct ext_data_control_offer_v1 *o) { tool_selection = o; }
static void tool_finished(void *d, struct ext_data_control_device_v1 *dev) {}
static void tool_primary(void *d, struct ext_data_control_device_v1 *dev, struct ext_data_control_offer_v1 *o) {}
static const struct ext_data_control_device_v1_listener tool_l = { tool_data_offer, tool_selected, tool_finished, tool_primary };
static void tool_send(void *d, struct ext_data_control_source_v1 *s, const char *mime, int32_t fd)
{
	(void)!write(fd, copy_text, strlen(copy_text));
	close(fd);
}
static void tool_cancelled(void *d, struct ext_data_control_source_v1 *s) { done = 1; }
static const struct ext_data_control_source_v1_listener tool_src_l = { tool_send, tool_cancelled };

static int run_tool(int copy)
{
	if (!dcm || !seat) { fprintf(stderr, "brak ext_data_control_manager_v1\n"); return 1; }
	struct ext_data_control_device_v1 *dev = ext_data_control_manager_v1_get_data_device(dcm, seat);
	ext_data_control_device_v1_add_listener(dev, &tool_l, NULL);
	if (wl_display_roundtrip(dpy) < 0) return 1;
	if (copy) {
		struct ext_data_control_source_v1 *src = ext_data_control_manager_v1_create_data_source(dcm);
		ext_data_control_source_v1_add_listener(src, &tool_src_l, NULL);
		ext_data_control_source_v1_offer(src, MIME_UTF8);
		ext_data_control_device_v1_set_selection(dev, src);
		signal(SIGALRM, silent);
		alarm(8);
		while (!done && wl_display_dispatch(dpy) >= 0) {}
		return done ? 0 : 1;
	}
	int p[2];
	if (!tool_selection || pipe2(p, O_CLOEXEC) < 0) { printf("pusty schowek\n"); return 1; }
	ext_data_control_offer_v1_receive(tool_selection, MIME_UTF8, p[1]);
	close(p[1]);
	wl_display_flush(dpy);
	return take(p[0], 10, 0);
}

/* --- pole tekstowe (zwp_text_input_v3) --- */
static void ti_enter(void *d, struct zwp_text_input_v3 *t, struct wl_surface *s)
{
	zwp_text_input_v3_enable(t);
	zwp_text_input_v3_set_content_type(t, ZWP_TEXT_INPUT_V3_CONTENT_HINT_NONE, ZWP_TEXT_INPUT_V3_CONTENT_PURPOSE_NORMAL);
	zwp_text_input_v3_commit(t);
}
static void ti_leave(void *d, struct zwp_text_input_v3 *t, struct wl_surface *s) { zwp_text_input_v3_disable(t); zwp_text_input_v3_commit(t); }
static void ti_preedit(void *d, struct zwp_text_input_v3 *t, const char *text, int32_t b, int32_t e) {}
static void ti_commit(void *d, struct zwp_text_input_v3 *t, const char *text) { if (text) append_line("tekst: ", text); }
static void ti_delete(void *d, struct zwp_text_input_v3 *t, uint32_t before, uint32_t after) {}
static void ti_done(void *d, struct zwp_text_input_v3 *t, uint32_t serial) {}
static const struct zwp_text_input_v3_listener ti_l = { ti_enter, ti_leave, ti_preedit, ti_commit, ti_delete, ti_done };

/* --- klawiatura --- */
static void kb_keymap(void *d, struct wl_keyboard *k, uint32_t fmt, int32_t fd, uint32_t size) { close(fd); }
static void kb_enter(void *d, struct wl_keyboard *k, uint32_t serial, struct wl_surface *s, struct wl_array *keys)
{
	focused = 1;
	enter_serial = serial;
}
static void kb_leave(void *d, struct wl_keyboard *k, uint32_t serial, struct wl_surface *s) { focused = 0; }
static void kb_key(void *d, struct wl_keyboard *k, uint32_t serial, uint32_t time, uint32_t key, uint32_t state)
{
	fprintf(stderr, "klawisz %u %s, modyfikatory %u\n", key, state ? "wciśnięty" : "puszczony", mods);
	if (want_text && out_path && state == WL_KEYBOARD_KEY_STATE_PRESSED) {
		char num[16];
		snprintf(num, sizeof num, "%u", key);
		append_line("klawisz: ", num);
	}
	if (!out_path || state != WL_KEYBOARD_KEY_STATE_PRESSED || key != KEY_V || !(mods & MOD_CTRL)) return;
	char *t = receive_text(selection);
	append_line("wklejono: ", t ? t : "");
	free(t);
}
static void kb_mods(void *d, struct wl_keyboard *k, uint32_t serial, uint32_t dep, uint32_t lat, uint32_t lock, uint32_t group)
{
	mods = dep | lat;
}
static void kb_repeat(void *d, struct wl_keyboard *k, int32_t rate, int32_t delay) {}
static const struct wl_keyboard_listener kb_l = { kb_keymap, kb_enter, kb_leave, kb_key, kb_mods, kb_repeat };

static struct wl_buffer *make_buffer(int w, int h)
{
	int stride = w * 4, size = stride * h;
	int fd = memfd_create("clip-test", 0);
	if (fd < 0 || ftruncate(fd, size) < 0) return NULL;
	void *p = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	if (p == MAP_FAILED) return NULL;
	memset(p, 0xc0, size);
	struct wl_shm_pool *pool = wl_shm_create_pool(shm, fd, size);
	struct wl_buffer *b = wl_shm_pool_create_buffer(pool, 0, w, h, stride, WL_SHM_FORMAT_XRGB8888);
	wl_shm_pool_destroy(pool);
	close(fd);
	return b;
}

int main(int argc, char **argv)
{
	const char *mode = argc > 1 ? argv[1] : "";
	const int copy = !strcmp(mode, "copy"), tool_copy = !strcmp(mode, "tool-copy"), tool_drop = !strcmp(mode, "tool-drop"),
	          drop = !strcmp(mode, "drop"), late = !strcmp(mode, "late");
	if (argc < 3 && !tool_drop && !drop && !late) {
		fprintf(stderr, "użycie: %s copy TEKST [s] [secret|dwa] | target PLIK [s] [tekst] | drop [s] | late [s] | tool-copy TEKST | tool-drop\n", argv[0]);
		return 1;
	}
	if (copy || tool_copy) {
		copy_text = argv[2];
		if (copy_text[0] == '@') {
			const size_t size = (size_t)atol(copy_text + 1);
			char *big = malloc(size + 1);
			memset(big, 'a', size);
			big[size] = 0;
			copy_text = big;
		}
		secret = argc > 4 && !strcmp(argv[4], "secret");
		twice = argc > 4 && !strcmp(argv[4], "dwa");
	} else if (!drop && !late && !tool_drop) {
		out_path = argv[2];
		want_text = argc > 4 && !strcmp(argv[4], "tekst");
	}
	const char *time_arg = drop || late ? (argc > 2 ? argv[2] : NULL) : argc > 3 ? argv[3] : NULL;
	int seconds = time_arg ? atoi(time_arg) : (copy || drop || late ? 3 : 30);

	dpy = wl_display_connect(NULL);
	if (!dpy) { fprintf(stderr, "brak połączenia Wayland\n"); return 1; }
	struct wl_registry *reg = wl_display_get_registry(dpy);
	wl_registry_add_listener(reg, &reg_l, NULL);
	wl_display_roundtrip(dpy);
	if (tool_copy || tool_drop) return run_tool(tool_copy);
	if (!comp || !shm || !wm || !seat || !ddm) { fprintf(stderr, "brak wymaganych interfejsów\n"); return 1; }
	xdg_wm_base_add_listener(wm, &wm_l, NULL);
	struct wl_keyboard *kb = wl_seat_get_keyboard(seat);
	wl_keyboard_add_listener(kb, &kb_l, NULL);
	dd = wl_data_device_manager_get_data_device(ddm, seat);
	wl_data_device_add_listener(dd, &dd_l, NULL);
	if (want_text) {
		if (!tim) { fprintf(stderr, "brak zwp_text_input_manager_v3\n"); return 1; }
		ti = zwp_text_input_manager_v3_get_text_input(tim, seat);
		zwp_text_input_v3_add_listener(ti, &ti_l, NULL);
	}

	struct wl_surface *surf = wl_compositor_create_surface(comp);
	struct xdg_surface *xs = xdg_wm_base_get_xdg_surface(wm, surf);
	xdg_surface_add_listener(xs, &xs_l, NULL);
	struct xdg_toplevel *tl = xdg_surface_get_toplevel(xs);
	xdg_toplevel_add_listener(tl, &tl_l, NULL);
	xdg_toplevel_set_title(tl, copy ? "Kopiowanie" : "Wklejanie");
	xdg_toplevel_set_app_id(tl, copy ? "kafel-clip-copy" : "kafel-clip-target");
	wl_surface_commit(surf);
	while (!configured && wl_display_dispatch(dpy) >= 0) {}
	wl_surface_attach(surf, make_buffer(300, 160), 0, 0);
	wl_surface_damage(surf, 0, 0, 300, 160);
	wl_surface_commit(surf);

	time_t end = time(NULL) + seconds;
	int copied = 0, focus_polls = 0;
	struct pollfd pfd = { wl_display_get_fd(dpy), POLLIN, 0 };
	while (!done && time(NULL) < end) {
		if (copy && focused && !copied) {
			struct wl_data_source *src = wl_data_device_manager_create_data_source(ddm);
			wl_data_source_add_listener(src, &src_l, NULL);
			wl_data_source_offer(src, MIME_UTF8);
			wl_data_source_offer(src, "text/plain");
			if (secret) wl_data_source_offer(src, "x-kde-passwordManagerHint");
			wl_data_device_set_selection(dd, src, enter_serial);
			if (twice) wl_data_device_set_selection(dd, src, enter_serial);
			copied = 1;
			printf("skopiowano\n");
			fflush(stdout);
		}
		if ((drop || late) && focused && selection && ++focus_polls > 3) {
			int p[2];
			if (pipe2(p, O_CLOEXEC) < 0) return 1;
			wl_data_offer_receive(selection, MIME_UTF8, p[1]);
			close(p[1]);
			return take(p[0], drop ? 0 : -1, late);
		}
		/* okno do wklejania: schowek zastany chwilę po otrzymaniu fokusu (oferta przychodzi po wejściu klawiatury) */
		if (out_path && focused && !start_written && ++focus_polls > 3) {
			char *t = selection ? receive_text(selection) : NULL;
			append_line("start: ", t ? t : "");
			free(t);
			start_written = 1;
		}
		wl_display_flush(dpy);
		if (poll(&pfd, 1, 100) > 0 && wl_display_dispatch(dpy) < 0) return 1;
	}
	return (copy && !copied) || drop || late ? 1 : 0;
}
