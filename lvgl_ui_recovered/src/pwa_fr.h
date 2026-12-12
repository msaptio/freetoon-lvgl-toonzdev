/* pwa_fr.h - custom edition: French for the browser pages (see pwa_fr.c). */
#ifndef PWA_FR_H
#define PWA_FR_H
#include <stddef.h>

/* 1 when the Toon runs in French and `path` is one of the HTML pages. */
int pwa_fr_wanted(const char * path);

/* Translate a complete HTTP response (headers + HTML body). Returns a
 * malloc'd response with a corrected Content-Length, or NULL to send the
 * original unchanged (not HTML, no Content-Length, or out of memory). */
char * pwa_fr_response(const char * resp, size_t n, size_t * out_n);

#endif
