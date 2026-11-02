#define _POSIX_C_SOURCE 200809L

#include "selftest.h"

#include <stdlib.h>
#include <string.h>
#include <time.h>

#include <wlr/types/wlr_pointer_gestures_v1.h>
#include <wlr/types/wlr_seat.h>

#include "seat.h"
#include "view.h"

struct selftest_step {
	struct cg_server *server;
	char *kind;
	struct wl_event_source *timer;
};

static uint32_t
now_ms(void)
{
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (uint32_t) (ts.tv_sec * 1000 + ts.tv_nsec / 1000000);
}

static int
fire(void *data)
{
	struct selftest_step *step = data;
	struct cg_server *server = step->server;
	struct wlr_seat *seat = server->seat->seat;
	struct wlr_pointer_gestures_v1 *g = server->pointer_gestures;

	/* gesty trafiają do klienta z fokusem wskaźnika – w trybie bez myszy ustawiamy go na pierwszym oknie */
	struct cg_view *view;
	wl_list_for_each (view, &server->views, link) {
		wlr_seat_pointer_notify_enter(seat, view->wlr_surface, 10, 10);
		break;
	}

	const char *k = step->kind;
	if (strncmp(k, "swipe", 5) == 0 && strlen(k) > 7) {
		uint32_t fingers = (uint32_t) (k[5] - '0');
		const char *dir = k + 7;
		double dx = 0, dy = 0;
		if (strcmp(dir, "left") == 0)
			dx = -1;
		else if (strcmp(dir, "right") == 0)
			dx = 1;
		else if (strcmp(dir, "up") == 0)
			dy = -1;
		else if (strcmp(dir, "down") == 0)
			dy = 1;
		wlr_pointer_gestures_v1_send_swipe_begin(g, seat, now_ms(), fingers);
		for (int i = 0; i < 10; i++)
			wlr_pointer_gestures_v1_send_swipe_update(g, seat, now_ms(), dx * 15, dy * 15);
		wlr_pointer_gestures_v1_send_swipe_end(g, seat, now_ms(), false);
		wlr_log(WLR_INFO, "kafel-host: selftest %s", k);
	} else if (strncmp(k, "pinch-", 6) == 0) {
		double end = strcmp(k + 6, "in") == 0 ? 0.5 : 1.7;
		wlr_pointer_gestures_v1_send_pinch_begin(g, seat, now_ms(), 2);
		for (int i = 1; i <= 8; i++)
			wlr_pointer_gestures_v1_send_pinch_update(g, seat, now_ms(), 0, 0, 1.0 + (end - 1.0) * i / 8.0, 0);
		wlr_pointer_gestures_v1_send_pinch_end(g, seat, now_ms(), false);
		wlr_log(WLR_INFO, "kafel-host: selftest %s", k);
	}

	wl_event_source_remove(step->timer);
	free(step->kind);
	free(step);
	return 0;
}

void
selftest_init(struct cg_server *server)
{
	const char *env = getenv("KAFEL_HOST_TEST");
	if (!env || !*env)
		return;

	/* bez prawdziwych urządzeń wejścia klient musi zobaczyć wl_pointer */
	wlr_seat_set_capabilities(server->seat->seat, WL_SEAT_CAPABILITY_POINTER | WL_SEAT_CAPABILITY_KEYBOARD);

	char *copy = strdup(env);
	char *save = NULL;
	for (char *item = strtok_r(copy, ";", &save); item; item = strtok_r(NULL, ";", &save)) {
		char *at = strrchr(item, '@');
		if (!at)
			continue;
		*at = '\0';
		struct selftest_step *step = calloc(1, sizeof(*step));
		step->server = server;
		step->kind = strdup(item);
		step->timer = wl_event_loop_add_timer(wl_display_get_event_loop(server->wl_display), fire, step);
		wl_event_source_timer_update(step->timer, atoi(at + 1));
	}
	free(copy);
}
