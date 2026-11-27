/* HTTPS download (libcurl + mbedtls, CA bundle in romfs). */
#ifndef NET_H
#define NET_H

#include <stddef.h>
#include <stdint.h>

int net_init(void);
void net_exit(void);

/* progress(ctx, received, total) may return non-zero to cancel */
typedef int (*NetProgress)(void *ctx, double received, double total);
int net_get(const char *url, uint8_t **buf, size_t *len, size_t max_len, NetProgress cb, void *ctx, char *err, size_t errsz);

#endif
