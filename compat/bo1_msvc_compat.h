/* Minimal MSVC-compatibility shim for building the decompiled BO1 engine with mingw-w64 GCC. */
#ifndef BO1_MSVC_COMPAT_H
#define BO1_MSVC_COMPAT_H

#include <stddef.h>  // offsetof, size_t (C header on purpose: this file is also force-included into C TUs)
#include <float.h>   // FLT_MAX / DBL_MAX
#include <string.h>  // strncat/strncpy: MSVC pulled these in via <windows.h>

#ifdef __cplusplus
#include <algorithm>
#include <new>       // placement new: DemonWare's containers do `new (&slot) T(value);`
using std::max;  // the decompiled code calls unqualified min()/max() (Windows.h macros on MSVC)
using std::min;
#endif

#include <intrin.h>  // _ReturnAddress and friends (MSVC exposes these via <intrin.h> too)

/* MSVC integer type keywords (used pervasively by the decompiled code).
   These must be macros, not typedefs: the source writes things like `unsigned __int8 dx;` and
   `unsigned __int16 flags`, which MSVC tolerates but which GCC rejects when __intN is a typedef
   ("two or more data types" / the declarator swallows the type name). As macros they collapse to
   `unsigned char`, `unsigned short`, ... which is exactly what the original meant. */
#define __int8   char
#define __int16  short
#define __int32  int
#define __int64  long long
#define __uint8  unsigned char
#define __uint16 unsigned short
#define __uint32 unsigned int
#define __uint64 unsigned long long

/* MSVC sal-ish no-ops that show up in the decompiled headers */
#ifndef __forceinline
#define __forceinline inline __attribute__((always_inline))
#endif
#ifndef __declspec
#define __declspec(x)
#endif
#ifndef _CRT_ALIGN
#define _CRT_ALIGN(x) __attribute__((aligned(x)))
#endif

#endif
