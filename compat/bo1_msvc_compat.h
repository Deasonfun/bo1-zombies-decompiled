/* Minimal MSVC-compatibility shim for building the decompiled BO1 engine with mingw-w64 GCC. */
#ifndef BO1_MSVC_COMPAT_H
#define BO1_MSVC_COMPAT_H

/* MSVC integer type keywords (used pervasively by the decompiled DemonWare code) */
typedef signed char        __int8;
typedef unsigned char      __uint8;
typedef short              __int16;
typedef unsigned short     __uint16;
typedef int                __int32;
typedef unsigned int       __uint32;
typedef long long          __int64;
typedef unsigned long long __uint64;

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
