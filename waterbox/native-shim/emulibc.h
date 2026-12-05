/* emulibc.h for the native build: the same odin-core.cpp the guest
 * compiles, with miniBox's allocation and visibility API made plain
 * calloc and nothing. The guest build never sees this file. */
#ifndef _EMULIBC_H
#define _EMULIBC_H

#include <stdlib.h>

#ifdef __cplusplus
#define ECL_EXPORT extern "C" __attribute__((used))
#else
#define ECL_EXPORT __attribute__((used))
#endif
#define ECL_ENTRY
#define ECL_SEALED
#define ECL_INVISIBLE

static inline void *alloc_sealed(size_t size) { return calloc(size, 1); }
static inline void *alloc_invisible(size_t size) { return calloc(size, 1); }
static inline void *alloc_plain(size_t size) { return calloc(size, 1); }

#endif
