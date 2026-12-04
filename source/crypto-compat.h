/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef IPOD_CRYPTO_COMPAT_H
#define IPOD_CRYPTO_COMPAT_H

#include <stddef.h>

/* Rockbox has no stdio streams. Drop libsecp256k1 diagnostic output.
 * The library's failure paths still call abort or the external callbacks. */
#define printf(...) ((void)0)
#define fprintf(...) ((void)0)

void abort(void) __attribute__((noreturn));
size_t strnlen(const char *str, size_t max_size);

#endif
