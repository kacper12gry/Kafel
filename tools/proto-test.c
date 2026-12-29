/* Narzędzie testowe: okno xdg_toplevel (wl_shm) do sprawdzania protokołów pulpitu.
 * Użycie: kafel-proto-test TRYB TYTUŁ [ARG]
 *   primary-set TYTUŁ TEKST  – po dostaniu fokusu ustawia zaznaczenie (text/plain;charset=utf-8), wypisuje "set"
 *   primary-get TYTUŁ        – wypisuje "got TEKST" przy każdym zaznaczeniu, "none" przy braku
 *   token TYTUŁ PLIK         – po kliknięciu w okno (jak w link) prosi o token (numer kliknięcia + powierzchnia),
 *                              zapisuje go w PLIKU
 *   activate TYTUŁ PLIK      – czeka, aż w PLIKU pojawi się token, i prosi o aktywację swojego okna ("activate")
 *   inhibit TYTUŁ            – przejmuje skróty Kafla: "active"/"inactive", odebrane klawisze "key KOD 1|0"
 *   fscale TYTUŁ             – skala ułamkowa: "scale N" (N/120), bufor w pikselach ekranu w szachownicę 1 px
 *                              (czarny/biały), rozmiar logiczny 320x200 przez wp_viewporter
 *   shape TYTUŁ KSZTAŁT      – po wejściu kursora ustawia kształt (wp_cursor_shape_device_v1, numer z protokołu):
 *                              "shape"; kliknięcie – własna (pusta) powierzchnia kursora: "surface"
 *   idle TYTUŁ MS            – ext_idle_notification_v1 po MS: "idled" / "resumed"
 *   bell TYTUŁ S             – po S sekundach dzwonek (xdg_system_bell_v1.ring) dla swojego okna: "rang"
 *   icon TYTUŁ               – ikona okna z obrazu 32x32 (xdg_toplevel_icon_v1, nazwa spoza motywu): "icon"
 *   dc-watch -               – narzędzie schowka bez okna (jak wl-paste --watch): "dc TEKST" / "dc-empty"
 *   dc-set - TEKST           – ustawia schowek (jak wl-copy): "set", po przejęciu przez Kafla "cancelled" i koniec
 *   frames TYTUŁ             – wl_seat 5: zdarzenia wskaźnika po kolei ("motion", "button", "frame"…)
 *   dnd-src TYTUŁ TEKST      – wl_data_device_manager 3: kliknięcie w okno zaczyna przeciąganie (kopiuj|przenieś);
 *                              "action N", "dnd_drop_performed", "dnd_finished", "cancelled"
 *   dnd-dst TYTUŁ            – cel przeciągania v3 (woli przenieś): "source_actions N", "action N", "dropped TEKST"
 *   foreign-export TYTUŁ PLIK [v1] – xdg_foreign: uchwyt swojego okna do PLIKU: "handle …"
 *   foreign-import TYTUŁ PLIK [v1][modal][late] – okno 200x120 z rodzicem o uchwycie z PLIKU: "parent", "destroyed";
 *                              modal – xdg_dialog_v1.set_modal (SIGUSR1: unset_modal), late – sekundę po pokazaniu okna
 *   keys TYTUŁ               – zwykłe okno, wypisuje odebrane klawisze "key KOD 1|0"
 *   hints TYTUŁ [twice]      – gra (wp_content_type_v1) bez synchronizacji (wp_tearing_control_v1); SIGUSR1: film
 *                              z synchronizacją, bez commit ("set"), drugi SIGUSR1: commit, trzeci: koniec obu obiektów
 *                              i commit; twice – drugi obiekt dla tej samej powierzchni (błąd protokołu)
 *   late-output -            – po zniknięciu ekranu wiąże jego wl_output (spóźniony program) i prosi o xdg_output dla
 *                              niego i dla związanego wcześniej: "ready", "removed", "late-ok"; błąd protokołu: "error"
 *   globals -                – wypisuje widoczne globale ("global NAZWA") i kończy
 *   secctx - GNIAZDO         – jak Flatpak: gniazdo nasłuchujące GNIAZDO zgłoszone przez wp_security_context_v1
 *                              (org.flatpak, org.example.Piaskownica): "listening"; koniec procesu = koniec gniazda
 * Kod wyjścia: 2 = brak protokołu, 1 = błąd. */
#define _GNU_SOURCE
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
#include <wayland-client.h>
#include "xdg-shell-client-protocol.h"
#include "primary-selection-unstable-v1-client-protocol.h"
#include "xdg-activation-v1-client-protocol.h"
#include "keyboard-shortcuts-inhibit-unstable-v1-client-protocol.h"
#include "fractional-scale-v1-client-protocol.h"
#include "viewporter-client-protocol.h"
#include "cursor-shape-v1-client-protocol.h"
#include "ext-idle-notify-v1-client-protocol.h"
#include "xdg-system-bell-v1-client-protocol.h"
#include "xdg-toplevel-icon-v1-client-protocol.h"
#include "ext-data-control-v1-client-protocol.h"
#include "security-context-v1-client-protocol.h"
#include "xdg-foreign-unstable-v1-client-protocol.h"
#include "xdg-foreign-unstable-v2-client-protocol.h"
#include "xdg-dialog-v1-client-protocol.h"
#include "tearing-control-v1-client-protocol.h"
#include "content-type-v1-client-protocol.h"
#include "xdg-output-unstable-v1-client-protocol.h"
#include <signal.h>
#include <sys/socket.h>
#include <sys/un.h>

static struct wl_compositor *comp;
static struct wl_shm *shm;
static struct wl_seat *seat;
static struct xdg_wm_base *wm;
static struct zwp_primary_selection_device_manager_v1 *psm;
static struct wl_data_device_manager *ddm;
static struct wl_data_device *dnd_dev;
static int seat_v5;
static const struct wl_data_source_listener ds_l;       /* niżej */
static struct xdg_activation_v1 *act;
static struct zwp_keyboard_shortcuts_inhibit_manager_v1 *ksi;
static struct wp_fractional_scale_manager_v1 *fsm;
static struct wp_viewporter *vp;
static struct wp_cursor_shape_manager_v1 *csm;
static struct wp_cursor_shape_device_v1 *shape_dev;
static uint32_t scale120;
static struct ext_idle_notifier_v1 *idlen;
static struct xdg_system_bell_v1 *bellm;
static struct xdg_toplevel_icon_manager_v1 *iconm;
static struct ext_data_control_manager_v1 *dcm;
static struct wp_security_context_manager_v1 *scm;
static struct zxdg_exporter_v1 *expo1;
static struct zxdg_exporter_v2 *expo2;
static struct zxdg_importer_v1 *imp1;
static struct zxdg_importer_v2 *imp2;
static struct xdg_wm_dialog_v1 *dlgm;
static struct wp_tearing_control_manager_v1 *tearm;
static struct wp_content_type_manager_v1 *ctm;
static volatile sig_atomic_t usr1;
static void on_usr1(int s) { usr1 = 1; }
static struct wl_surface *surf;
static struct wl_display *dpy;
static int W = 320, H = 200, configured;
static const char *mode, *arg;
static int done_once;

static void out(const char *s) { puts(s); fflush(stdout); }

static struct zxdg_output_manager_v1 *xom;
static struct { uint32_t name; struct wl_output *o; } outputs[8];
static int n_outputs;
static uint32_t gone_output;

static void reg_global(void *d, struct wl_registry *r, uint32_t name, const char *iface, uint32_t ver)
{
	if (!strcmp(mode, "globals")) { printf("global %s\n", iface); fflush(stdout); }
	if (!strcmp(mode, "late-output")) {
		if (!strcmp(iface, "zxdg_output_manager_v1")) xom = wl_registry_bind(r, name, &zxdg_output_manager_v1_interface, 2);
		if (!strcmp(iface, "wl_output") && n_outputs < 8) {
			outputs[n_outputs].name = name;
			outputs[n_outputs++].o = wl_registry_bind(r, name, &wl_output_interface, 3);
		}
	}
	if (!strcmp(iface, "wp_security_context_manager_v1"))
		scm = wl_registry_bind(r, name, &wp_security_context_manager_v1_interface, 1);
	if (!strcmp(iface, "wl_compositor")) comp = wl_registry_bind(r, name, &wl_compositor_interface, 4);
	else if (!strcmp(iface, "wl_shm")) shm = wl_registry_bind(r, name, &wl_shm_interface, 1);
	else if (!strcmp(iface, "wl_seat"))
		seat = wl_registry_bind(r, name, &wl_seat_interface, seat_v5 ? (ver < 5 ? ver : 5) : 1);
	else if (!strcmp(iface, "wl_data_device_manager") && ver >= 3)
		ddm = wl_registry_bind(r, name, &wl_data_device_manager_interface, 3);
	else if (!strcmp(iface, "xdg_wm_base")) wm = wl_registry_bind(r, name, &xdg_wm_base_interface, 1);
	else if (!strcmp(iface, "zwp_primary_selection_device_manager_v1"))
		psm = wl_registry_bind(r, name, &zwp_primary_selection_device_manager_v1_interface, 1);
	else if (!strcmp(iface, "xdg_activation_v1")) act = wl_registry_bind(r, name, &xdg_activation_v1_interface, 1);
	else if (!strcmp(iface, "zwp_keyboard_shortcuts_inhibit_manager_v1"))
		ksi = wl_registry_bind(r, name, &zwp_keyboard_shortcuts_inhibit_manager_v1_interface, 1);
	else if (!strcmp(iface, "wp_fractional_scale_manager_v1"))
		fsm = wl_registry_bind(r, name, &wp_fractional_scale_manager_v1_interface, 1);
	else if (!strcmp(iface, "wp_viewporter")) vp = wl_registry_bind(r, name, &wp_viewporter_interface, 1);
	else if (!strcmp(iface, "wp_cursor_shape_manager_v1")) csm = wl_registry_bind(r, name, &wp_cursor_shape_manager_v1_interface, 1);
	else if (!strcmp(iface, "ext_idle_notifier_v1")) idlen = wl_registry_bind(r, name, &ext_idle_notifier_v1_interface, 1);
	else if (!strcmp(iface, "zxdg_exporter_v1")) expo1 = wl_registry_bind(r, name, &zxdg_exporter_v1_interface, 1);
	else if (!strcmp(iface, "zxdg_exporter_v2")) expo2 = wl_registry_bind(r, name, &zxdg_exporter_v2_interface, 1);
	else if (!strcmp(iface, "zxdg_importer_v1")) imp1 = wl_registry_bind(r, name, &zxdg_importer_v1_interface, 1);
	else if (!strcmp(iface, "zxdg_importer_v2")) imp2 = wl_registry_bind(r, name, &zxdg_importer_v2_interface, 1);
	else if (!strcmp(iface, "wp_tearing_control_manager_v1")) tearm = wl_registry_bind(r, name, &wp_tearing_control_manager_v1_interface, 1);
	else if (!strcmp(iface, "wp_content_type_manager_v1")) ctm = wl_registry_bind(r, name, &wp_content_type_manager_v1_interface, 1);
	else if (!strcmp(iface, "xdg_wm_dialog_v1")) dlgm = wl_registry_bind(r, name, &xdg_wm_dialog_v1_interface, 1);
	else if (!strcmp(iface, "xdg_system_bell_v1")) bellm = wl_registry_bind(r, name, &xdg_system_bell_v1_interface, 1);
	else if (!strcmp(iface, "xdg_toplevel_icon_manager_v1")) iconm = wl_registry_bind(r, name, &xdg_toplevel_icon_manager_v1_interface, 1);
	else if (!strcmp(iface, "ext_data_control_manager_v1")) dcm = wl_registry_bind(r, name, &ext_data_control_manager_v1_interface, 1);
}
static void reg_remove(void *d, struct wl_registry *r, uint32_t n)
{
	for (int i = 0; i < n_outputs; i++) if (outputs[i].name == n) gone_output = n;
}
static const struct wl_registry_listener reg_l = { reg_global, reg_remove };

static void wm_ping(void *d, struct xdg_wm_base *b, uint32_t serial) { xdg_wm_base_pong(b, serial); }
static const struct xdg_wm_base_listener wm_l = { wm_ping };
static void xs_configure(void *d, struct xdg_surface *s, uint32_t serial) { xdg_surface_ack_configure(s, serial); configured = 1; }
static const struct xdg_surface_listener xs_l = { xs_configure };
static void tl_configure(void *d, struct xdg_toplevel *t, int32_t w, int32_t h, struct wl_array *st) {}
static void tl_close(void *d, struct xdg_toplevel *t) { exit(0); }
static const struct xdg_toplevel_listener tl_l = { tl_configure, tl_close };

/* --- okna innych programów --- */
static void handle_got(const char *h)
{
	FILE *f = fopen(arg, "w");
	if (f) { fputs(h, f); fclose(f); }
	printf("handle %s\n", h); fflush(stdout);
}
static void ex1_handle(void *d, struct zxdg_exported_v1 *e, const char *h) { handle_got(h); }
static void ex2_handle(void *d, struct zxdg_exported_v2 *e, const char *h) { handle_got(h); }
static const struct zxdg_exported_v1_listener ex1_l = { ex1_handle };
static const struct zxdg_exported_v2_listener ex2_l = { ex2_handle };
static void im1_destroyed(void *d, struct zxdg_imported_v1 *i) { out("destroyed"); }
static void im2_destroyed(void *d, struct zxdg_imported_v2 *i) { out("destroyed"); }
static const struct zxdg_imported_v1_listener im1_l = { im1_destroyed };
static const struct zxdg_imported_v2_listener im2_l = { im2_destroyed };
static void set_foreign_parent(int v1)
{
	char h[256] = "";
	FILE *f = fopen(arg, "r");
	if (f) { if (!fgets(h, sizeof h, f)) h[0] = 0; fclose(f); }
	if (v1) {
		struct zxdg_imported_v1 *i = zxdg_importer_v1_import(imp1, h);
		zxdg_imported_v1_add_listener(i, &im1_l, NULL);
		zxdg_imported_v1_set_parent_of(i, surf);
	} else {
		struct zxdg_imported_v2 *i = zxdg_importer_v2_import_toplevel(imp2, h);
		zxdg_imported_v2_add_listener(i, &im2_l, NULL);
		zxdg_imported_v2_set_parent_of(i, surf);
	}
	out("parent");
}

/* --- zaznaczenie: źródło --- */
static void src_send(void *d, struct zwp_primary_selection_source_v1 *s, const char *mime, int32_t fd)
{
	if (write(fd, arg, strlen(arg)) < 0) perror("write");
	close(fd);
}
static void src_cancelled(void *d, struct zwp_primary_selection_source_v1 *s)
{
	out("cancelled");
	zwp_primary_selection_source_v1_destroy(s);
}
static const struct zwp_primary_selection_source_v1_listener src_l = { src_send, src_cancelled };

/* --- zaznaczenie: odbiorca --- */
static void offer_offer(void *d, struct zwp_primary_selection_offer_v1 *o, const char *mime) {}
static const struct zwp_primary_selection_offer_v1_listener offer_l = { offer_offer };
static void dev_data_offer(void *d, struct zwp_primary_selection_device_v1 *dev, struct zwp_primary_selection_offer_v1 *o)
{
	zwp_primary_selection_offer_v1_add_listener(o, &offer_l, NULL);
}
static void dev_selection(void *d, struct zwp_primary_selection_device_v1 *dev, struct zwp_primary_selection_offer_v1 *o)
{
	if (strcmp(mode, "primary-get")) { if (o) zwp_primary_selection_offer_v1_destroy(o); return; }
	if (!o) { out("none"); return; }
	int p[2];
	if (pipe2(p, O_CLOEXEC) < 0) return;
	zwp_primary_selection_offer_v1_receive(o, "text/plain;charset=utf-8", p[1]);
	close(p[1]);
	wl_display_flush(dpy);
	char buf[4096];
	size_t n = 0;
	ssize_t r;
	while (n < sizeof buf - 1 && (r = read(p[0], buf + n, sizeof buf - 1 - n)) > 0) n += (size_t)r;
	close(p[0]);
	buf[n] = 0;
	printf("got %s\n", buf);
	fflush(stdout);
	zwp_primary_selection_offer_v1_destroy(o);
}
static const struct zwp_primary_selection_device_v1_listener dev_l = { dev_data_offer, dev_selection };

/* --- token aktywacji --- */
static void tok_done(void *d, struct xdg_activation_token_v1 *t, const char *token)
{
	char tmp[512];
	snprintf(tmp, sizeof tmp, "%s.tmp", arg);
	FILE *f = fopen(tmp, "w");
	if (f) { fputs(token, f); fclose(f); rename(tmp, arg); }
	out("token");
	xdg_activation_token_v1_destroy(t);
}
static const struct xdg_activation_token_v1_listener tok_l = { tok_done };

/* --- klawiatura: fokus --- */
static void kb_keymap(void *d, struct wl_keyboard *k, uint32_t f, int32_t fd, uint32_t s) { close(fd); }
static void kb_enter(void *d, struct wl_keyboard *k, uint32_t serial, struct wl_surface *s, struct wl_array *keys)
{
	out("focus");
	if (done_once) return;
	if (!strcmp(mode, "primary-set")) {
		struct zwp_primary_selection_source_v1 *src = zwp_primary_selection_device_manager_v1_create_source(psm);
		zwp_primary_selection_source_v1_add_listener(src, &src_l, NULL);
		zwp_primary_selection_source_v1_offer(src, "text/plain;charset=utf-8");
		zwp_primary_selection_source_v1_offer(src, "UTF8_STRING");
		struct zwp_primary_selection_device_v1 *dev = d;
		zwp_primary_selection_device_v1_set_selection(dev, src, serial);
		done_once = 1;
		out("set");
	}
}
/* --- wskaźnik: kliknięcie = prośba o token --- */
static void p_enter(void *d, struct wl_pointer *p, uint32_t serial, struct wl_surface *s, wl_fixed_t x, wl_fixed_t y)
{
	if (shape_dev && !done_once) {
		wp_cursor_shape_device_v1_set_shape(shape_dev, serial, (uint32_t)atoi(arg));
		out("shape");
	}
}
static void p_leave(void *d, struct wl_pointer *p, uint32_t serial, struct wl_surface *s) {}
static void p_motion(void *d, struct wl_pointer *p, uint32_t t, wl_fixed_t x, wl_fixed_t y) {}
static void p_button(void *d, struct wl_pointer *p, uint32_t serial, uint32_t t, uint32_t b, uint32_t st)
{
	if (!strcmp(mode, "dnd-src") && st == WL_POINTER_BUTTON_STATE_PRESSED && !done_once && dnd_dev) {
		struct wl_data_source *src = wl_data_device_manager_create_data_source(ddm);
		wl_data_source_add_listener(src, &ds_l, NULL);
		wl_data_source_offer(src, "text/plain;charset=utf-8");
		wl_data_source_set_actions(src, WL_DATA_DEVICE_MANAGER_DND_ACTION_COPY | WL_DATA_DEVICE_MANAGER_DND_ACTION_MOVE);
		wl_data_device_start_drag(dnd_dev, src, surf, NULL, serial);
		done_once = 1;
		out("drag");
		return;
	}
	if (shape_dev && st == WL_POINTER_BUTTON_STATE_PRESSED && !done_once) {
		wl_pointer_set_cursor(p, serial, NULL, 0, 0);       /* jak gra: własny (żaden) kursor */
		done_once = 1;
		out("surface");
		return;
	}
	if (strcmp(mode, "token") || st != WL_POINTER_BUTTON_STATE_PRESSED || done_once) return;
	struct xdg_activation_token_v1 *tk = xdg_activation_v1_get_activation_token(act);
	xdg_activation_token_v1_add_listener(tk, &tok_l, NULL);
	xdg_activation_token_v1_set_serial(tk, serial, seat);
	xdg_activation_token_v1_set_surface(tk, surf);
	xdg_activation_token_v1_set_app_id(tk, "Cel");
	xdg_activation_token_v1_commit(tk);
	done_once = 1;
}
static void p_axis(void *d, struct wl_pointer *p, uint32_t t, uint32_t a, wl_fixed_t v) {}
static const struct wl_pointer_listener p_l = { p_enter, p_leave, p_motion, p_button, p_axis };

/* --- wl_seat 5: każde zdarzenie po kolei, frame zamyka grupę --- */
static void f_enter(void *d, struct wl_pointer *p, uint32_t s, struct wl_surface *sf, wl_fixed_t x, wl_fixed_t y) { out("enter"); }
static void f_leave(void *d, struct wl_pointer *p, uint32_t s, struct wl_surface *sf) { out("leave"); }
static void f_motion(void *d, struct wl_pointer *p, uint32_t t, wl_fixed_t x, wl_fixed_t y) { out("motion"); }
static void f_button(void *d, struct wl_pointer *p, uint32_t s, uint32_t t, uint32_t b, uint32_t st) { out("button"); }
static void f_axis(void *d, struct wl_pointer *p, uint32_t t, uint32_t a, wl_fixed_t v) { out("axis"); }
static void f_frame(void *d, struct wl_pointer *p) { out("frame"); }
static void f_axis_source(void *d, struct wl_pointer *p, uint32_t s) {}
static void f_axis_stop(void *d, struct wl_pointer *p, uint32_t t, uint32_t a) {}
static void f_axis_discrete(void *d, struct wl_pointer *p, uint32_t a, int32_t v) {}
static const struct wl_pointer_listener f_l = { f_enter, f_leave, f_motion, f_button, f_axis,
                                                f_frame, f_axis_source, f_axis_stop, f_axis_discrete };

/* --- przeciąganie v3 --- */
static struct wl_data_offer *dnd_offer;
static void ds_target(void *d, struct wl_data_source *s, const char *mime) {}
static void ds_send(void *d, struct wl_data_source *s, const char *mime, int32_t fd)
{
	if (write(fd, arg, strlen(arg)) < 0) perror("write");
	close(fd);
}
static void ds_cancelled(void *d, struct wl_data_source *s) { out("cancelled"); }
static void ds_drop_performed(void *d, struct wl_data_source *s) { out("dnd_drop_performed"); }
static void ds_finished(void *d, struct wl_data_source *s) { out("dnd_finished"); }
static void ds_action(void *d, struct wl_data_source *s, uint32_t a) { printf("action %u\n", a); fflush(stdout); }
static const struct wl_data_source_listener ds_l = { ds_target, ds_send, ds_cancelled, ds_drop_performed, ds_finished, ds_action };

static void do_offer(void *d, struct wl_data_offer *o, const char *mime) {}
static void do_source_actions(void *d, struct wl_data_offer *o, uint32_t a) { printf("source_actions %u\n", a); fflush(stdout); }
static void do_action(void *d, struct wl_data_offer *o, uint32_t a) { printf("action %u\n", a); fflush(stdout); }
static const struct wl_data_offer_listener do_l = { do_offer, do_source_actions, do_action };

static void dd_data_offer(void *d, struct wl_data_device *dev, struct wl_data_offer *o) { wl_data_offer_add_listener(o, &do_l, NULL); }
static void dd_enter(void *d, struct wl_data_device *dev, uint32_t serial, struct wl_surface *s, wl_fixed_t x, wl_fixed_t y,
                     struct wl_data_offer *o)
{
	if (!o || strcmp(mode, "dnd-dst")) return;
	dnd_offer = o;
	wl_data_offer_accept(o, serial, "text/plain;charset=utf-8");
	wl_data_offer_set_actions(o, WL_DATA_DEVICE_MANAGER_DND_ACTION_COPY | WL_DATA_DEVICE_MANAGER_DND_ACTION_MOVE,
	                          WL_DATA_DEVICE_MANAGER_DND_ACTION_MOVE);
	out("enter");
}
static void dd_leave(void *d, struct wl_data_device *dev) {}
static void dd_motion(void *d, struct wl_data_device *dev, uint32_t t, wl_fixed_t x, wl_fixed_t y) {}
static void dd_drop(void *d, struct wl_data_device *dev)
{
	if (!dnd_offer) return;
	int p[2];
	if (pipe2(p, O_CLOEXEC) < 0) return;
	wl_data_offer_receive(dnd_offer, "text/plain;charset=utf-8", p[1]);
	close(p[1]);
	wl_display_flush(dpy);
	char buf[1024];
	size_t n = 0;
	ssize_t r;
	while (n < sizeof buf - 1 && (r = read(p[0], buf + n, sizeof buf - 1 - n)) > 0) n += (size_t)r;
	close(p[0]);
	buf[n] = 0;
	printf("dropped %s\n", buf);
	fflush(stdout);
	wl_data_offer_finish(dnd_offer);
	wl_data_offer_destroy(dnd_offer);
	dnd_offer = NULL;
}
static void dd_selection(void *d, struct wl_data_device *dev, struct wl_data_offer *o) {}
static const struct wl_data_device_listener dd_l = { dd_data_offer, dd_enter, dd_leave, dd_motion, dd_drop, dd_selection };

static void kb_leave(void *d, struct wl_keyboard *k, uint32_t serial, struct wl_surface *s) { out("unfocus"); }
static void kb_key(void *d, struct wl_keyboard *k, uint32_t serial, uint32_t t, uint32_t key, uint32_t st)
{
	if (!strcmp(mode, "inhibit") || !strcmp(mode, "keys")) { printf("key %u %u\n", key, st); fflush(stdout); }
}

/* --- przejęte skróty --- */
static void ksi_active(void *d, struct zwp_keyboard_shortcuts_inhibitor_v1 *i) { out("active"); }
static void ksi_inactive(void *d, struct zwp_keyboard_shortcuts_inhibitor_v1 *i) { out("inactive"); }
static const struct zwp_keyboard_shortcuts_inhibitor_v1_listener ksi_l = { ksi_active, ksi_inactive };

/* --- skala ułamkowa --- */
static void fs_preferred(void *d, struct wp_fractional_scale_v1 *f, uint32_t scale)
{
	scale120 = scale;
	printf("scale %u\n", scale);
	fflush(stdout);
}
static const struct wp_fractional_scale_v1_listener fs_l = { fs_preferred };
static void kb_mods(void *d, struct wl_keyboard *k, uint32_t serial, uint32_t a, uint32_t b, uint32_t c, uint32_t g) {}
static void kb_repeat(void *d, struct wl_keyboard *k, int32_t rate, int32_t delay) {}
static const struct wl_keyboard_listener kb_l = { kb_keymap, kb_enter, kb_leave, kb_key, kb_mods, kb_repeat };

/* --- bezczynność --- */
static void idle_idled(void *d, struct ext_idle_notification_v1 *n) { out("idled"); }
static void idle_resumed(void *d, struct ext_idle_notification_v1 *n) { out("resumed"); }
static const struct ext_idle_notification_v1_listener idle_l = { idle_idled, idle_resumed };

/* --- ikona okna --- */
static void icm_size(void *d, struct xdg_toplevel_icon_manager_v1 *m, int32_t s) {}
static void icm_done(void *d, struct xdg_toplevel_icon_manager_v1 *m) {}
static const struct xdg_toplevel_icon_manager_v1_listener icm_l = { icm_size, icm_done };

/* --- narzędzie schowka --- */
static struct ext_data_control_offer_v1 *dc_offer_last;
static int dc_offer_text;
static void dco_offer(void *d, struct ext_data_control_offer_v1 *o, const char *mime)
{
	if (!strcmp(mime, "text/plain;charset=utf-8")) dc_offer_text = 1;
}
static const struct ext_data_control_offer_v1_listener dco_l = { dco_offer };
static void dcd_data_offer(void *d, struct ext_data_control_device_v1 *dev, struct ext_data_control_offer_v1 *o)
{
	dc_offer_text = 0;
	ext_data_control_offer_v1_add_listener(o, &dco_l, NULL);
}
static void dcd_selection(void *d, struct ext_data_control_device_v1 *dev, struct ext_data_control_offer_v1 *o)
{
	if (!o) { out("dc-empty"); return; }
	if (!dc_offer_text || strcmp(mode, "dc-watch")) { ext_data_control_offer_v1_destroy(o); return; }
	int p[2];
	if (pipe2(p, O_CLOEXEC) < 0) return;
	ext_data_control_offer_v1_receive(o, "text/plain;charset=utf-8", p[1]);
	close(p[1]);
	wl_display_flush(dpy);
	char buf[4096];
	size_t n = 0;
	ssize_t r;
	while (n < sizeof buf - 1 && (r = read(p[0], buf + n, sizeof buf - 1 - n)) > 0) n += (size_t)r;
	close(p[0]);
	buf[n] = 0;
	printf("dc %s\n", buf);
	fflush(stdout);
	ext_data_control_offer_v1_destroy(o);
}
static void dcd_finished(void *d, struct ext_data_control_device_v1 *dev) { out("finished"); }
static void dcd_primary(void *d, struct ext_data_control_device_v1 *dev, struct ext_data_control_offer_v1 *o)
{
	if (o) ext_data_control_offer_v1_destroy(o);
}
static const struct ext_data_control_device_v1_listener dcd_l = { dcd_data_offer, dcd_selection, dcd_finished, dcd_primary };
static void dcs_send(void *d, struct ext_data_control_source_v1 *s, const char *mime, int32_t fd)
{
	if (write(fd, arg, strlen(arg)) < 0) perror("write");
	close(fd);
}
static void dcs_cancelled(void *d, struct ext_data_control_source_v1 *s) { out("cancelled"); exit(0); }
static const struct ext_data_control_source_v1_listener dcs_l = { dcs_send, dcs_cancelled };

static int run_data_control(void)
{
	if (!dcm) { fprintf(stderr, "brak ext_data_control_manager_v1\n"); return 2; }
	struct ext_data_control_device_v1 *dev = ext_data_control_manager_v1_get_data_device(dcm, seat);
	ext_data_control_device_v1_add_listener(dev, &dcd_l, NULL);
	if (!strcmp(mode, "dc-set")) {
		struct ext_data_control_source_v1 *src = ext_data_control_manager_v1_create_data_source(dcm);
		ext_data_control_source_v1_add_listener(src, &dcs_l, NULL);
		ext_data_control_source_v1_offer(src, "text/plain;charset=utf-8");
		ext_data_control_source_v1_offer(src, "text/plain");
		ext_data_control_device_v1_set_selection(dev, src);
		out("set");
	}
	out("ready");
	while (wl_display_dispatch(dpy) >= 0) {}
	return 0;
}

static struct wl_buffer *make_buffer(int bw, int bh, int checker)
{
	int stride = bw * 4, size = stride * bh;
	int fd = memfd_create("proto-test", 0);
	if (fd < 0 || ftruncate(fd, size) < 0) return NULL;
	uint32_t *px = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	if (px == MAP_FAILED) return NULL;
	for (int y = 0; y < bh; ++y)
		for (int x = 0; x < bw; ++x)
			px[y * bw + x] = !checker ? 0xff508030 : ((x + y) & 1) ? 0xffffffff : 0xff000000;
	struct wl_shm_pool *pool = wl_shm_create_pool(shm, fd, size);
	struct wl_buffer *b = wl_shm_pool_create_buffer(pool, 0, bw, bh, stride, WL_SHM_FORMAT_XRGB8888);
	wl_shm_pool_destroy(pool);
	close(fd);
	return b;
}

int main(int argc, char **argv)
{
	if (argc < 3) { fprintf(stderr, "użycie: %s TRYB TYTUŁ [ARG]\n", argv[0]); return 1; }
	mode = argv[1];
	seat_v5 = !strcmp(mode, "frames");
	const char *title = argv[2];
	arg = argc > 3 ? argv[3] : "";
	dpy = wl_display_connect(NULL);
	if (!dpy) { fprintf(stderr, "brak połączenia Wayland\n"); return 1; }
	struct wl_registry *reg = wl_display_get_registry(dpy);
	wl_registry_add_listener(reg, &reg_l, NULL);
	wl_display_roundtrip(dpy);
	if (!comp || !shm || !wm || !seat) { fprintf(stderr, "brak podstawowych globali\n"); return 1; }
	if (!strncmp(mode, "primary", 7) && !psm) { fprintf(stderr, "brak zwp_primary_selection_device_manager_v1\n"); return 2; }
	if ((!strcmp(mode, "token") || !strcmp(mode, "activate")) && !act) { fprintf(stderr, "brak xdg_activation_v1\n"); return 2; }
	if (!strcmp(mode, "inhibit") && !ksi) { fprintf(stderr, "brak zwp_keyboard_shortcuts_inhibit_manager_v1\n"); return 2; }
	if (!strcmp(mode, "fscale") && (!fsm || !vp)) { fprintf(stderr, "brak wp_fractional_scale_manager_v1/wp_viewporter\n"); return 2; }
	if (!strcmp(mode, "shape") && !csm) { fprintf(stderr, "brak wp_cursor_shape_manager_v1\n"); return 2; }
	if (!strcmp(mode, "idle") && !idlen) { fprintf(stderr, "brak ext_idle_notifier_v1\n"); return 2; }
	if (!strcmp(mode, "bell") && !bellm) { fprintf(stderr, "brak xdg_system_bell_v1\n"); return 2; }
	if (!strcmp(mode, "icon") && !iconm) { fprintf(stderr, "brak xdg_toplevel_icon_manager_v1\n"); return 2; }
	if (!strcmp(mode, "globals")) { out("end"); return 0; }
	if (!strcmp(mode, "late-output")) {
		if (!xom || !n_outputs) { fprintf(stderr, "brak zxdg_output_manager_v1/wl_output\n"); return 2; }
		out("ready");
		while (!gone_output) if (wl_display_dispatch(dpy) < 0) { out("error"); return 1; }
		out("removed");
		sleep(1);
		struct wl_output *late = wl_registry_bind(reg, gone_output, &wl_output_interface, 3), *early = NULL;
		for (int i = 0; i < n_outputs; i++) if (outputs[i].name == gone_output) early = outputs[i].o;
		struct zxdg_output_v1 *a = zxdg_output_manager_v1_get_xdg_output(xom, late), *b = zxdg_output_manager_v1_get_xdg_output(xom, early);
		if (wl_display_roundtrip(dpy) < 0) { out("error"); return 1; }
		zxdg_output_v1_destroy(a); zxdg_output_v1_destroy(b);
		wl_output_release(late); wl_output_release(early);
		if (wl_display_roundtrip(dpy) < 0) { out("error"); return 1; }
		out("late-ok");
		return 0;
	}
	const char *opts = argc > 4 ? argv[4] : "";
	const int v1 = strstr(opts, "v1") != NULL, foreign_import = !strcmp(mode, "foreign-import");
	if (!strncmp(mode, "foreign-", 8) && (!expo1 || !expo2 || !imp1 || !imp2 || !dlgm)) { fprintf(stderr, "brak xdg_foreign/xdg_dialog\n"); return 2; }
	if (foreign_import) { W = 200; H = 120; signal(SIGUSR1, on_usr1); }
	if (!strcmp(mode, "secctx")) {
		if (!scm) { fprintf(stderr, "brak wp_security_context_manager_v1\n"); return 2; }
		const char *path = argc > 3 ? argv[3] : "";
		int ls = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
		struct sockaddr_un a = { .sun_family = AF_UNIX };
		snprintf(a.sun_path, sizeof a.sun_path, "%s", path);
		unlink(path);
		if (ls < 0 || bind(ls, (struct sockaddr *)&a, sizeof a) < 0 || listen(ls, 8) < 0) { perror("gniazdo"); return 1; }
		int closep[2];
		if (pipe2(closep, O_CLOEXEC) < 0) return 1;
		struct wp_security_context_v1 *ctx = wp_security_context_manager_v1_create_listener(scm, ls, closep[0]);
		wp_security_context_v1_set_sandbox_engine(ctx, "org.flatpak");
		wp_security_context_v1_set_app_id(ctx, "org.example.Piaskownica");
		wp_security_context_v1_set_instance_id(ctx, "1");
		wp_security_context_v1_commit(ctx);
		wp_security_context_v1_destroy(ctx);
		close(ls);
		close(closep[0]);
		wl_display_roundtrip(dpy);
		out("listening");
		while (wl_display_dispatch(dpy) >= 0) {}     /* closep[1] zostaje otwarty do końca procesu */
		return 0;
	}
	if (!strncmp(mode, "dc-", 3)) {
		arg = argc > 3 ? argv[3] : "";
		return run_data_control();
	}
	xdg_wm_base_add_listener(wm, &wm_l, NULL);

	struct zwp_primary_selection_device_v1 *dev = psm ? zwp_primary_selection_device_manager_v1_get_device(psm, seat) : NULL;
	if (dev) zwp_primary_selection_device_v1_add_listener(dev, &dev_l, NULL);
	struct wl_keyboard *kb = wl_seat_get_keyboard(seat);
	wl_keyboard_add_listener(kb, &kb_l, dev);
	struct wl_pointer *ptr = wl_seat_get_pointer(seat);
	wl_pointer_add_listener(ptr, seat_v5 ? &f_l : &p_l, NULL);
	if (!strncmp(mode, "dnd-", 4)) {
		if (!ddm) { fprintf(stderr, "brak wl_data_device_manager w wersji 3\n"); return 2; }
		dnd_dev = wl_data_device_manager_get_data_device(ddm, seat);
		wl_data_device_add_listener(dnd_dev, &dd_l, NULL);
	}
	if (!strcmp(mode, "shape")) shape_dev = wp_cursor_shape_manager_v1_get_pointer(csm, ptr);

	surf = wl_compositor_create_surface(comp);
	struct xdg_surface *xs = xdg_wm_base_get_xdg_surface(wm, surf);
	xdg_surface_add_listener(xs, &xs_l, NULL);
	struct xdg_toplevel *tl = xdg_surface_get_toplevel(xs);
	xdg_toplevel_add_listener(tl, &tl_l, NULL);
	xdg_toplevel_set_title(tl, title);
	xdg_toplevel_set_app_id(tl, title);
	struct xdg_dialog_v1 *dlg = strstr(opts, "modal") ? xdg_wm_dialog_v1_get_xdg_dialog(dlgm, tl) : NULL;
	if (dlg) xdg_dialog_v1_set_modal(dlg);
	if (foreign_import && !strstr(opts, "late")) set_foreign_parent(v1);
	if (!strcmp(mode, "foreign-export")) {
		if (v1) zxdg_exported_v1_add_listener(zxdg_exporter_v1_export(expo1, surf), &ex1_l, NULL);
		else zxdg_exported_v2_add_listener(zxdg_exporter_v2_export_toplevel(expo2, surf), &ex2_l, NULL);
	}
	struct wp_tearing_control_v1 *tear = NULL;
	struct wp_content_type_v1 *content = NULL;
	int step = 0;
	if (!strcmp(mode, "hints")) {
		if (!tearm || !ctm) { fprintf(stderr, "brak tearing_control/content_type\n"); return 2; }
		signal(SIGUSR1, on_usr1);
		tear = wp_tearing_control_manager_v1_get_tearing_control(tearm, surf);
		content = wp_content_type_manager_v1_get_surface_content_type(ctm, surf);
		wp_tearing_control_v1_set_presentation_hint(tear, WP_TEARING_CONTROL_V1_PRESENTATION_HINT_ASYNC);
		wp_content_type_v1_set_content_type(content, WP_CONTENT_TYPE_V1_TYPE_GAME);
		if (argc > 3 && !strcmp(argv[3], "twice")) wp_content_type_manager_v1_get_surface_content_type(ctm, surf);
		if (argc > 3 && !strcmp(argv[3], "twice2")) wp_tearing_control_manager_v1_get_tearing_control(tearm, surf);
	}
	int bw = W, bh = H;
	if (!strcmp(mode, "fscale")) {
		struct wp_fractional_scale_v1 *fs = wp_fractional_scale_manager_v1_get_fractional_scale(fsm, surf);
		wp_fractional_scale_v1_add_listener(fs, &fs_l, NULL);
		struct wp_viewport *view = wp_viewporter_get_viewport(vp, surf);
		wp_viewport_set_destination(view, W, H);
	}
	wl_surface_commit(surf);
	while (!configured && wl_display_dispatch(dpy) >= 0) {}
	if (!strcmp(mode, "fscale")) {
		wl_display_roundtrip(dpy);
		if (!scale120) { fprintf(stderr, "brak preferred_scale\n"); return 1; }
		bw = (int)((W * scale120 + 60) / 120);
		bh = (int)((H * scale120 + 60) / 120);
	}
	if (!strcmp(mode, "idle")) {
		struct ext_idle_notification_v1 *n = ext_idle_notifier_v1_get_idle_notification(idlen, (uint32_t)atoi(arg), seat);
		ext_idle_notification_v1_add_listener(n, &idle_l, NULL);
	}
	if (!strcmp(mode, "icon")) {
		xdg_toplevel_icon_manager_v1_add_listener(iconm, &icm_l, NULL);
		struct xdg_toplevel_icon_v1 *ic = xdg_toplevel_icon_manager_v1_create_icon(iconm);
		xdg_toplevel_icon_v1_set_name(ic, "kafel-nie-ma-takiej-ikony");
		const int is = 32, istride = is * 4;
		int ifd = memfd_create("icon", 0);
		if (ifd < 0 || ftruncate(ifd, istride * is) < 0) return 1;
		uint32_t *ipx = mmap(NULL, (size_t)(istride * is), PROT_READ | PROT_WRITE, MAP_SHARED, ifd, 0);
		for (int i = 0; i < is * is; ++i) ipx[i] = 0xffd02020;        /* czerwony kwadrat */
		struct wl_shm_pool *ipool = wl_shm_create_pool(shm, ifd, istride * is);
		struct wl_buffer *ibuf = wl_shm_pool_create_buffer(ipool, 0, is, is, istride, WL_SHM_FORMAT_ARGB8888);
		wl_shm_pool_destroy(ipool);
		close(ifd);
		xdg_toplevel_icon_v1_add_buffer(ic, ibuf, 1);
		xdg_toplevel_icon_manager_v1_set_icon(iconm, tl, ic);
		out("icon");
	}
	if (!strcmp(mode, "inhibit")) {
		struct zwp_keyboard_shortcuts_inhibitor_v1 *in = zwp_keyboard_shortcuts_inhibit_manager_v1_inhibit_shortcuts(ksi, surf, seat);
		zwp_keyboard_shortcuts_inhibitor_v1_add_listener(in, &ksi_l, NULL);
	}
	struct wl_buffer *buf = make_buffer(bw, bh, !strcmp(mode, "fscale"));
	if (!buf) return 1;
	wl_surface_attach(surf, buf, 0, 0);
	wl_surface_damage_buffer(surf, 0, 0, bw, bh);
	wl_surface_commit(surf);
	wl_display_flush(dpy);
	out("ready");

	time_t start = time(NULL), end = start + 120;
	struct pollfd pfd = { wl_display_get_fd(dpy), POLLIN, 0 };
	while (time(NULL) < end) {
		if (foreign_import && strstr(opts, "late") && !done_once && time(NULL) > start) { set_foreign_parent(v1); done_once = 1; }
		if (usr1 && tear) {
			usr1 = 0;
			if (++step == 1) {
				wp_tearing_control_v1_set_presentation_hint(tear, WP_TEARING_CONTROL_V1_PRESENTATION_HINT_VSYNC);
				wp_content_type_v1_set_content_type(content, WP_CONTENT_TYPE_V1_TYPE_VIDEO);
			} else if (step == 3) {
				wp_tearing_control_v1_destroy(tear);
				wp_content_type_v1_destroy(content);
			}
			if (step > 1) wl_surface_commit(surf);
			out("set");
			if (step == 3) tear = NULL;
		}
		if (usr1 && dlg) { usr1 = 0; xdg_dialog_v1_unset_modal(dlg); out("unset"); }
		if (!strcmp(mode, "bell") && !done_once && time(NULL) >= start + atoi(arg)) {
			xdg_system_bell_v1_ring(bellm, surf);
			done_once = 1;
			out("rang");
		}
		if (!strcmp(mode, "activate") && !done_once) {
			FILE *f = fopen(arg, "r");
			char token[256] = "";
			if (f) {
				if (fgets(token, sizeof token, f)) {
					xdg_activation_v1_activate(act, token, surf);
					done_once = 1;
					out("activate");
				}
				fclose(f);
			}
		}
		wl_display_flush(dpy);
		if (poll(&pfd, 1, 100) > 0 && wl_display_dispatch(dpy) < 0) return 1;
	}
	return 0;
}
