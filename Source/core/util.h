//(c) uARM project    https://github.com/uARM-Palm/uARM    uARM@dmitry.gr

#ifndef _UTIL_H_
#define _UTIL_H_


#include <stdio.h>
#include <stdlib.h>

/* CXCE: return to caller on error, no network debugger or target stderr. */
_Noreturn void fail(const char *);
void *core_alloc(size_t);
#define ERR(msg,...) fail(msg)
#ifdef _TINSPIRE
#define fprintf(...) ((void)0)
#endif

#define __builtin_add_overflow_u32			__builtin_add_overflow
#define __builtin_add_overflow_i32			__builtin_add_overflow
#define __builtin_sub_overflow_u32			__builtin_sub_overflow
#define __builtin_sub_overflow_i32			__builtin_sub_overflow


#endif
