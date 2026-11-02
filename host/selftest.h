#ifndef KH_SELFTEST_H
#define KH_SELFTEST_H

#include "server.h"

/* Tryb testowy (bez sprzętu): KAFEL_HOST_TEST="swipe3-up@4000;pinch-in@6000" – po zadanym czasie (ms) host wysyła
 * klientowi syntetyczny gest gładzika przez zwp_pointer_gestures_v1. Pozwala sprawdzić całą ścieżkę gestów
 * (host -> Kafel -> akcja powłoki) w cage/wlroots headless. */
void selftest_init(struct cg_server *server);

#endif
