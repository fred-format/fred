/*==============================================================================
 Copyright (c) 2020 YaoYuan <ibireme@gmail.com>

 Permission is hereby granted, free of charge, to any person obtaining a copy
 of this software and associated documentation files (the "Software"), to deal
 in the Software without restriction, including without limitation the rights
 to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 copies of the Software, and to permit persons to whom the Software is
 furnished to do so, subject to the following conditions:

 The above copyright notice and this permission notice shall be included in all
 copies or substantial portions of the Software.

 THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 SOFTWARE.
 *============================================================================*/

/**
 @file fred.h
 FRED for C, a fork of yyjson 0.13.0 by YaoYuan.
 */

#ifndef FRED_H
#define FRED_H



/*==============================================================================
 * MARK: - Compile-time Options
 *============================================================================*/

/* Define as 1 to disable JSON reader at compile-time.
   This disables functions with "read" in their name.
   Reduces binary size by about 60%. */
#ifndef FRED_DISABLE_READER
#define FRED_DISABLE_READER 0
#endif

/* Define as 1 to disable JSON writer at compile-time.
   This disables functions with "write" in their name.
   Reduces binary size by about 30%. */
#ifndef FRED_DISABLE_WRITER
#define FRED_DISABLE_WRITER 0
#endif

/* Define as 1 to disable file/fp read and write APIs. */
#ifndef FRED_DISABLE_FILE
#define FRED_DISABLE_FILE 0
#endif

/* Define as 1 to disable JSON Pointer, JSON Patch and JSON Merge Patch.
   This disables functions with "ptr" or "patch" in their name. */
#ifndef FRED_DISABLE_UTILS
#define FRED_DISABLE_UTILS 0
#endif

/* Define as 1 to disable the fast floating-point number conversion in fred.
   Libc's `strtod/snprintf` will be used instead.

   This reduces binary size by about 30%, but significantly slows down the
   floating-point read/write speed. */
#ifndef FRED_DISABLE_FAST_FP_CONV
#define FRED_DISABLE_FAST_FP_CONV 0
#endif

/* Define as 1 to improve performance on architectures that do not support
   unaligned memory access.

   Normally, this does not need to be set manually. */
#ifndef FRED_DISABLE_UNALIGNED_MEMORY_ACCESS
/* auto detected in fred.c */
#endif

/* Define to an integer to set a depth limit for reading. Arrays, objects, tags
   and tag metadata each count as one level. The limit keeps the functions that
   recurse over a document (compare, copy, merge patch) safe on any input.
   0 removes the limit, then these functions may overflow the stack. */
#ifndef FRED_READER_DEPTH_LIMIT
#define FRED_READER_DEPTH_LIMIT 1024
#endif

/* Define to an integer to set a depth limit for writing nested arrays/objects.
   0 disables the policy limit. */
#ifndef FRED_WRITER_DEPTH_LIMIT
#define FRED_WRITER_DEPTH_LIMIT 0
#endif

/* Define as 1 to build without libc (stdlib, string, math, stdio).
   Inline fallbacks for memcpy/memmove/memset/memcmp/strlen are provided.
   Optional `FRED_FREESTANDING_HEADER` for custom replacements.

   `malloc`/`free` are unavailable; pass `fred_alc` per call or define
   `FRED_CUSTOM_ALC`. Also disables file/fp APIs. Cannot be used with
   `FRED_DISABLE_FAST_FP_CONV`. */
#ifndef FRED_FREESTANDING
#define FRED_FREESTANDING 0
#endif

/* Define as 1 to export symbols when building this library as a Windows DLL. */
#ifndef FRED_EXPORTS
#endif

/* Define as 1 to import symbols when using this library as a Windows DLL. */
#ifndef FRED_IMPORTS
#endif

/* Define as 1 to include <stdint.h> for compilers without C99 support. */
#ifndef FRED_HAS_STDINT_H
#endif

/* Define as 1 to include <stdbool.h> for compilers without C99 support. */
#ifndef FRED_HAS_STDBOOL_H
#endif



/*==============================================================================
 * MARK: - Compiler Macros
 *============================================================================*/

/** compiler version (MSVC) */
#ifdef _MSC_VER
#   define FRED_MSC_VER _MSC_VER
#else
#   define FRED_MSC_VER 0
#endif

/** compiler version (GCC) */
#ifdef __GNUC__
#   define FRED_GCC_VER __GNUC__
#   if defined(__GNUC_PATCHLEVEL__)
#       define fred_gcc_available(major, minor, patch) \
            ((__GNUC__ * 10000 + __GNUC_MINOR__ * 100 + __GNUC_PATCHLEVEL__) \
            >= (major * 10000 + minor * 100 + patch))
#   else
#       define fred_gcc_available(major, minor, patch) \
            ((__GNUC__ * 10000 + __GNUC_MINOR__ * 100) \
            >= (major * 10000 + minor * 100 + patch))
#   endif
#else
#   define FRED_GCC_VER 0
#   define fred_gcc_available(major, minor, patch) 0
#endif

/** real gcc check */
#if defined(__GNUC__) && defined(__GNUC_MINOR__) && \
    !defined(__clang__) && !defined(__llvm__) && \
    !defined(__INTEL_COMPILER) && !defined(__ICC) && \
    !defined(__NVCC__) && !defined(__PGI) && !defined(__TINYC__)
#   define FRED_IS_REAL_GCC 1
#else
#   define FRED_IS_REAL_GCC 0
#endif

/** C version (STDC) */
#if defined(__STDC__) && (__STDC__ >= 1) && defined(__STDC_VERSION__)
#   define FRED_STDC_VER __STDC_VERSION__
#else
#   define FRED_STDC_VER 0
#endif

/** C++ version */
#if defined(__cplusplus)
#   define FRED_CPP_VER __cplusplus
#else
#   define FRED_CPP_VER 0
#endif

/** compiler builtin check (since gcc 10.0, clang 2.6, icc 2021) */
#ifndef fred_has_builtin
#   ifdef __has_builtin
#       define fred_has_builtin(x) __has_builtin(x)
#   else
#       define fred_has_builtin(x) 0
#   endif
#endif

/** compiler attribute check (since gcc 5.0, clang 2.9, icc 17) */
#ifndef fred_has_attribute
#   ifdef __has_attribute
#       define fred_has_attribute(x) __has_attribute(x)
#   else
#       define fred_has_attribute(x) 0
#   endif
#endif

/** compiler feature check (since clang 2.6, icc 17) */
#ifndef fred_has_feature
#   ifdef __has_feature
#       define fred_has_feature(x) __has_feature(x)
#   else
#       define fred_has_feature(x) 0
#   endif
#endif

/** include check (since gcc 5.0, clang 2.7, icc 16, msvc 2017 15.3) */
#ifndef fred_has_include
#   ifdef __has_include
#       define fred_has_include(x) __has_include(x)
#   else
#       define fred_has_include(x) 0
#   endif
#endif

/** inline for compiler */
#ifndef fred_inline
#   if FRED_MSC_VER >= 1200
#       define fred_inline __forceinline
#   elif defined(_MSC_VER)
#       define fred_inline __inline
#   elif fred_has_attribute(always_inline) || FRED_GCC_VER >= 4
#       define fred_inline __inline__ __attribute__((always_inline))
#   elif defined(__clang__) || defined(__GNUC__)
#       define fred_inline __inline__
#   elif defined(__cplusplus) || FRED_STDC_VER >= 199901L
#       define fred_inline inline
#   else
#       define fred_inline
#   endif
#endif

/** noinline for compiler */
#ifndef fred_noinline
#   if FRED_MSC_VER >= 1400
#       define fred_noinline __declspec(noinline)
#   elif fred_has_attribute(noinline) || FRED_GCC_VER >= 4
#       define fred_noinline __attribute__((noinline))
#   else
#       define fred_noinline
#   endif
#endif

/** align for compiler */
#ifndef fred_align
#   if FRED_MSC_VER >= 1300
#       define fred_align(x) __declspec(align(x))
#   elif fred_has_attribute(aligned) || defined(__GNUC__)
#       define fred_align(x) __attribute__((aligned(x)))
#   elif FRED_CPP_VER >= 201103L
#       define fred_align(x) alignas(x)
#   else
#       define fred_align(x)
#   endif
#endif

/** likely for compiler */
#ifndef fred_likely
#   if fred_has_builtin(__builtin_expect) || \
    (FRED_GCC_VER >= 4 && FRED_GCC_VER != 5)
#       define fred_likely(expr) __builtin_expect(!!(expr), 1)
#   else
#       define fred_likely(expr) (expr)
#   endif
#endif

/** unlikely for compiler */
#ifndef fred_unlikely
#   if fred_has_builtin(__builtin_expect) || \
    (FRED_GCC_VER >= 4 && FRED_GCC_VER != 5)
#       define fred_unlikely(expr) __builtin_expect(!!(expr), 0)
#   else
#       define fred_unlikely(expr) (expr)
#   endif
#endif

/** assume for compiler */
#undef  fred_assume
#if fred_has_builtin(__builtin_unreachable) || fred_gcc_available(4, 5, 0)
#   define fred_assume(expr) ((expr) ? (void)0 : __builtin_unreachable())
#elif FRED_MSC_VER >= 1300
#   define fred_assume(expr) __assume(expr)
#else
#   define fred_assume(expr) ((void)0)
#endif

/** compile-time constant check for compiler */
#ifndef fred_constant_p
#   if fred_has_builtin(__builtin_constant_p) || (FRED_GCC_VER >= 3)
#       define FRED_HAS_CONSTANT_P 1
#       define fred_constant_p(value) __builtin_constant_p(value)
#   else
#       define FRED_HAS_CONSTANT_P 0
#       define fred_constant_p(value) 0
#   endif
#endif

/** function export */
#ifndef fred_api
#   if defined(_WIN32)
#       if defined(FRED_EXPORTS) && FRED_EXPORTS
#           define fred_api __declspec(dllexport)
#       elif defined(FRED_IMPORTS) && FRED_IMPORTS
#           define fred_api __declspec(dllimport)
#       else
#           define fred_api
#       endif
#   elif fred_has_attribute(visibility) || FRED_GCC_VER >= 4
#       define fred_api __attribute__((visibility("default")))
#   else
#       define fred_api
#   endif
#endif

/** inline function export */
#ifndef fred_api_inline
#   define fred_api_inline static fred_inline
#endif

/** Used to cast away (remove) const qualifier. */
#ifndef fred_constcast
#   define fred_constcast(type) (type)(void *)(size_t)(const void *)
#endif

/** Microsoft Visual C++ 6.0 doesn't support converting number from u64 to f64:
    error C2520: conversion from unsigned __int64 to double not implemented. */
#ifndef FRED_U64_TO_F64_NO_IMPL
#   if (0 < FRED_MSC_VER) && (FRED_MSC_VER <= 1200)
#       define FRED_U64_TO_F64_NO_IMPL 1
#   else
#       define FRED_U64_TO_F64_NO_IMPL 0
#   endif
#endif



/*==============================================================================
 * MARK: - Header Files
 *============================================================================*/

#include <stddef.h> /* for size_t, NULL */
#include <limits.h> /* for CHAR_BIT, *_MAX */
#include <float.h>  /* for floating-point limit macros */

/** freestanding */
#if !FRED_FREESTANDING && !FRED_DISABLE_FILE
#include <stdio.h>  /* for FILE, fopen, fread, fwrite, sprintf */
#endif
#if !FRED_FREESTANDING
#include <stdlib.h> /* for malloc, realloc, free, strtod */
#include <string.h> /* for memcpy, memmove, memset, memcmp, strlen */
#include <math.h>   /* for HUGE_VAL, INFINITY, NAN (no libm required) */
#elif defined(FRED_FREESTANDING_HEADER)
#   include FRED_FREESTANDING_HEADER /* custom replacement for string.h */
#else
#   ifndef memcpy
#       define memcpy(d,s,n)  fred_memcpy(d,s,n)
#   endif
#   ifndef memmove
#       define memmove(d,s,n) fred_memmove(d,s,n)
#   endif
#   ifndef memset
#       define memset(d,v,n)  fred_memset(d,v,n)
#   endif
#   ifndef memcmp
#       define memcmp(a,b,n)  fred_memcmp(a,b,n)
#   endif
#   ifndef strlen
#       define strlen(s)      fred_strlen(s)
#   endif
fred_api_inline void *fred_memcpy(void *d, const void *s, size_t n) {
    char *p = (char *)d; const char *q = (const char *)s;
    while (n--) *p++ = *q++; return d;
}
fred_api_inline void *fred_memmove(void *d, const void *s, size_t n) {
    char *p = (char *)d; const char *q = (const char *)s;
    if (p == q || !n) return d;
    if (p < q) { while (n--) *p++ = *q++; }
    else { p += n; q += n; while (n--) *--p = *--q; }
    return d;
}
fred_api_inline void *fred_memset(void *d, int v, size_t n) {
    char *p = (char *)d, x = (char)v;
    while (n--) *p++ = x; return d;
}
fred_api_inline int fred_memcmp(const void *a, const void *b, size_t n) {
    const unsigned char *p = (const unsigned char *)a;
    const unsigned char *q = (const unsigned char *)b;
    while (n--) { if (*p != *q) return (int)(*p - *q); p++; q++; } return 0;
}
fred_api_inline size_t fred_strlen(const char *s) {
    const char *p = s; while (*p) p++; return (size_t)(p - s);
}
#endif

/** stdint (C89 compatible) */
#if (defined(FRED_HAS_STDINT_H) && FRED_HAS_STDINT_H) || \
    FRED_MSC_VER >= 1600 || FRED_STDC_VER >= 199901L || \
    defined(_STDINT_H) || defined(_STDINT_H_) || \
    defined(__CLANG_STDINT_H) || defined(_STDINT_H_INCLUDED) || \
    fred_has_include(<stdint.h>)
#   include <stdint.h>
#elif defined(_MSC_VER)
#   if _MSC_VER < 1300
        typedef signed char         int8_t;
        typedef signed short        int16_t;
        typedef signed int          int32_t;
        typedef unsigned char       uint8_t;
        typedef unsigned short      uint16_t;
        typedef unsigned int        uint32_t;
        typedef signed __int64      int64_t;
        typedef unsigned __int64    uint64_t;
#   else
        typedef signed __int8       int8_t;
        typedef signed __int16      int16_t;
        typedef signed __int32      int32_t;
        typedef unsigned __int8     uint8_t;
        typedef unsigned __int16    uint16_t;
        typedef unsigned __int32    uint32_t;
        typedef signed __int64      int64_t;
        typedef unsigned __int64    uint64_t;
#   endif
#else
#   if UCHAR_MAX == 0xFFU
        typedef signed char     int8_t;
        typedef unsigned char   uint8_t;
#   else
#       error cannot find 8-bit integer type
#   endif
#   if USHRT_MAX == 0xFFFFU
        typedef unsigned short  uint16_t;
        typedef signed short    int16_t;
#   elif UINT_MAX == 0xFFFFU
        typedef unsigned int    uint16_t;
        typedef signed int      int16_t;
#   else
#       error cannot find 16-bit integer type
#   endif
#   if UINT_MAX == 0xFFFFFFFFUL
        typedef unsigned int    uint32_t;
        typedef signed int      int32_t;
#   elif ULONG_MAX == 0xFFFFFFFFUL
        typedef unsigned long   uint32_t;
        typedef signed long     int32_t;
#   elif USHRT_MAX == 0xFFFFFFFFUL
        typedef unsigned short  uint32_t;
        typedef signed short    int32_t;
#   else
#       error cannot find 32-bit integer type
#   endif
#   if defined(__INT64_TYPE__) && defined(__UINT64_TYPE__)
        typedef __INT64_TYPE__  int64_t;
        typedef __UINT64_TYPE__ uint64_t;
#   elif defined(__GNUC__) || defined(__clang__)
#       if !defined(_SYS_TYPES_H) && !defined(__int8_t_defined)
        __extension__ typedef long long             int64_t;
#       endif
        __extension__ typedef unsigned long long    uint64_t;
#   elif defined(_LONG_LONG) || defined(__MWERKS__) || defined(_CRAYC) || \
        defined(__SUNPRO_C) || defined(__SUNPRO_CC)
        typedef long long           int64_t;
        typedef unsigned long long  uint64_t;
#   elif (defined(__BORLANDC__) && __BORLANDC__ > 0x460) || \
        defined(__WATCOM_INT64__) || defined (__alpha) || defined (__DECC)
        typedef __int64             int64_t;
        typedef unsigned __int64    uint64_t;
#   else
#       error cannot find 64-bit integer type
#   endif
#endif

/** stdbool (C89 compatible) */
#if (defined(FRED_HAS_STDBOOL_H) && FRED_HAS_STDBOOL_H) || \
    FRED_MSC_VER >= 1800 || FRED_STDC_VER >= 199901L || \
    (fred_has_include(<stdbool.h>) && !defined(__STRICT_ANSI__))
#   include <stdbool.h>
#elif !defined(__bool_true_false_are_defined)
#   define __bool_true_false_are_defined 1
#   if defined(__cplusplus)
#       if defined(__GNUC__) && !defined(__STRICT_ANSI__)
#           define _Bool bool
#           if __cplusplus < 201103L
#               define bool bool
#               define false false
#               define true true
#           endif
#       endif
#   else
#       define bool unsigned char
#       define true 1
#       define false 0
#   endif
#endif

/** char bit check */
#if defined(CHAR_BIT)
#   if CHAR_BIT != 8
#       error non 8-bit char is not supported
#   endif
#endif



/*==============================================================================
 * MARK: - Compile Hint Begin
 *============================================================================*/

/* extern "C" begin */
#ifdef __cplusplus
extern "C" {
#endif

/* warning suppress begin */
#if defined(__clang__)
#   pragma clang diagnostic push
#   pragma clang diagnostic ignored "-Wunused-function"
#   pragma clang diagnostic ignored "-Wunused-parameter"
#elif FRED_IS_REAL_GCC
#   if fred_gcc_available(4, 6, 0)
#       pragma GCC diagnostic push
#   endif
#   if fred_gcc_available(4, 2, 0)
#       pragma GCC diagnostic ignored "-Wunused-function"
#       pragma GCC diagnostic ignored "-Wunused-parameter"
#   endif
#elif defined(_MSC_VER)
#   pragma warning(push)
#   pragma warning(disable:4800) /* 'int': forcing value to 'true' or 'false' */
#endif



/*==============================================================================
 * MARK: - Version
 *============================================================================*/

/** The major version of fred. */
#define FRED_VERSION_MAJOR  0

/** The minor version of fred. */
#define FRED_VERSION_MINOR  1

/** The patch version of fred. */
#define FRED_VERSION_PATCH  0

/** The version of fred in hex: `(major << 16) | (minor << 8) | (patch)`. */
#define FRED_VERSION_HEX    0x000100

/** The version string of fred. */
#define FRED_VERSION_STRING "0.1.0"

/** The version of fred in hex, same as `FRED_VERSION_HEX`. */
fred_api uint32_t fred_version(void);



/*==============================================================================
 * MARK: - JSON Types
 *============================================================================*/

/** Type of a value (4 bit: 0-2 and 5). */
typedef uint8_t fred_type;
/** No type, invalid. */
#define FRED_TYPE_NONE        ((uint8_t)0)        /* _____000 */
/** Raw string type, no subtype. */
#define FRED_TYPE_RAW         ((uint8_t)1)        /* _____001 */
/** Null type: `null` literal, no subtype. */
#define FRED_TYPE_NULL        ((uint8_t)2)        /* _____010 */
/** Boolean type, subtype: TRUE, FALSE. */
#define FRED_TYPE_BOOL        ((uint8_t)3)        /* _____011 */
/** Number type, subtype: UINT, SINT, REAL, BIGINT. */
#define FRED_TYPE_NUM         ((uint8_t)4)        /* _____100 */
/** String type, subtype: NONE, NOESC. */
#define FRED_TYPE_STR         ((uint8_t)5)        /* _____101 */
/** Array type, no subtype. */
#define FRED_TYPE_ARR         ((uint8_t)6)        /* _____110 */
/** Object type, no subtype. */
#define FRED_TYPE_OBJ         ((uint8_t)7)        /* _____111 */
/** Date or time, subtype: DATE, TIME, LOCAL, OFFSET. The value is the text. */
#define FRED_TYPE_TEMPORAL    ((uint8_t)0x24)     /* __1__100 */
/** Byte string, no subtype. */
#define FRED_TYPE_BYTES       ((uint8_t)0x25)     /* __1__101 */
/** Tagged value, no subtype. The children are the name, the metadata object
    (when there is one) and the value. */
#define FRED_TYPE_TAG         ((uint8_t)0x26)     /* __1__110 */

/** Subtype of a JSON value (2 bit). */
typedef uint8_t fred_subtype;
/** No subtype. */
#define FRED_SUBTYPE_NONE     ((uint8_t)(0 << 3)) /* ___00___ */
/** False subtype: `false` literal. */
#define FRED_SUBTYPE_FALSE    ((uint8_t)(0 << 3)) /* ___00___ */
/** True subtype: `true` literal. */
#define FRED_SUBTYPE_TRUE     ((uint8_t)(1 << 3)) /* ___01___ */
/** Unsigned integer subtype: `uint64_t`. */
#define FRED_SUBTYPE_UINT     ((uint8_t)(0 << 3)) /* ___00___ */
/** Signed integer subtype: `int64_t`. */
#define FRED_SUBTYPE_SINT     ((uint8_t)(1 << 3)) /* ___01___ */
/** Real number subtype: `double`. */
#define FRED_SUBTYPE_REAL     ((uint8_t)(2 << 3)) /* ___10___ */
/** Integer that does not fit in 64 bits, kept as text. */
#define FRED_SUBTYPE_BIGINT   ((uint8_t)(3 << 3)) /* ___11___ */
/** Date: `2026-12-17`. */
#define FRED_SUBTYPE_DATE     ((uint8_t)(0 << 3)) /* ___00___ */
/** Local time: `14:35:54.83`. */
#define FRED_SUBTYPE_TIME     ((uint8_t)(1 << 3)) /* ___01___ */
/** Local date-time: `2026-12-17T14:35:54`. */
#define FRED_SUBTYPE_LOCAL    ((uint8_t)(2 << 3)) /* ___10___ */
/** Offset date-time: `2026-12-17T14:35:54Z`. */
#define FRED_SUBTYPE_OFFSET   ((uint8_t)(3 << 3)) /* ___11___ */
/** String that does not need to be escaped for writing (internal use). */
#define FRED_SUBTYPE_NOESC    ((uint8_t)(1 << 3)) /* ___01___ */

/** The mask used to extract the type of a JSON value. */
#define FRED_TYPE_MASK        ((uint8_t)0x27)     /* __1__111 */
/** The position of the subtype: the number of low bits used by the type. */
#define FRED_TYPE_BIT         ((uint8_t)3)
/** The mask used to extract the subtype of a JSON value. */
#define FRED_SUBTYPE_MASK     ((uint8_t)0x18)     /* ___11___ */
/** The number of bits used by the subtype. */
#define FRED_SUBTYPE_BIT      ((uint8_t)2)
/** The mask used to extract the reserved bits of a JSON value. */
#define FRED_RESERVED_MASK    ((uint8_t)0xC0)     /* 11______ */
/** The number of reserved bits. */
#define FRED_RESERVED_BIT     ((uint8_t)2)
/** The mask used to extract the tag of a JSON value. */
#define FRED_TAG_MASK         ((uint8_t)0xFF)     /* 11111111 */
/** The number of bits used by the tag. */
#define FRED_TAG_BIT          ((uint8_t)8)

/** Padding size for JSON reader. */
#define FRED_PADDING_SIZE     4



/*==============================================================================
 * MARK: - Allocator
 *============================================================================*/

/**
 A memory allocator.

 Typically you don't need to use it, unless you want to customize your own
 memory allocator.
 */
typedef struct fred_alc {
    /** Same as libc's malloc(size), should not be NULL. */
    void *(*malloc)(void *ctx, size_t size);
    /** Same as libc's realloc(ptr, size), should not be NULL. */
    void *(*realloc)(void *ctx, void *ptr, size_t old_size, size_t size);
    /** Same as libc's free(ptr), should not be NULL. */
    void (*free)(void *ctx, void *ptr);
    /** A context for malloc/realloc/free, can be NULL. */
    void *ctx;
} fred_alc;

/**
 A pool allocator uses fixed length pre-allocated memory.

 This allocator may be used to avoid malloc/realloc calls. The pre-allocated
 memory should be held by the caller. The maximum amount of memory required to
 read a JSON can be calculated using the `fred_read_max_memory_usage()`
 function, but the amount of memory required to write a JSON cannot be directly
 calculated.

 This is not a general-purpose allocator. It is designed to handle a single JSON
 document at a time. If it is used for overly complex memory tasks, such as
 parsing multiple JSON documents using the same allocator but releasing only a
 few of them, it may cause memory fragmentation, resulting in performance
 degradation and memory waste.

 @param alc The allocator to be initialized.
    If `alc` is NULL, returns false.
    If `buf` or `size` is invalid, this will be set to an empty allocator.
 @param buf The buffer memory for this allocator.
    If `buf` is NULL, returns false.
 @param size The size of `buf`, in bytes.
    If `size` is less than 8 words (32/64 bytes on 32/64-bit OS),
    returns false.
 @return true if the `alc` has been successfully initialized.

 @b Example
 @code
    // parse JSON with stack memory
    char buf[1024];
    fred_alc alc;
    fred_alc_pool_init(&alc, buf, 1024);

    const char *json = "{\"name\":\"Helvetica\",\"size\":16}";
    fred_doc *doc = fred_read_opts(json, strlen(json), 0, &alc, NULL);
    // the memory of `doc` is on the stack
 @endcode

 @warning This Allocator is not thread-safe.
 */
fred_api bool fred_alc_pool_init(fred_alc *alc, void *buf, size_t size);

/**
 A dynamic allocator.

 This allocator has a similar usage to the pool allocator above. However, when
 there is not enough memory, this allocator will dynamically request more memory
 using libc's `malloc` function, and frees it all at once when it is destroyed.

 @return A new dynamic allocator, or NULL if memory allocation failed.
 @note The returned value should be freed with `fred_alc_dyn_free()`.

 @warning This Allocator is not thread-safe.
 */
fred_api fred_alc *fred_alc_dyn_new(void);

/**
 Free a dynamic allocator which is created by `fred_alc_dyn_new()`.
 @param alc The dynamic allocator to be destroyed.
 */
fred_api void fred_alc_dyn_free(fred_alc *alc);



/*==============================================================================
 * MARK: - Text Locating
 *============================================================================*/

/**
 Locate the line and column number for a byte position in a string.
 This can be used to get better description for error position.

 @param str The input string.
 @param len The byte length of the input string.
 @param pos The byte position within the input string.
 @param line A pointer to receive the line number, starting from 1.
 @param col  A pointer to receive the column number, starting from 1.
 @param chr  A pointer to receive the character index, starting from 0.
 @return true on success, false if `str` is NULL or `pos` is out of bounds.
 @note Line/column/character are calculated based on Unicode characters for
    compatibility with text editors. For multi-byte UTF-8 characters,
    the returned value may not directly correspond to the byte position.
 */
fred_api bool fred_locate_pos(const char *str, size_t len, size_t pos,
                                  size_t *line, size_t *col, size_t *chr);



/*==============================================================================
 * MARK: - JSON Structure
 *============================================================================*/

/**
 An immutable document for reading JSON.
 This document holds memory for all its JSON values and strings. When it is no
 longer used, the user should call `fred_doc_free()` to free its memory.
 */
typedef struct fred_doc fred_doc;

/**
 An immutable value for reading JSON.
 A JSON Value has the same lifetime as its document. The memory is held by its
 document and cannot be freed alone.
 */
typedef struct fred_val fred_val;

/**
 A mutable document for building JSON.
 This document holds memory for all its JSON values and strings. When it is no
 longer used, the user should call `fred_mut_doc_free()` to free its memory.
 */
typedef struct fred_mut_doc fred_mut_doc;

/**
 A mutable value for building JSON.
 A JSON Value has the same lifetime as its document. The memory is held by its
 document and cannot be freed alone.
 */
typedef struct fred_mut_val fred_mut_val;



/*==============================================================================
 * MARK: - JSON Reader API
 *============================================================================*/

/** Run-time options for JSON reader. */
typedef uint32_t fred_read_flag;

/** Default option. Read every FRED text, and nothing else:
    - Read positive integer as uint64_t.
    - Read negative integer as int64_t.
    - Read integer which cannot fit in uint64_t or int64_t as BIGINT (text).
    - Read other numbers as double with round-to-nearest mode.
    - Report error if a finite number is infinity when read as double.
    - Report error if the text contains invalid UTF-8, or a BOM.
    - Report error if a string has an escaped lone surrogate.
    - Keep every member of an object with repeated keys; `fred_obj_get()`
      returns the last one. An object extended with appends (`{...} * k: v`)
      has no repeated keys: a later value replaces the earlier one.
    There are no flags to accept more than FRED. */
/** Read the input data in-situ.
    This option allows the reader to modify and use input data to store string
    values, which can increase reading speed slightly.
    The caller should hold the input data before freeing the document.
    The input data must be padded by at least `FRED_PADDING_SIZE` bytes.
    For example: `[1,2]` should be `[1,2]\0\0\0\0`, input length should be 5. */
static const fred_read_flag FRED_READ_INSITU                    = 1 << 0;

/** Stop when done instead of issuing an error if there's additional content
    after a document. This option may be used to parse small pieces of JSON
    in larger data, such as `NDJSON`.
    Appends belong to the document: after an array or an object the reader
    looks past whitespace and comments for a `*`.
    With `FRED_READ_INSITU`, the byte after the document may be set to 0 if the
    document ends in a date, a tag name or a number kept as text. Copy that byte
    before the call if it starts the next document. */
static const fred_read_flag FRED_READ_STOP_WHEN_DONE            = 1 << 1;

/** Read all finite numbers as raw strings (value with `FRED_TYPE_RAW` type).
    The text is the one in the input, with its `_` and its base prefix. */
static const fred_read_flag FRED_READ_NUMBER_AS_RAW             = 1 << 5;

/** Allow UTF-8 BOM and skip it before parsing if any. */
static const fred_read_flag FRED_READ_ALLOW_BOM                 = 1 << 8;

/** Result code for JSON reader. */
typedef uint32_t fred_read_code;

/** Success, no error. */
static const fred_read_code FRED_READ_SUCCESS                       = 0;

/** Invalid parameter, such as NULL input string or 0 input length. */
static const fred_read_code FRED_READ_ERROR_INVALID_PARAMETER       = 1;

/** Memory allocation failed. */
static const fred_read_code FRED_READ_ERROR_MEMORY_ALLOCATION       = 2;

/** Input JSON string is empty. */
static const fred_read_code FRED_READ_ERROR_EMPTY_CONTENT           = 3;

/** Unexpected content after document, such as `[123]abc`. */
static const fred_read_code FRED_READ_ERROR_UNEXPECTED_CONTENT      = 4;

/** Unexpected end of input, the parsed part is valid, such as `[123`. */
static const fred_read_code FRED_READ_ERROR_UNEXPECTED_END          = 5;

/** Unexpected character inside the document, such as `[abc]`. */
static const fred_read_code FRED_READ_ERROR_UNEXPECTED_CHARACTER    = 6;

/** Invalid structure, such as `[1,,2]`. */
static const fred_read_code FRED_READ_ERROR_JSON_STRUCTURE          = 7;

/** Invalid comment, such as invalid UTF-8 inside a comment. */
static const fred_read_code FRED_READ_ERROR_INVALID_COMMENT         = 8;

/** Invalid number, such as `123.e12`, `000`. */
static const fred_read_code FRED_READ_ERROR_INVALID_NUMBER          = 9;

/** Invalid string, such as invalid escaped character inside a string. Also
    for raw strings, byte strings and identifiers. */
static const fred_read_code FRED_READ_ERROR_INVALID_STRING          = 10;

/** Invalid JSON literal, such as `truu`. */
static const fred_read_code FRED_READ_ERROR_LITERAL                 = 11;

/** Failed to open a file. */
static const fred_read_code FRED_READ_ERROR_FILE_OPEN               = 12;

/** Failed to read a file. */
static const fred_read_code FRED_READ_ERROR_FILE_READ               = 13;

/** Invalid date or time, such as `2026-02-30`. */
static const fred_read_code FRED_READ_ERROR_INVALID_TEMPORAL        = 14;

/** Read depth limit exceeded. */
static const fred_read_code FRED_READ_ERROR_DEPTH                   = 15;

/** Invalid tag, such as `.null 1` or `a ()` without a value. */
static const fred_read_code FRED_READ_ERROR_INVALID_TAG             = 16;

/** Error information for JSON reader. */
typedef struct fred_read_err {
    /** Error code, see `fred_read_code` for all possible values. */
    fred_read_code code;
    /** Error message, constant, no need to free (NULL if success). */
    const char *msg;
    /** Error byte position for input data (0 if success). */
    size_t pos;
} fred_read_err;



#if !defined(FRED_DISABLE_READER) || !FRED_DISABLE_READER

/**
 Read JSON with options.

 This function is thread-safe when:
 1. The `dat` is not modified by other threads.
 2. The `alc` is thread-safe or NULL.

 @param dat The JSON data (UTF-8 without BOM), null-terminator is not required.
    If `dat` is NULL, returns NULL.
    The `dat` will not be modified without the flag `FRED_READ_INSITU`, so you
    can pass a `const char *` string and cast it to `char *` if you don't use
    the `FRED_READ_INSITU` flag.
 @param len The length of JSON data in bytes.
    If `len` is 0, returns NULL.
 @param flg The JSON read options.
    Multiple options can be combined with `|` operator. 0 means no options.
 @param alc The memory allocator used by JSON reader.
    Pass NULL to use the libc's default allocator.
 @param err A pointer to receive error information.
    Pass NULL if you don't need error information.
 @return A new JSON document, or NULL if an error occurs.
    When it's no longer needed, it should be freed with `fred_doc_free()`.
 */
fred_api fred_doc *fred_read_opts(char *dat,
                                        size_t len,
                                        fred_read_flag flg,
                                        const fred_alc *alc,
                                        fred_read_err *err);

#if !FRED_FREESTANDING && !FRED_DISABLE_FILE

/**
 Read a JSON file.

 This function is thread-safe when:
 1. The file is not modified by other threads.
 2. The `alc` is thread-safe or NULL.

 @param path The JSON file's path.
    This should be a null-terminated string using the system's native encoding.
    If `path` is NULL or invalid, returns NULL.
 @param flg The JSON read options.
    Multiple options can be combined with `|` operator. 0 means no options.
 @param alc The memory allocator used by JSON reader.
    Pass NULL to use the libc's default allocator.
 @param err A pointer to receive error information.
    Pass NULL if you don't need error information.
 @return A new JSON document, or NULL if an error occurs.
    When it's no longer needed, it should be freed with `fred_doc_free()`.

 @warning On 32-bit operating system, files larger than 2GB may fail to read.
 */
fred_api fred_doc *fred_read_file(const char *path,
                                        fred_read_flag flg,
                                        const fred_alc *alc,
                                        fred_read_err *err);

/**
 Read JSON from a file pointer.

 @param fp The file pointer.
    The data will be read from the current position of the FILE to the end.
    If `fp` is NULL or invalid, returns NULL.
 @param flg The JSON read options.
    Multiple options can be combined with `|` operator. 0 means no options.
 @param alc The memory allocator used by JSON reader.
    Pass NULL to use the libc's default allocator.
 @param err A pointer to receive error information.
    Pass NULL if you don't need error information.
 @return A new JSON document, or NULL if an error occurs.
    When it's no longer needed, it should be freed with `fred_doc_free()`.

 @warning On 32-bit operating system, files larger than 2GB may fail to read.
 */
fred_api fred_doc *fred_read_fp(FILE *fp,
                                      fred_read_flag flg,
                                      const fred_alc *alc,
                                      fred_read_err *err);

#endif /* !FRED_FREESTANDING && !FRED_DISABLE_FILE */

/**
 Read a JSON string.

 This function is thread-safe.

 @param dat The JSON data (UTF-8 without BOM), null-terminator is not required.
    If `dat` is NULL, returns NULL.
 @param len The length of JSON data in bytes.
    If `len` is 0, returns NULL.
 @param flg The JSON read options.
    Multiple options can be combined with `|` operator. 0 means no options.
 @return A new JSON document, or NULL if an error occurs.
    When it's no longer needed, it should be freed with `fred_doc_free()`.
 */
fred_api_inline fred_doc *fred_read(const char *dat,
                                          size_t len,
                                          fred_read_flag flg) {
    flg &= ~FRED_READ_INSITU; /* const string cannot be modified */
    return fred_read_opts((char *)(void *)(size_t)(const void *)dat,
                            len, flg, NULL, NULL);
}



/**
 Returns the maximum memory usage to read a JSON document.

 You may use this value to avoid malloc() or calloc() call inside the reader
 to get better performance, or read multiple JSON with one piece of memory.

 @param len The length of JSON data in bytes.
 @param flg The JSON read options.
 @return The maximum memory size to read this JSON, or 0 if overflow.
 @note An object with appends (`{...} * k: v`) needs a list of its members, and
    a second copy of the values if an append replaces a member. Double the
    returned size to read these with a fixed pool.

 @b Example
 @code
    // read multiple JSON with same pre-allocated memory

    char *dat1, *dat2, *dat3; // JSON data
    size_t len1, len2, len3; // JSON length
    size_t max_len = MAX(len1, MAX(len2, len3));
    fred_doc *doc;

    // use one allocator for multiple JSON
    size_t size = fred_read_max_memory_usage(max_len, 0);
    void *buf = malloc(size);
    fred_alc alc;
    fred_alc_pool_init(&alc, buf, size);

    // no more malloc() or realloc() call during reading
    doc = fred_read_opts(dat1, len1, 0, &alc, NULL);
    fred_doc_free(doc);
    doc = fred_read_opts(dat2, len2, 0, &alc, NULL);
    fred_doc_free(doc);
    doc = fred_read_opts(dat3, len3, 0, &alc, NULL);
    fred_doc_free(doc);

    free(buf);
 @endcode
 @see fred_alc_pool_init()
 */
fred_api_inline size_t fred_read_max_memory_usage(size_t len,
                                                      fred_read_flag flg) {
    /*
     1. A text has at most one value per byte, for example: `[.a .a]` is 7
        bytes and 7 values (a tag, its name and its null). An open tag that
        holds an open container, such as `a[a[a[`, adds one for each level.
     2. fred uses 16 bytes per value, see struct fred_val.
     3. fred use dynamic memory with a growth factor of 1.5.

     The max memory size is ((json_size + depth) * 16 * 1.5 + padding).
     */
    size_t mul = (size_t)24 + !(flg & FRED_READ_INSITU);
    size_t pad = 512;
    size_t max = (size_t)(~(size_t)0);
    size_t dep = len;
#if FRED_READER_DEPTH_LIMIT
    if (dep > (size_t)FRED_READER_DEPTH_LIMIT) dep = FRED_READER_DEPTH_LIMIT;
#endif
    if (flg & FRED_READ_STOP_WHEN_DONE) len = len < 256 ? 256 : len;
    if (len >= (max - pad) / mul / 2) return 0;
    return len * mul + dep * 24 + pad;
}

/**
 Read a FRED number, such as `-1.5e3`, `1_000`, `0xFF`, `inf` or `nan`.

 This function is thread-safe when data is not modified by other threads.

 @param dat The JSON data (UTF-8 without BOM), null-terminator is required.
    If `dat` is NULL, returns NULL.
 @param val The output value where result is stored.
    If `val` is NULL, returns NULL.
    The value will hold either UINT or SINT or REAL or BIGINT number. The text
    of a BIGINT points into `dat`; a BIGINT with `_` is an error here.
 @param flg The JSON read options.
    Multiple options can be combined with `|` operator. 0 means no options.
    Supports `FRED_READ_NUMBER_AS_RAW`.
 @param alc The memory allocator used for a long number with `_`.
    Pass NULL to use the libc's default allocator.
 @param err A pointer to receive error information.
    Pass NULL if you don't need error information.
 @return If successful, a pointer to the character after the last character
    used in the conversion, NULL if an error occurs.
 */
fred_api const char *fred_read_number(const char *dat,
                                          fred_val *val,
                                          fred_read_flag flg,
                                          const fred_alc *alc,
                                          fred_read_err *err);

/** Same as `fred_read_number()`. */
fred_api_inline const char *fred_mut_read_number(const char *dat,
                                                     fred_mut_val *val,
                                                     fred_read_flag flg,
                                                     const fred_alc *alc,
                                                     fred_read_err *err) {
    return fred_read_number(dat, (fred_val *)val, flg, alc, err);
}

#endif /* FRED_DISABLE_READER) */



/*==============================================================================
 * MARK: - JSON Writer API
 *============================================================================*/

/** Run-time options for JSON writer. */
typedef uint32_t fred_write_flag;

/** Default option:
    - Write minify. Data that JSON can represent is written as JSON text.
    - Write inf and nan as `inf`, `-inf` and `nan`.
    - Write tags, dates and byte strings as FRED.
    - Report error on invalid UTF-8 string.
    - Do not escape unicode or slash. */
static const fred_write_flag FRED_WRITE_NOFLAG                  = 0;

/** Write JSON pretty with 4 space indent. */
static const fred_write_flag FRED_WRITE_PRETTY                  = 1 << 0;

/** Escape unicode as `uXXXX`, make the output ASCII only. */
static const fred_write_flag FRED_WRITE_ESCAPE_UNICODE          = 1 << 1;

/** Escape '/' as '\/'. */
static const fred_write_flag FRED_WRITE_ESCAPE_SLASHES          = 1 << 2;

/** Write inf and nan number as null literal. */
static const fred_write_flag FRED_WRITE_INF_AND_NAN_AS_NULL     = 1 << 4;

/** Write JSON pretty with 2 space indent.
    This flag will override `FRED_WRITE_PRETTY` flag. */
static const fred_write_flag FRED_WRITE_PRETTY_TWO_SPACES       = 1 << 6;

/** Adds a newline character `\n` at the end of the JSON.
    This can be helpful for text editors or NDJSON. */
static const fred_write_flag FRED_WRITE_NEWLINE_AT_END          = 1 << 7;

/** Use lowercase hex digits in `\uXXXX` escape sequences instead of the default
    uppercase. Only effective when `FRED_WRITE_ESCAPE_UNICODE` is also set. */
static const fred_write_flag FRED_WRITE_LOWERCASE_HEX           = 1 << 8;

/** Write the keys that are identifiers without quotes, such as `{a:1}`. Other
    keys keep the quotes. With `FRED_WRITE_ESCAPE_UNICODE`, a key that is not
    ASCII keeps them too, since an identifier has no escapes. */
static const fred_write_flag FRED_WRITE_BARE_KEYS               = 1 << 9;



/** The highest 8 bits of `fred_write_flag` and real number value's `tag`
    are reserved for controlling the output format of floating-point numbers. */
#define FRED_WRITE_FP_FLAG_BITS 8

/** The highest 4 bits of flag are reserved for precision value. */
#define FRED_WRITE_FP_PREC_BITS 4

/** Write floating-point number using fixed-point notation.
    - This is similar to ECMAScript `Number.prototype.toFixed(prec)`,
      but with trailing zeros removed. The `prec` ranges from 1 to 15.
    - This will produce shorter output but may lose some precision. */
#define FRED_WRITE_FP_TO_FIXED(prec) ((fred_write_flag)( \
    (uint32_t)((uint32_t)(prec)) << (32 - 4) ))

/** Write floating-point numbers using single-precision (float).
    - This casts `double` to `float` before serialization.
    - This will produce shorter output, but may lose some precision.
    - This flag is ignored if `FRED_WRITE_FP_TO_FIXED(prec)` is also used. */
#define FRED_WRITE_FP_TO_FLOAT ((fred_write_flag)(1 << (32 - 5)))



/** Result code for JSON writer */
typedef uint32_t fred_write_code;

/** Success, no error. */
static const fred_write_code FRED_WRITE_SUCCESS                     = 0;

/** Invalid parameter, such as NULL document. */
static const fred_write_code FRED_WRITE_ERROR_INVALID_PARAMETER     = 1;

/** Memory allocation failed. */
static const fred_write_code FRED_WRITE_ERROR_MEMORY_ALLOCATION     = 2;

/** Invalid value type in JSON document. */
static const fred_write_code FRED_WRITE_ERROR_INVALID_VALUE_TYPE    = 3;

/* 4 is NAN_OR_INF in yyjson. FRED has inf and nan, so it cannot happen. */

/** Failed to open a file. */
static const fred_write_code FRED_WRITE_ERROR_FILE_OPEN             = 5;

/** Failed to write a file. */
static const fred_write_code FRED_WRITE_ERROR_FILE_WRITE            = 6;

/** Invalid unicode in string. */
static const fred_write_code FRED_WRITE_ERROR_INVALID_STRING        = 7;

/** Nesting depth limit exceeded. */
static const fred_write_code FRED_WRITE_ERROR_DEPTH                 = 8;

/** Invalid tag: the name is not an identifier or is a keyword, the metadata
    is not an object, or there is no value. */
static const fred_write_code FRED_WRITE_ERROR_INVALID_TAG           = 9;

/** Error information for JSON writer. */
typedef struct fred_write_err {
    /** Error code, see `fred_write_code` for all possible values. */
    fred_write_code code;
    /** Error message, constant, no need to free (NULL if success). */
    const char *msg;
} fred_write_err;



#if !defined(FRED_DISABLE_WRITER) || !FRED_DISABLE_WRITER

/*==============================================================================
 * MARK: - JSON Document Writer API
 *============================================================================*/

/**
 Write a document to JSON string with options.

 This function is thread-safe when:
 The `alc` is thread-safe or NULL.

 @param doc The JSON document.
    If `doc` is NULL or has no root, returns NULL.
 @param flg The JSON write options.
    Multiple options can be combined with `|` operator. 0 means no options.
 @param alc The memory allocator used by JSON writer.
    Pass NULL to use the libc's default allocator.
 @param len A pointer to receive output length in bytes (not including the
    null-terminator). Pass NULL if you don't need length information.
 @param err A pointer to receive error information.
    Pass NULL if you don't need error information.
 @return A new JSON string, or NULL if an error occurs.
    This string is encoded as UTF-8 with a null-terminator.
    When it's no longer needed, it should be freed with free() or alc->free().
 */
fred_api char *fred_write_opts(const fred_doc *doc,
                                   fred_write_flag flg,
                                   const fred_alc *alc,
                                   size_t *len,
                                   fred_write_err *err);

#if !FRED_FREESTANDING && !FRED_DISABLE_FILE

/**
 Write a document to JSON file with options.

 This function is thread-safe when:
 1. The file is not accessed by other threads.
 2. The `alc` is thread-safe or NULL.

 @param path The JSON file's path.
    This should be a null-terminated string using the system's native encoding.
    If `path` is NULL or invalid, returns false.
    If the file is not empty, its content is discarded.
 @param doc The JSON document.
    If `doc` is NULL or has no root, returns false.
 @param flg The JSON write options.
    Multiple options can be combined with `|` operator. 0 means no options.
 @param alc The memory allocator used by JSON writer.
    Pass NULL to use the libc's default allocator.
 @param err A pointer to receive error information.
    Pass NULL if you don't need error information.
 @return true if successful, false if an error occurs.

 @warning On 32-bit operating system, files larger than 2GB may fail to write.
 */
fred_api bool fred_write_file(const char *path,
                                  const fred_doc *doc,
                                  fred_write_flag flg,
                                  const fred_alc *alc,
                                  fred_write_err *err);

/**
 Write a document to file pointer with options.

 @param fp The file pointer.
    The data will be written to the current position of the file.
    If `fp` is NULL or invalid, returns false.
 @param doc The JSON document.
    If `doc` is NULL or has no root, returns false.
 @param flg The JSON write options.
    Multiple options can be combined with `|` operator. 0 means no options.
 @param alc The memory allocator used by JSON writer.
    Pass NULL to use the libc's default allocator.
 @param err A pointer to receive error information.
    Pass NULL if you don't need error information.
 @return true if successful, false if an error occurs.

 @warning On 32-bit operating system, files larger than 2GB may fail to write.
 */
fred_api bool fred_write_fp(FILE *fp,
                                const fred_doc *doc,
                                fred_write_flag flg,
                                const fred_alc *alc,
                                fred_write_err *err);

#endif /* !FRED_FREESTANDING && !FRED_DISABLE_FILE */

/**
 Write a document into a buffer.

 This function does not allocate memory, but the buffer must be larger than the
 final JSON size to allow temporary space. See `API.md` for details.

 @param buf The output buffer.
    If `buf` is NULL, returns 0.
 @param buf_len The buffer length.
    If `buf_len` is too small, returns 0.
 @param doc The JSON document.
    If `doc` is NULL or has no root, returns 0.
 @param flg The JSON write options.
    Multiple options can be combined with `|` operator. 0 means no options.
 @param err A pointer to receive error information.
    Pass NULL if you don't need error information.
 @return The number of bytes written (excluding the null terminator),
    or 0 on failure.
 */
fred_api size_t fred_write_buf(char *buf, size_t buf_len,
                                   const fred_doc *doc,
                                   fred_write_flag flg,
                                   fred_write_err *err);

/**
 Write a document to JSON string.

 This function is thread-safe.

 @param doc The JSON document.
    If `doc` is NULL or has no root, returns NULL.
 @param flg The JSON write options.
    Multiple options can be combined with `|` operator. 0 means no options.
 @param len A pointer to receive output length in bytes (not including the
    null-terminator). Pass NULL if you don't need length information.
 @return A new JSON string, or NULL if an error occurs.
    This string is encoded as UTF-8 with a null-terminator.
    When it's no longer needed, it should be freed with free().
 */
fred_api_inline char *fred_write(const fred_doc *doc,
                                     fred_write_flag flg,
                                     size_t *len) {
    return fred_write_opts(doc, flg, NULL, len, NULL);
}



/**
 Write a document to JSON string with options.

 This function is thread-safe when:
 1. The `doc` is not modified by other threads.
 2. The `alc` is thread-safe or NULL.

 @param doc The mutable JSON document.
    If `doc` is NULL or has no root, returns NULL.
 @param flg The JSON write options.
    Multiple options can be combined with `|` operator. 0 means no options.
 @param alc The memory allocator used by JSON writer.
    Pass NULL to use the libc's default allocator.
 @param len A pointer to receive output length in bytes (not including the
    null-terminator). Pass NULL if you don't need length information.
 @param err A pointer to receive error information.
    Pass NULL if you don't need error information.
 @return A new JSON string, or NULL if an error occurs.
    This string is encoded as UTF-8 with a null-terminator.
    When it's no longer needed, it should be freed with free() or alc->free().
 */
fred_api char *fred_mut_write_opts(const fred_mut_doc *doc,
                                       fred_write_flag flg,
                                       const fred_alc *alc,
                                       size_t *len,
                                       fred_write_err *err);

#if !FRED_FREESTANDING && !FRED_DISABLE_FILE

/**
 Write a document to JSON file with options.

 This function is thread-safe when:
 1. The file is not accessed by other threads.
 2. The `doc` is not modified by other threads.
 3. The `alc` is thread-safe or NULL.

 @param path The JSON file's path.
    This should be a null-terminated string using the system's native encoding.
    If `path` is NULL or invalid, returns false.
    If the file is not empty, its content is discarded.
 @param doc The mutable JSON document.
    If `doc` is NULL or has no root, returns false.
 @param flg The JSON write options.
    Multiple options can be combined with `|` operator. 0 means no options.
 @param alc The memory allocator used by JSON writer.
    Pass NULL to use the libc's default allocator.
 @param err A pointer to receive error information.
    Pass NULL if you don't need error information.
 @return true if successful, false if an error occurs.

 @warning On 32-bit operating system, files larger than 2GB may fail to write.
 */
fred_api bool fred_mut_write_file(const char *path,
                                      const fred_mut_doc *doc,
                                      fred_write_flag flg,
                                      const fred_alc *alc,
                                      fred_write_err *err);

/**
 Write a document to file pointer with options.

 @param fp The file pointer.
    The data will be written to the current position of the file.
    If `fp` is NULL or invalid, returns false.
 @param doc The mutable JSON document.
    If `doc` is NULL or has no root, returns false.
 @param flg The JSON write options.
    Multiple options can be combined with `|` operator. 0 means no options.
 @param alc The memory allocator used by JSON writer.
    Pass NULL to use the libc's default allocator.
 @param err A pointer to receive error information.
    Pass NULL if you don't need error information.
 @return true if successful, false if an error occurs.

 @warning On 32-bit operating system, files larger than 2GB may fail to write.
 */
fred_api bool fred_mut_write_fp(FILE *fp,
                                    const fred_mut_doc *doc,
                                    fred_write_flag flg,
                                    const fred_alc *alc,
                                    fred_write_err *err);

#endif /* !FRED_FREESTANDING && !FRED_DISABLE_FILE */

/**
 Write a document into a buffer.

 This function does not allocate memory, but the buffer must be larger than the
 final JSON size to allow temporary space. See `API.md` for details.

 @param buf The output buffer.
    If `buf` is NULL, returns 0.
 @param buf_len The buffer length.
    If `buf_len` is too small, returns 0.
 @param doc The JSON document.
    If `doc` is NULL or has no root, returns 0.
 @param flg The JSON write options.
    Multiple options can be combined with `|` operator. 0 means no options.
 @param err A pointer to receive error information.
    Pass NULL if you don't need error information.
 @return The number of bytes written (excluding the null terminator),
    or 0 on failure.
 */
fred_api size_t fred_mut_write_buf(char *buf, size_t buf_len,
                                       const fred_mut_doc *doc,
                                       fred_write_flag flg,
                                       fred_write_err *err);

/**
 Write a document to JSON string.

 This function is thread-safe when:
 The `doc` is not modified by other threads.

 @param doc The JSON document.
    If `doc` is NULL or has no root, returns NULL.
 @param flg The JSON write options.
    Multiple options can be combined with `|` operator. 0 means no options.
 @param len A pointer to receive output length in bytes (not including the
    null-terminator). Pass NULL if you don't need length information.
 @return A new JSON string, or NULL if an error occurs.
    This string is encoded as UTF-8 with a null-terminator.
    When it's no longer needed, it should be freed with free().
 */
fred_api_inline char *fred_mut_write(const fred_mut_doc *doc,
                                         fred_write_flag flg,
                                         size_t *len) {
    return fred_mut_write_opts(doc, flg, NULL, len, NULL);
}



/*==============================================================================
 * MARK: - JSON Value Writer API
 *============================================================================*/

/**
 Write a value to JSON string with options.

 This function is thread-safe when:
 The `alc` is thread-safe or NULL.

 @param val The JSON root value.
    If `val` is NULL, returns NULL.
 @param flg The JSON write options.
    Multiple options can be combined with `|` operator. 0 means no options.
 @param alc The memory allocator used by JSON writer.
    Pass NULL to use the libc's default allocator.
 @param len A pointer to receive output length in bytes (not including the
    null-terminator). Pass NULL if you don't need length information.
 @param err A pointer to receive error information.
    Pass NULL if you don't need error information.
 @return A new JSON string, or NULL if an error occurs.
    This string is encoded as UTF-8 with a null-terminator.
    When it's no longer needed, it should be freed with free() or alc->free().
 */
fred_api char *fred_val_write_opts(const fred_val *val,
                                       fred_write_flag flg,
                                       const fred_alc *alc,
                                       size_t *len,
                                       fred_write_err *err);

#if !FRED_FREESTANDING && !FRED_DISABLE_FILE

/**
 Write a value to JSON file with options.

 This function is thread-safe when:
 1. The file is not accessed by other threads.
 2. The `alc` is thread-safe or NULL.

 @param path The JSON file's path.
    This should be a null-terminated string using the system's native encoding.
    If `path` is NULL or invalid, returns false.
    If the file is not empty, its content is discarded.
 @param val The JSON root value.
    If `val` is NULL, returns false.
 @param flg The JSON write options.
    Multiple options can be combined with `|` operator. 0 means no options.
 @param alc The memory allocator used by JSON writer.
    Pass NULL to use the libc's default allocator.
 @param err A pointer to receive error information.
    Pass NULL if you don't need error information.
 @return true if successful, false if an error occurs.

 @warning On 32-bit operating system, files larger than 2GB may fail to write.
 */
fred_api bool fred_val_write_file(const char *path,
                                      const fred_val *val,
                                      fred_write_flag flg,
                                      const fred_alc *alc,
                                      fred_write_err *err);

/**
 Write a value to file pointer with options.

 @param fp The file pointer.
    The data will be written to the current position of the file.
    If `fp` is NULL or invalid, returns false.
 @param val The JSON root value.
    If `val` is NULL, returns false.
 @param flg The JSON write options.
    Multiple options can be combined with `|` operator. 0 means no options.
 @param alc The memory allocator used by JSON writer.
    Pass NULL to use the libc's default allocator.
 @param err A pointer to receive error information.
    Pass NULL if you don't need error information.
 @return true if successful, false if an error occurs.

 @warning On 32-bit operating system, files larger than 2GB may fail to write.
 */
fred_api bool fred_val_write_fp(FILE *fp,
                                    const fred_val *val,
                                    fred_write_flag flg,
                                    const fred_alc *alc,
                                    fred_write_err *err);

#endif /* !FRED_FREESTANDING && !FRED_DISABLE_FILE */

/**
 Write a value into a buffer.

 This function does not allocate memory, but the buffer must be larger than the
 final JSON size to allow temporary space. See `API.md` for details.

 @param buf The output buffer.
    If `buf` is NULL, returns 0.
 @param buf_len The buffer length.
    If `buf_len` is too small, returns 0.
 @param val The JSON root value.
    If `val` is NULL, returns 0.
 @param flg The JSON write options.
    Multiple options can be combined with `|` operator. 0 means no options.
 @param err A pointer to receive error information.
    Pass NULL if you don't need error information.
 @return The number of bytes written (excluding the null terminator),
    or 0 on failure.
 */
fred_api size_t fred_val_write_buf(char *buf, size_t buf_len,
                                       const fred_val *val,
                                       fred_write_flag flg,
                                       fred_write_err *err);

/**
 Write a value to JSON string.

 This function is thread-safe.

 @param val The JSON root value.
    If `val` is NULL, returns NULL.
 @param flg The JSON write options.
    Multiple options can be combined with `|` operator. 0 means no options.
 @param len A pointer to receive output length in bytes (not including the
    null-terminator). Pass NULL if you don't need length information.
 @return A new JSON string, or NULL if an error occurs.
    This string is encoded as UTF-8 with a null-terminator.
    When it's no longer needed, it should be freed with free().
 */
fred_api_inline char *fred_val_write(const fred_val *val,
                                         fred_write_flag flg,
                                         size_t *len) {
    return fred_val_write_opts(val, flg, NULL, len, NULL);
}

/**
 Write a value to JSON string with options.

 This function is thread-safe when:
 1. The `val` is not modified by other threads.
 2. The `alc` is thread-safe or NULL.

 @param val The mutable JSON root value.
    If `val` is NULL, returns NULL.
 @param flg The JSON write options.
    Multiple options can be combined with `|` operator. 0 means no options.
 @param alc The memory allocator used by JSON writer.
    Pass NULL to use the libc's default allocator.
 @param len A pointer to receive output length in bytes (not including the
    null-terminator). Pass NULL if you don't need length information.
 @param err A pointer to receive error information.
    Pass NULL if you don't need error information.
 @return A new JSON string, or NULL if an error occurs.
    This string is encoded as UTF-8 with a null-terminator.
    When it's no longer needed, it should be freed with free() or alc->free().
 */
fred_api char *fred_mut_val_write_opts(const fred_mut_val *val,
                                           fred_write_flag flg,
                                           const fred_alc *alc,
                                           size_t *len,
                                           fred_write_err *err);

#if !FRED_FREESTANDING && !FRED_DISABLE_FILE

/**
 Write a value to JSON file with options.

 This function is thread-safe when:
 1. The file is not accessed by other threads.
 2. The `val` is not modified by other threads.
 3. The `alc` is thread-safe or NULL.

 @param path The JSON file's path.
    This should be a null-terminated string using the system's native encoding.
    If `path` is NULL or invalid, returns false.
    If the file is not empty, its content is discarded.
 @param val The mutable JSON root value.
    If `val` is NULL, returns false.
 @param flg The JSON write options.
    Multiple options can be combined with `|` operator. 0 means no options.
 @param alc The memory allocator used by JSON writer.
    Pass NULL to use the libc's default allocator.
 @param err A pointer to receive error information.
    Pass NULL if you don't need error information.
 @return true if successful, false if an error occurs.

 @warning On 32-bit operating system, files larger than 2GB may fail to write.
 */
fred_api bool fred_mut_val_write_file(const char *path,
                                          const fred_mut_val *val,
                                          fred_write_flag flg,
                                          const fred_alc *alc,
                                          fred_write_err *err);

/**
 Write a value to file pointer with options.

 @param fp The file pointer.
    The data will be written to the current position of the file.
    If `fp` is NULL or invalid, returns false.
 @param val The mutable JSON root value.
    If `val` is NULL, returns false.
 @param flg The JSON write options.
    Multiple options can be combined with `|` operator. 0 means no options.
 @param alc The memory allocator used by JSON writer.
    Pass NULL to use the libc's default allocator.
 @param err A pointer to receive error information.
    Pass NULL if you don't need error information.
 @return true if successful, false if an error occurs.

 @warning On 32-bit operating system, files larger than 2GB may fail to write.
 */
fred_api bool fred_mut_val_write_fp(FILE *fp,
                                        const fred_mut_val *val,
                                        fred_write_flag flg,
                                        const fred_alc *alc,
                                        fred_write_err *err);

#endif /* !FRED_FREESTANDING && !FRED_DISABLE_FILE */

/**
 Write a value into a buffer.

 This function does not allocate memory, but the buffer must be larger than the
 final JSON size to allow temporary space. See `API.md` for details.

 @param buf The output buffer.
    If `buf` is NULL, returns 0.
 @param buf_len The buffer length.
    If `buf_len` is too small, returns 0.
 @param val The JSON root value.
    If `val` is NULL, returns 0.
 @param flg The JSON write options.
    Multiple options can be combined with `|` operator. 0 means no options.
 @param err A pointer to receive error information.
    Pass NULL if you don't need error information.
 @return The number of bytes written (excluding the null terminator),
    or 0 on failure.
 */
fred_api size_t fred_mut_val_write_buf(char *buf, size_t buf_len,
                                           const fred_mut_val *val,
                                           fred_write_flag flg,
                                           fred_write_err *err);

/**
 Write a value to JSON string.

 This function is thread-safe when:
 The `val` is not modified by other threads.

 @param val The JSON root value.
    If `val` is NULL, returns NULL.
 @param flg The JSON write options.
    Multiple options can be combined with `|` operator. 0 means no options.
 @param len A pointer to receive output length in bytes (not including the
    null-terminator). Pass NULL if you don't need length information.
 @return A new JSON string, or NULL if an error occurs.
    This string is encoded as UTF-8 with a null-terminator.
    When it's no longer needed, it should be freed with free().
 */
fred_api_inline char *fred_mut_val_write(const fred_mut_val *val,
                                             fred_write_flag flg,
                                             size_t *len) {
    return fred_mut_val_write_opts(val, flg, NULL, len, NULL);
}

/**
 Write a JSON number.

 @param val A JSON number value to be converted to a string.
    If `val` is invalid, returns NULL.
 @param buf A buffer to store the resulting null-terminated string.
    If `buf` is NULL, returns NULL.
    For integer values, the buffer must be at least 21 bytes.
    For floating-point values, the buffer must be at least 40 bytes.
 @return On success, returns a pointer to the character after the last
    written character. On failure, returns NULL.
 @note
    - This function is thread-safe and does not allocate memory
        (when `FRED_DISABLE_FAST_FP_CONV` is not defined).
    - This function will fail and return NULL only in the following cases:
        1) `val` or `buf` is NULL;
        2) `val` is not a number type;
        3) `val` is a BIGINT: it has no maximum length, and
           `fred_get_bigint()` returns its text.
 */
fred_api char *fred_write_number(const fred_val *val, char *buf);

/** Same as `fred_write_number()`. */
fred_api_inline char *fred_mut_write_number(const fred_mut_val *val,
                                                char *buf) {
    return fred_write_number((const fred_val *)val, buf);
}

#endif /* FRED_DISABLE_WRITER */



/*==============================================================================
 * MARK: - JSON Document API
 *============================================================================*/

/** Returns the root value of this JSON document.
    Returns NULL if `doc` is NULL. */
fred_api_inline fred_val *fred_doc_get_root(const fred_doc *doc);

/** Returns read size of input JSON data.
    Returns 0 if `doc` is NULL.
    For example: the read size of `[1,2,3]` is 7 bytes.  */
fred_api_inline size_t fred_doc_get_read_size(const fred_doc *doc);

/** Returns total value count in this JSON document.
    Returns 0 if `doc` is NULL.
    For example: the value count of `[1,2,3]` is 4. */
fred_api_inline size_t fred_doc_get_val_count(const fred_doc *doc);

/** Release the JSON document and free the memory.
    After calling this function, the `doc` and all values from the `doc` are no
    longer available. This function will do nothing if the `doc` is NULL. */
fred_api_inline void fred_doc_free(fred_doc *doc);



/*==============================================================================
 * MARK: - JSON Value Type API
 *============================================================================*/

/** Returns whether the JSON value is raw.
    Returns false if `val` is NULL. */
fred_api_inline bool fred_is_raw(const fred_val *val);

/** Returns whether the JSON value is `null`.
    Returns false if `val` is NULL. */
fred_api_inline bool fred_is_null(const fred_val *val);

/** Returns whether the JSON value is `true`.
    Returns false if `val` is NULL. */
fred_api_inline bool fred_is_true(const fred_val *val);

/** Returns whether the JSON value is `false`.
    Returns false if `val` is NULL. */
fred_api_inline bool fred_is_false(const fred_val *val);

/** Returns whether the JSON value is bool (true/false).
    Returns false if `val` is NULL. */
fred_api_inline bool fred_is_bool(const fred_val *val);

/** Returns whether the JSON value is unsigned integer (uint64_t).
    Returns false if `val` is NULL. */
fred_api_inline bool fred_is_uint(const fred_val *val);

/** Returns whether the JSON value is signed integer (int64_t).
    Returns false if `val` is NULL. */
fred_api_inline bool fred_is_sint(const fred_val *val);

/** Returns whether the JSON value is integer (uint64_t/int64_t), not BIGINT.
    Returns false if `val` is NULL. */
fred_api_inline bool fred_is_int(const fred_val *val);

/** Returns whether the JSON value is real number (double).
    Returns false if `val` is NULL. */
fred_api_inline bool fred_is_real(const fred_val *val);

/** Returns whether the JSON value is number (uint/sint/real/bigint).
    Returns false if `val` is NULL. */
fred_api_inline bool fred_is_num(const fred_val *val);

/** Returns whether the JSON value is string.
    Returns false if `val` is NULL. */
fred_api_inline bool fred_is_str(const fred_val *val);

/** Returns whether the JSON value is array.
    Returns false if `val` is NULL. */
fred_api_inline bool fred_is_arr(const fred_val *val);

/** Returns whether the JSON value is object.
    Returns false if `val` is NULL. */
fred_api_inline bool fred_is_obj(const fred_val *val);

/** Returns whether the JSON value is container (array/object).
    Returns false if `val` is NULL. */
fred_api_inline bool fred_is_ctn(const fred_val *val);



/*==============================================================================
 * MARK: - JSON Value Content API
 *============================================================================*/

/** Returns the JSON value's type.
    Returns FRED_TYPE_NONE if `val` is NULL. */
fred_api_inline fred_type fred_get_type(const fred_val *val);

/** Returns the JSON value's subtype.
    Returns FRED_SUBTYPE_NONE if `val` is NULL. */
fred_api_inline fred_subtype fred_get_subtype(const fred_val *val);

/** Returns the JSON value's tag.
    Returns 0 if `val` is NULL. */
fred_api_inline uint8_t fred_get_tag(const fred_val *val);

/** Returns the JSON value's type description.
    The return value should be one of these strings: "raw", "null", "string",
    "array", "object", "true", "false", "uint", "sint", "real", "bigint",
    "date", "time", "datetime", "bytes", "tag", "unknown". */
fred_api_inline const char *fred_get_type_desc(const fred_val *val);

/** Returns the content if the value is raw.
    Returns NULL if `val` is NULL or type is not raw. */
fred_api_inline const char *fred_get_raw(const fred_val *val);

/** Returns the content if the value is bool.
    Returns false if `val` is NULL or type is not bool. */
fred_api_inline bool fred_get_bool(const fred_val *val);

/** Returns the content cast to uint64_t.
    Returns 0 if `val` is NULL or type is not integer(sint/uint). */
fred_api_inline uint64_t fred_get_uint(const fred_val *val);

/** Returns the content cast to int64_t.
    Returns 0 if `val` is NULL or type is not integer(sint/uint). */
fred_api_inline int64_t fred_get_sint(const fred_val *val);

/** Returns the content cast to int (may overflow).
    Returns 0 if `val` is NULL or type is not integer(sint/uint). */
fred_api_inline int fred_get_int(const fred_val *val);

/** Returns the content if the value is real number, or 0.0 on error.
    Returns 0.0 if `val` is NULL or type is not real(double). */
fred_api_inline double fred_get_real(const fred_val *val);

/** Returns the content cast to `double` if the value is a number. A BIGINT is
    rounded, or infinity if it is too large.
    Returns 0.0 if `val` is NULL or type is not number. */
fred_api_inline double fred_get_num(const fred_val *val);

/** Returns the content if the value is string.
    Returns NULL if `val` is NULL or type is not string. */
fred_api_inline const char *fred_get_str(const fred_val *val);

/** Returns the content length for raw/string/array/object/bytes/date/bigint
    values, in bytes for the ones that have text or data.
    Returns 0 if `val` is NULL.
    The return value is unspecified for other types. */
fred_api_inline size_t fred_get_len(const fred_val *val);

/** Returns whether the JSON value is equal to a string.
    Returns false if `val` is NULL or type is not string. */
fred_api_inline bool fred_equals_str(const fred_val *val,
                                         const char *str);

/** Returns whether the JSON value is equal to a string.
    The `str` should be a UTF-8 string, null-terminator is not required.
    Returns false if `val` is NULL or type is not string. */
fred_api_inline bool fred_equals_strn(const fred_val *val,
                                          const char *str, size_t len);

/** Returns whether two JSON values are equal (deep compare).
    Returns false if `lhs` or `rhs` is NULL.
    Dates are equal if the text is equal, apart from the case of `T` and `Z`.
    BIGINT values are equal if the text is equal. `nan` is equal to `nan`, and
    an integer is not equal to a real.
    @note An object with repeated keys is equal to another one with the same
        members in the same order; in other orders the result may be wrong.
    @warning This function is recursive and may cause a stack overflow
        if the object level is too deep. */
fred_api_inline bool fred_equals(const fred_val *lhs,
                                     const fred_val *rhs);

/** Set the value to raw.
    Returns false if `val` is NULL or is object, array or tag.
    @warning This will modify the `immutable` value, use with caution. */
fred_api_inline bool fred_set_raw(fred_val *val,
                                      const char *raw, size_t len);

/** Set the value to null.
    Returns false if `val` is NULL or is object, array or tag.
    @warning This will modify the `immutable` value, use with caution. */
fred_api_inline bool fred_set_null(fred_val *val);

/** Set the value to bool.
    Returns false if `val` is NULL or is object, array or tag.
    @warning This will modify the `immutable` value, use with caution. */
fred_api_inline bool fred_set_bool(fred_val *val, bool num);

/** Set the value to uint.
    Returns false if `val` is NULL or is object, array or tag.
    @warning This will modify the `immutable` value, use with caution. */
fred_api_inline bool fred_set_uint(fred_val *val, uint64_t num);

/** Set the value to sint.
    Returns false if `val` is NULL or is object, array or tag.
    @warning This will modify the `immutable` value, use with caution. */
fred_api_inline bool fred_set_sint(fred_val *val, int64_t num);

/** Set the value to int.
    Returns false if `val` is NULL or is object, array or tag.
    @warning This will modify the `immutable` value, use with caution. */
fred_api_inline bool fred_set_int(fred_val *val, int64_t num);

/** Set the value to float.
    Returns false if `val` is NULL or is object, array or tag.
    @warning This will modify the `immutable` value, use with caution. */
fred_api_inline bool fred_set_float(fred_val *val, float num);

/** Set the value to double.
    Returns false if `val` is NULL or is object, array or tag.
    @warning This will modify the `immutable` value, use with caution. */
fred_api_inline bool fred_set_double(fred_val *val, double num);

/** Set the value to real.
    Returns false if `val` is NULL or is object, array or tag.
    @warning This will modify the `immutable` value, use with caution. */
fred_api_inline bool fred_set_real(fred_val *val, double num);

/** Set the floating-point number's output format to fixed-point notation.
    Returns false if `val` is NULL or is not real type.
    @see FRED_WRITE_FP_TO_FIXED flag.
    @warning This will modify the `immutable` value, use with caution. */
fred_api_inline bool fred_set_fp_to_fixed(fred_val *val, int prec);

/** Set the floating-point number's output format to single-precision.
    Returns false if `val` is NULL or is not real type.
    @see FRED_WRITE_FP_TO_FLOAT flag.
    @warning This will modify the `immutable` value, use with caution. */
fred_api_inline bool fred_set_fp_to_float(fred_val *val, bool flt);

/** Set the value to string (null-terminated).
    Returns false if `val` is NULL or is object, array or tag.
    @warning This will modify the `immutable` value, use with caution. */
fred_api_inline bool fred_set_str(fred_val *val, const char *str);

/** Set the value to string (with length).
    Returns false if `val` is NULL or is object, array or tag.
    @warning This will modify the `immutable` value, use with caution. */
fred_api_inline bool fred_set_strn(fred_val *val,
                                       const char *str, size_t len);

/** Marks this string as not needing to be escaped during JSON writing.
    This can be used to avoid the overhead of escaping if the string contains
    only characters that do not require escaping.
    Returns false if `val` is NULL or is not string.
    @see FRED_SUBTYPE_NOESC subtype.
    @warning This will modify the `immutable` value, use with caution. */
fred_api_inline bool fred_set_str_noesc(fred_val *val, bool noesc);



/*==============================================================================
 * MARK: - JSON Array API
 *============================================================================*/

/** Returns the number of elements in this array.
    Returns 0 if `arr` is NULL or type is not array. */
fred_api_inline size_t fred_arr_size(const fred_val *arr);

/** Returns the element at the specified position in this array.
    Returns NULL if array is NULL/empty or the index is out of bounds.
    @warning This function takes a linear search time if array is not flat.
        For example: `[1,{},3]` is flat, `[1,[2],3]` is not flat. */
fred_api_inline fred_val *fred_arr_get(const fred_val *arr, size_t idx);

/** Returns the first element of this array.
    Returns NULL if `arr` is NULL/empty or type is not array. */
fred_api_inline fred_val *fred_arr_get_first(const fred_val *arr);

/** Returns the last element of this array.
    Returns NULL if `arr` is NULL/empty or type is not array.
    @warning This function takes a linear search time if array is not flat.
        For example: `[1,{},3]` is flat, `[1,[2],3]` is not flat.*/
fred_api_inline fred_val *fred_arr_get_last(const fred_val *arr);



/*==============================================================================
 * MARK: - JSON Array Iterator API
 *============================================================================*/

/**
 A JSON array iterator.

 @b Example
 @code
    fred_val *val;
    fred_arr_iter iter = fred_arr_iter_with(arr);
    while ((val = fred_arr_iter_next(&iter))) {
        your_func(val);
    }
 @endcode
 */
typedef struct fred_arr_iter {
    size_t idx; /**< next value's index */
    size_t max; /**< maximum index (arr.size) */
    fred_val *cur; /**< next value */
} fred_arr_iter;

/**
 Initialize an iterator for this array.

 @param arr The array to be iterated over.
    If `arr` is NULL or not an array, `iter` is cleared.
 @param iter The iterator to be initialized.
    If `iter` is NULL, returns false.
 @return true if the `iter` has been successfully initialized.

 @note The iterator does not need to be destroyed.
 */
fred_api_inline bool fred_arr_iter_init(const fred_val *arr,
                                            fred_arr_iter *iter);

/**
 Create an iterator with an array, same as `fred_arr_iter_init()`.

 @param arr The array to be iterated over.
    If `arr` is NULL or not an array, returns an empty iterator.
 @return A new iterator for the array.

 @note The iterator does not need to be destroyed.
 */
fred_api_inline fred_arr_iter fred_arr_iter_with(const fred_val *arr);

/**
 Returns whether the iteration has more elements.
 If `iter` is NULL, returns false.
 */
fred_api_inline bool fred_arr_iter_has_next(fred_arr_iter *iter);

/**
 Returns the next element in the iteration, or NULL on end.
 If `iter` is NULL, returns NULL.
 */
fred_api_inline fred_val *fred_arr_iter_next(fred_arr_iter *iter);

/**
 Macro for iterating over an array.
 It works like iterator, but with a more intuitive API.

 @b Example
 @code
    size_t idx, max;
    fred_val *val;
    fred_arr_foreach(arr, idx, max, val) {
        your_func(idx, val);
    }
 @endcode
 */
#define fred_arr_foreach(arr, idx, max, val) \
    for ((idx) = 0, \
        (max) = fred_arr_size(arr), \
        (val) = fred_arr_get_first(arr); \
        (idx) < (max); \
        (idx)++, \
        (val) = unsafe_fred_get_next(val))



/*==============================================================================
 * MARK: - JSON Object API
 *============================================================================*/

/** Returns the number of key-value pairs in this object.
    Returns 0 if `obj` is NULL or type is not object. */
fred_api_inline size_t fred_obj_size(const fred_val *obj);

/** Returns the value to which the specified key is mapped, the last one if the
    key is repeated.
    Returns NULL if this object contains no mapping for the key.
    Returns NULL if `obj/key` is NULL, or type is not object.

    The `key` should be a null-terminated UTF-8 string.

    @warning This function takes a linear search time. */
fred_api_inline fred_val *fred_obj_get(const fred_val *obj,
                                             const char *key);

/** Returns the value to which the specified key is mapped, the last one if the
    key is repeated.
    Returns NULL if this object contains no mapping for the key.
    Returns NULL if `obj/key` is NULL, or type is not object.

    The `key` should be a UTF-8 string, null-terminator is not required.
    The `key_len` should be the length of the key, in bytes.

    @warning This function takes a linear search time. */
fred_api_inline fred_val *fred_obj_getn(const fred_val *obj,
                                              const char *key, size_t key_len);



/*==============================================================================
 * MARK: - JSON Object Iterator API
 *============================================================================*/

/**
 A JSON object iterator.

 @b Example
 @code
    fred_val *key, *val;
    fred_obj_iter iter = fred_obj_iter_with(obj);
    while ((key = fred_obj_iter_next(&iter))) {
        val = fred_obj_iter_get_val(key);
        your_func(key, val);
    }
 @endcode

 If the ordering of the keys is known at compile-time, you can use this method
 to speed up value lookups:
 @code
    // {"k1":1, "k2": 3, "k3": 3}
    fred_val *key, *val;
    fred_obj_iter iter = fred_obj_iter_with(obj);
    fred_val *v1 = fred_obj_iter_get(&iter, "k1");
    fred_val *v3 = fred_obj_iter_get(&iter, "k3");
 @endcode
 @see fred_obj_iter_get() and fred_obj_iter_getn()
 */
typedef struct fred_obj_iter {
    size_t idx; /**< next key's index */
    size_t max; /**< maximum key index (obj.size) */
    fred_val *cur; /**< next key */
    fred_val *obj; /**< the object being iterated */
} fred_obj_iter;

/**
 Initialize an iterator for this object.

 @param obj The object to be iterated over.
    If `obj` is NULL or not an object, `iter` is cleared.
 @param iter The iterator to be initialized.
    If `iter` is NULL, returns false.
 @return true if the `iter` has been successfully initialized.

 @note The iterator does not need to be destroyed.
 */
fred_api_inline bool fred_obj_iter_init(const fred_val *obj,
                                            fred_obj_iter *iter);

/**
 Create an iterator with an object, same as `fred_obj_iter_init()`.

 @param obj The object to be iterated over.
    If `obj` is NULL or not an object, returns an empty iterator.
 @return A new iterator for the object.

 @note The iterator does not need to be destroyed.
 */
fred_api_inline fred_obj_iter fred_obj_iter_with(const fred_val *obj);

/**
 Returns whether the iteration has more elements.
 If `iter` is NULL, returns false.
 */
fred_api_inline bool fred_obj_iter_has_next(fred_obj_iter *iter);

/**
 Returns the next key in the iteration, or NULL on end.
 If `iter` is NULL, returns NULL.
 */
fred_api_inline fred_val *fred_obj_iter_next(fred_obj_iter *iter);

/**
 Returns the value for key inside the iteration.
 If `iter` is NULL, returns NULL.
 */
fred_api_inline fred_val *fred_obj_iter_get_val(fred_val *key);

/**
 Iterates to a specified key and returns the value.

 This function is like `fred_obj_get()`, but returns the next member with the
 key instead of the last one if the key is repeated, and is much faster
 if the ordering of the keys is known at compile-time and you are using the same
 order to look up the values. If the key exists in this object, then the
 iterator will stop at the next key, otherwise the iterator will not change and
 NULL is returned.

 @param iter The object iterator, should not be NULL.
 @param key The key, should be a UTF-8 string with null-terminator.
 @return The value to which the specified key is mapped.
    NULL if the key is not found or arguments are invalid.

 @warning This function takes a linear search time if the key is not nearby.
 */
fred_api_inline fred_val *fred_obj_iter_get(fred_obj_iter *iter,
                                                  const char *key);

/**
 Iterates to a specified key and returns the value.

 This function is like `fred_obj_getn()`, but returns the next member with the
 key instead of the last one if the key is repeated, and is much faster
 if the ordering of the keys is known at compile-time and you are using the same
 order to look up the values. If the key exists in this object, then the
 iterator will stop at the next key, otherwise the iterator will not change and
 NULL is returned.

 @param iter The object iterator, should not be NULL.
 @param key The key, should be a UTF-8 string, null-terminator is not required.
 @param key_len The length of `key`, in bytes.
 @return The value to which the specified key is mapped.
    NULL if the key is not found or arguments are invalid.

 @warning This function takes a linear search time if the key is not nearby.
 */
fred_api_inline fred_val *fred_obj_iter_getn(fred_obj_iter *iter,
                                                   const char *key,
                                                   size_t key_len);

/**
 Macro for iterating over an object.
 It works like iterator, but with a more intuitive API.

 @b Example
 @code
    size_t idx, max;
    fred_val *key, *val;
    fred_obj_foreach(obj, idx, max, key, val) {
        your_func(key, val);
    }
 @endcode
 */
#define fred_obj_foreach(obj, idx, max, key, val) \
    for ((idx) = 0, \
        (max) = fred_obj_size(obj), \
        (key) = (obj) ? unsafe_fred_get_first(obj) : NULL, \
        (val) = (key) + 1; \
        (idx) < (max); \
        (idx)++, \
        (key) = unsafe_fred_get_next(val), \
        (val) = (key) + 1)



/*==============================================================================
 * MARK: - Mutable JSON Document API
 *============================================================================*/

/** Returns the root value of this JSON document.
    Returns NULL if `doc` is NULL. */
fred_api_inline fred_mut_val *fred_mut_doc_get_root(fred_mut_doc *doc);

/** Sets the root value of this JSON document.
    Pass NULL to clear root value of the document. */
fred_api_inline void fred_mut_doc_set_root(fred_mut_doc *doc,
                                               fred_mut_val *root);

/**
 Set the string pool size for a mutable document.
 This function does not allocate memory immediately, but uses the size when
 the next memory allocation is needed.

 If the caller knows the approximate bytes of strings that the document needs to
 store (e.g. copy string with `fred_mut_strcpy` function), setting a larger
 size can avoid multiple memory allocations and improve performance.

 @param doc The mutable document.
 @param len The desired string pool size in bytes (total string length).
 @return true if successful, false if size is 0 or overflow.
 */
fred_api bool fred_mut_doc_set_str_pool_size(fred_mut_doc *doc,
                                                 size_t len);

/**
 Set the value pool size for a mutable document.
 This function does not allocate memory immediately, but uses the size when
 the next memory allocation is needed.

 If the caller knows the approximate number of values that the document needs to
 store (e.g. create new value with `fred_mut_xxx` functions), setting a larger
 size can avoid multiple memory allocations and improve performance.

 @param doc The mutable document.
 @param count The desired value pool size (number of `fred_mut_val`).
 @return true if successful, false if size is 0 or overflow.
 */
fred_api bool fred_mut_doc_set_val_pool_size(fred_mut_doc *doc,
                                                 size_t count);

/** Release the JSON document and free the memory.
    After calling this function, the `doc` and all values from the `doc` are no
    longer available. This function will do nothing if the `doc` is NULL.  */
fred_api void fred_mut_doc_free(fred_mut_doc *doc);

/** Creates and returns a new mutable JSON document, returns NULL on error.
    If allocator is NULL, the default allocator will be used. */
fred_api fred_mut_doc *fred_mut_doc_new(const fred_alc *alc);

/** Copies and returns a new mutable document from input, returns NULL on error.
    This makes a `deep-copy` on the immutable document.
    If allocator is NULL, the default allocator will be used.
    @note `imut_doc` -> `mut_doc`. */
fred_api fred_mut_doc *fred_doc_mut_copy(const fred_doc *doc,
                                               const fred_alc *alc);

/** Copies and returns a new mutable document from input, returns NULL on error.
    This makes a `deep-copy` on the mutable document.
    If allocator is NULL, the default allocator will be used.
    @note `mut_doc` -> `mut_doc`. */
fred_api fred_mut_doc *fred_mut_doc_mut_copy(const fred_mut_doc *doc,
                                                   const fred_alc *alc);

/** Copies and returns a new mutable value from input, returns NULL on error.
    This makes a `deep-copy` on the immutable value.
    The memory is managed by the mutable document.
    @note `imut_val` -> `mut_val`. */
fred_api fred_mut_val *fred_val_mut_copy(fred_mut_doc *doc,
                                               const fred_val *val);

/** Copies and returns a new mutable value from input, returns NULL on error.
    This makes a `deep-copy` on the mutable value.
    The memory is managed by the mutable document.
    @note `mut_val` -> `mut_val`.
    @warning This function is recursive and may cause a stack overflow
        if the object level is too deep. */
fred_api fred_mut_val *fred_mut_val_mut_copy(fred_mut_doc *doc,
                                                   const fred_mut_val *val);

/** Copies and returns a new immutable document from input,
    returns NULL on error. This makes a `deep-copy` on the mutable document.
    The returned document should be freed with `fred_doc_free()`.
    @note `mut_doc` -> `imut_doc`.
    @warning This function is recursive and may cause a stack overflow
        if the object level is too deep. */
fred_api fred_doc *fred_mut_doc_imut_copy(const fred_mut_doc *doc,
                                                const fred_alc *alc);

/** Copies and returns a new immutable document from input,
    returns NULL on error. This makes a `deep-copy` on the mutable value.
    The returned document should be freed with `fred_doc_free()`.
    @note `mut_val` -> `imut_doc`.
    @warning This function is recursive and may cause a stack overflow
        if the object level is too deep. */
fred_api fred_doc *fred_mut_val_imut_copy(const fred_mut_val *val,
                                                const fred_alc *alc);



/*==============================================================================
 * MARK: - Mutable JSON Value Type API
 *============================================================================*/

/** Returns whether the JSON value is raw.
    Returns false if `val` is NULL. */
fred_api_inline bool fred_mut_is_raw(const fred_mut_val *val);

/** Returns whether the JSON value is `null`.
    Returns false if `val` is NULL. */
fred_api_inline bool fred_mut_is_null(const fred_mut_val *val);

/** Returns whether the JSON value is `true`.
    Returns false if `val` is NULL. */
fred_api_inline bool fred_mut_is_true(const fred_mut_val *val);

/** Returns whether the JSON value is `false`.
    Returns false if `val` is NULL. */
fred_api_inline bool fred_mut_is_false(const fred_mut_val *val);

/** Returns whether the JSON value is bool (true/false).
    Returns false if `val` is NULL. */
fred_api_inline bool fred_mut_is_bool(const fred_mut_val *val);

/** Returns whether the JSON value is unsigned integer (uint64_t).
    Returns false if `val` is NULL. */
fred_api_inline bool fred_mut_is_uint(const fred_mut_val *val);

/** Returns whether the JSON value is signed integer (int64_t).
    Returns false if `val` is NULL. */
fred_api_inline bool fred_mut_is_sint(const fred_mut_val *val);

/** Returns whether the JSON value is integer (uint64_t/int64_t), not BIGINT.
    Returns false if `val` is NULL. */
fred_api_inline bool fred_mut_is_int(const fred_mut_val *val);

/** Returns whether the JSON value is real number (double).
    Returns false if `val` is NULL. */
fred_api_inline bool fred_mut_is_real(const fred_mut_val *val);

/** Returns whether the JSON value is number (uint/sint/real/bigint).
    Returns false if `val` is NULL. */
fred_api_inline bool fred_mut_is_num(const fred_mut_val *val);

/** Returns whether the JSON value is string.
    Returns false if `val` is NULL. */
fred_api_inline bool fred_mut_is_str(const fred_mut_val *val);

/** Returns whether the JSON value is array.
    Returns false if `val` is NULL. */
fred_api_inline bool fred_mut_is_arr(const fred_mut_val *val);

/** Returns whether the JSON value is object.
    Returns false if `val` is NULL. */
fred_api_inline bool fred_mut_is_obj(const fred_mut_val *val);

/** Returns whether the JSON value is container (array/object).
    Returns false if `val` is NULL. */
fred_api_inline bool fred_mut_is_ctn(const fred_mut_val *val);



/*==============================================================================
 * MARK: - Mutable JSON Value Content API
 *============================================================================*/

/** Returns the JSON value's type.
    Returns `FRED_TYPE_NONE` if `val` is NULL. */
fred_api_inline fred_type fred_mut_get_type(const fred_mut_val *val);

/** Returns the JSON value's subtype.
    Returns `FRED_SUBTYPE_NONE` if `val` is NULL. */
fred_api_inline fred_subtype fred_mut_get_subtype(
    const fred_mut_val *val);

/** Returns the JSON value's tag.
    Returns 0 if `val` is NULL. */
fred_api_inline uint8_t fred_mut_get_tag(const fred_mut_val *val);

/** Returns the JSON value's type description.
    The return value should be one of these strings: "raw", "null", "string",
    "array", "object", "true", "false", "uint", "sint", "real", "bigint",
    "date", "time", "datetime", "bytes", "tag", "unknown". */
fred_api_inline const char *fred_mut_get_type_desc(
    const fred_mut_val *val);

/** Returns the content if the value is raw.
    Returns NULL if `val` is NULL or type is not raw. */
fred_api_inline const char *fred_mut_get_raw(const fred_mut_val *val);

/** Returns the content if the value is bool.
    Returns NULL if `val` is NULL or type is not bool. */
fred_api_inline bool fred_mut_get_bool(const fred_mut_val *val);

/** Returns the content and cast to uint64_t.
    Returns 0 if `val` is NULL or type is not integer(sint/uint). */
fred_api_inline uint64_t fred_mut_get_uint(const fred_mut_val *val);

/** Returns the content and cast to int64_t.
    Returns 0 if `val` is NULL or type is not integer(sint/uint). */
fred_api_inline int64_t fred_mut_get_sint(const fred_mut_val *val);

/** Returns the content and cast to int.
    Returns 0 if `val` is NULL or type is not integer(sint/uint). */
fred_api_inline int fred_mut_get_int(const fred_mut_val *val);

/** Returns the content if the value is real number.
    Returns 0.0 if `val` is NULL or type is not real(double). */
fred_api_inline double fred_mut_get_real(const fred_mut_val *val);

/** Returns the content cast to `double` if the value is a number. A BIGINT is
    rounded, or infinity if it is too large.
    Returns 0.0 if `val` is NULL or type is not number. */
fred_api_inline double fred_mut_get_num(const fred_mut_val *val);

/** Returns the content if the value is string.
    Returns NULL if `val` is NULL or type is not string. */
fred_api_inline const char *fred_mut_get_str(const fred_mut_val *val);

/** Returns the content length for raw/string/array/object/bytes/date/bigint
    values, in bytes for the ones that have text or data.
    Returns 0 if `val` is NULL.
    The return value is unspecified for other types. */
fred_api_inline size_t fred_mut_get_len(const fred_mut_val *val);

/** Returns whether the JSON value is equal to a string.
    The `str` should be a null-terminated UTF-8 string.
    Returns false if `val` is NULL or type is not string. */
fred_api_inline bool fred_mut_equals_str(const fred_mut_val *val,
                                             const char *str);

/** Returns whether the JSON value is equal to a string.
    The `str` should be a UTF-8 string, null-terminator is not required.
    Returns false if `val` is NULL or type is not string. */
fred_api_inline bool fred_mut_equals_strn(const fred_mut_val *val,
                                              const char *str, size_t len);

/** Returns whether two JSON values are equal (deep compare).
    Returns false if `lhs` or `rhs` is NULL.
    Dates are equal if the text is equal, apart from the case of `T` and `Z`.
    BIGINT values are equal if the text is equal. `nan` is equal to `nan`, and
    an integer is not equal to a real.
    @note An object with repeated keys is equal to another one with the same
        members in the same order; in other orders the result may be wrong.
    @warning This function is recursive and may cause a stack overflow
        if the object level is too deep. */
fred_api_inline bool fred_mut_equals(const fred_mut_val *lhs,
                                         const fred_mut_val *rhs);

/** Set the value to raw.
    Returns false if `val` is NULL.
    @warning Do not use this function on an existing object, array or tag. */
fred_api_inline bool fred_mut_set_raw(fred_mut_val *val,
                                          const char *raw, size_t len);

/** Set the value to null.
    Returns false if `val` is NULL.
    @warning Do not use this function on an existing object, array or tag. */
fred_api_inline bool fred_mut_set_null(fred_mut_val *val);

/** Set the value to bool.
    Returns false if `val` is NULL.
    @warning Do not use this function on an existing object, array or tag. */
fred_api_inline bool fred_mut_set_bool(fred_mut_val *val, bool num);

/** Set the value to uint.
    Returns false if `val` is NULL.
    @warning Do not use this function on an existing object, array or tag. */
fred_api_inline bool fred_mut_set_uint(fred_mut_val *val, uint64_t num);

/** Set the value to sint.
    Returns false if `val` is NULL.
    @warning Do not use this function on an existing object, array or tag. */
fred_api_inline bool fred_mut_set_sint(fred_mut_val *val, int64_t num);

/** Set the value to int.
    Returns false if `val` is NULL.
    @warning Do not use this function on an existing object, array or tag. */
fred_api_inline bool fred_mut_set_int(fred_mut_val *val, int64_t num);

/** Set the value to float.
    Returns false if `val` is NULL.
    @warning Do not use this function on an existing object, array or tag. */
fred_api_inline bool fred_mut_set_float(fred_mut_val *val, float num);

/** Set the value to double.
    Returns false if `val` is NULL.
    @warning Do not use this function on an existing object, array or tag. */
fred_api_inline bool fred_mut_set_double(fred_mut_val *val, double num);

/** Set the value to real.
    Returns false if `val` is NULL.
    @warning Do not use this function on an existing object, array or tag. */
fred_api_inline bool fred_mut_set_real(fred_mut_val *val, double num);

/** Set the floating-point number's output format to fixed-point notation.
    Returns false if `val` is NULL or is not real type.
    @see FRED_WRITE_FP_TO_FIXED flag.
    @warning This will modify the `mutable` value, use with caution. */
fred_api_inline bool fred_mut_set_fp_to_fixed(fred_mut_val *val,
                                                  int prec);

/** Set the floating-point number's output format to single-precision.
    Returns false if `val` is NULL or is not real type.
    @see FRED_WRITE_FP_TO_FLOAT flag.
    @warning This will modify the `mutable` value, use with caution. */
fred_api_inline bool fred_mut_set_fp_to_float(fred_mut_val *val,
                                                  bool flt);

/** Set the value to string (null-terminated).
    Returns false if `val` is NULL.
    @warning Do not use this function on an existing object, array or tag. */
fred_api_inline bool fred_mut_set_str(fred_mut_val *val, const char *str);

/** Set the value to string (with length).
    Returns false if `val` is NULL.
    @warning Do not use this function on an existing object, array or tag. */
fred_api_inline bool fred_mut_set_strn(fred_mut_val *val,
                                           const char *str, size_t len);

/** Marks this string as not needing to be escaped during JSON writing.
    This can be used to avoid the overhead of escaping if the string contains
    only characters that do not require escaping.
    Returns false if `val` is NULL or is not string.
    @see FRED_SUBTYPE_NOESC subtype.
    @warning This will modify the `mutable` value, use with caution. */
fred_api_inline bool fred_mut_set_str_noesc(fred_mut_val *val,
                                                bool noesc);

/** Set the value to array.
    Returns false if `val` is NULL.
    @warning Do not use this function on an existing object, array or tag. */
fred_api_inline bool fred_mut_set_arr(fred_mut_val *val);

/** Set the value to object.
    Returns false if `val` is NULL.
    @warning Do not use this function on an existing object, array or tag. */
fred_api_inline bool fred_mut_set_obj(fred_mut_val *val);



/*==============================================================================
 * MARK: - Mutable JSON Value Creation API
 *============================================================================*/

/** Creates and returns a raw value, returns NULL on error.
    The `str` should be a null-terminated UTF-8 string.

    @warning The input string is not copied, you should keep this string
        unmodified for the lifetime of this JSON document. */
fred_api_inline fred_mut_val *fred_mut_raw(fred_mut_doc *doc,
                                                 const char *str);

/** Creates and returns a raw value, returns NULL on error.
    The `str` should be a UTF-8 string, null-terminator is not required.

    @warning The input string is not copied, you should keep this string
        unmodified for the lifetime of this JSON document. */
fred_api_inline fred_mut_val *fred_mut_rawn(fred_mut_doc *doc,
                                                  const char *str,
                                                  size_t len);

/** Creates and returns a raw value, returns NULL on error.
    The `str` should be a null-terminated UTF-8 string.
    The input string is copied and held by the document. */
fred_api_inline fred_mut_val *fred_mut_rawcpy(fred_mut_doc *doc,
                                                    const char *str);

/** Creates and returns a raw value, returns NULL on error.
    The `str` should be a UTF-8 string, null-terminator is not required.
    The input string is copied and held by the document. */
fred_api_inline fred_mut_val *fred_mut_rawncpy(fred_mut_doc *doc,
                                                     const char *str,
                                                     size_t len);

/** Creates and returns a null value, returns NULL on error. */
fred_api_inline fred_mut_val *fred_mut_null(fred_mut_doc *doc);

/** Creates and returns a true value, returns NULL on error. */
fred_api_inline fred_mut_val *fred_mut_true(fred_mut_doc *doc);

/** Creates and returns a false value, returns NULL on error. */
fred_api_inline fred_mut_val *fred_mut_false(fred_mut_doc *doc);

/** Creates and returns a bool value, returns NULL on error. */
fred_api_inline fred_mut_val *fred_mut_bool(fred_mut_doc *doc,
                                                  bool val);

/** Creates and returns an unsigned integer value, returns NULL on error. */
fred_api_inline fred_mut_val *fred_mut_uint(fred_mut_doc *doc,
                                                  uint64_t num);

/** Creates and returns a signed integer value, returns NULL on error. */
fred_api_inline fred_mut_val *fred_mut_sint(fred_mut_doc *doc,
                                                  int64_t num);

/** Creates and returns a signed integer value, returns NULL on error. */
fred_api_inline fred_mut_val *fred_mut_int(fred_mut_doc *doc,
                                                 int64_t num);

/** Creates and returns a float number value, returns NULL on error. */
fred_api_inline fred_mut_val *fred_mut_float(fred_mut_doc *doc,
                                                   float num);

/** Creates and returns a double number value, returns NULL on error. */
fred_api_inline fred_mut_val *fred_mut_double(fred_mut_doc *doc,
                                                    double num);

/** Creates and returns a real number value, returns NULL on error. */
fred_api_inline fred_mut_val *fred_mut_real(fred_mut_doc *doc,
                                                  double num);

/** Creates and returns a string value, returns NULL on error.
    The `str` should be a null-terminated UTF-8 string.
    @warning The input string is not copied, you should keep this string
        unmodified for the lifetime of this JSON document. */
fred_api_inline fred_mut_val *fred_mut_str(fred_mut_doc *doc,
                                                 const char *str);

/** Creates and returns a string value, returns NULL on error.
    The `str` should be a UTF-8 string, null-terminator is not required.
    @warning The input string is not copied, you should keep this string
        unmodified for the lifetime of this JSON document. */
fred_api_inline fred_mut_val *fred_mut_strn(fred_mut_doc *doc,
                                                  const char *str,
                                                  size_t len);

/** Creates and returns a string value, returns NULL on error.
    The `str` should be a null-terminated UTF-8 string.
    The input string is copied and held by the document. */
fred_api_inline fred_mut_val *fred_mut_strcpy(fred_mut_doc *doc,
                                                    const char *str);

/** Creates and returns a string value, returns NULL on error.
    The `str` should be a UTF-8 string, null-terminator is not required.
    The input string is copied and held by the document. */
fred_api_inline fred_mut_val *fred_mut_strncpy(fred_mut_doc *doc,
                                                     const char *str,
                                                     size_t len);



/*==============================================================================
 * MARK: - Mutable JSON Array API
 *============================================================================*/

/** Returns the number of elements in this array.
    Returns 0 if `arr` is NULL or type is not array. */
fred_api_inline size_t fred_mut_arr_size(const fred_mut_val *arr);

/** Returns the element at the specified position in this array.
    Returns NULL if array is NULL/empty or the index is out of bounds.
    @warning This function takes a linear search time. */
fred_api_inline fred_mut_val *fred_mut_arr_get(const fred_mut_val *arr,
                                                     size_t idx);

/** Returns the first element of this array.
    Returns NULL if `arr` is NULL/empty or type is not array. */
fred_api_inline fred_mut_val *fred_mut_arr_get_first(
    const fred_mut_val *arr);

/** Returns the last element of this array.
    Returns NULL if `arr` is NULL/empty or type is not array. */
fred_api_inline fred_mut_val *fred_mut_arr_get_last(
    const fred_mut_val *arr);



/*==============================================================================
 * MARK: - Mutable JSON Array Iterator API
 *============================================================================*/

/**
 A mutable JSON array iterator.

 @warning You should not modify the array while iterating over it, but you can
    use `fred_mut_arr_iter_remove()` to remove current value.

 @b Example
 @code
    fred_mut_val *val;
    fred_mut_arr_iter iter = fred_mut_arr_iter_with(arr);
    while ((val = fred_mut_arr_iter_next(&iter))) {
        your_func(val);
        if (your_val_is_unused(val)) {
            fred_mut_arr_iter_remove(&iter);
        }
    }
 @endcode
 */
typedef struct fred_mut_arr_iter {
    size_t idx; /**< next value's index */
    size_t max; /**< maximum index (arr.size) */
    fred_mut_val *cur; /**< current value */
    fred_mut_val *pre; /**< previous value */
    fred_mut_val *arr; /**< the array being iterated */
} fred_mut_arr_iter;

/**
 Initialize an iterator for this array.

 @param arr The array to be iterated over.
    If `arr` is NULL or not an array, `iter` is cleared.
 @param iter The iterator to be initialized.
    If `iter` is NULL, returns false.
 @return true if the `iter` has been successfully initialized.

 @note The iterator does not need to be destroyed.
 */
fred_api_inline bool fred_mut_arr_iter_init(fred_mut_val *arr,
    fred_mut_arr_iter *iter);

/**
 Create an iterator with an array, same as `fred_mut_arr_iter_init()`.

 @param arr The array to be iterated over.
    If `arr` is NULL or not an array, returns an empty iterator.
 @return A new iterator for the array.

 @note The iterator does not need to be destroyed.
 */
fred_api_inline fred_mut_arr_iter fred_mut_arr_iter_with(
    fred_mut_val *arr);

/**
 Returns whether the iteration has more elements.
 If `iter` is NULL, returns false.
 */
fred_api_inline bool fred_mut_arr_iter_has_next(
    fred_mut_arr_iter *iter);

/**
 Returns the next element in the iteration, or NULL on end.
 If `iter` is NULL, returns NULL.
 */
fred_api_inline fred_mut_val *fred_mut_arr_iter_next(
    fred_mut_arr_iter *iter);

/**
 Removes and returns current element in the iteration.
 If `iter` is NULL, returns NULL.
 */
fred_api_inline fred_mut_val *fred_mut_arr_iter_remove(
    fred_mut_arr_iter *iter);

/**
 Macro for iterating over an array.
 It works like iterator, but with a more intuitive API.

 @warning You should not modify the array while iterating over it.

 @b Example
 @code
    size_t idx, max;
    fred_mut_val *val;
    fred_mut_arr_foreach(arr, idx, max, val) {
        your_func(idx, val);
    }
 @endcode
 */
#define fred_mut_arr_foreach(arr, idx, max, val) \
    for ((idx) = 0, \
        (max) = fred_mut_arr_size(arr), \
        (val) = fred_mut_arr_get_first(arr); \
        (idx) < (max); \
        (idx)++, \
        (val) = (val)->next)



/*==============================================================================
 * MARK: - Mutable JSON Array Creation API
 *============================================================================*/

/**
 Creates and returns an empty mutable array.
 @param doc A mutable document, used for memory allocation only.
 @return The new array. NULL if `doc` is NULL or allocation fails.
 */
fred_api_inline fred_mut_val *fred_mut_arr(fred_mut_doc *doc);

/**
 Creates and returns a new mutable array with the given boolean values.

 @param doc A mutable document, used for memory allocation only.
    If `doc` is NULL, returns NULL.
 @param vals A C array of boolean values.
 @param count The value count. If this value is 0, an empty array is returned.
 @return The new array. NULL if arguments are invalid or allocation fails.

 @b Example
 @code
    const bool vals[3] = { true, false, true };
    fred_mut_val *arr = fred_mut_arr_with_bool(doc, vals, 3);
 @endcode
 */
fred_api_inline fred_mut_val *fred_mut_arr_with_bool(
    fred_mut_doc *doc, const bool *vals, size_t count);

/**
 Creates and returns a new mutable array with the given sint numbers.

 @param doc A mutable document, used for memory allocation only.
    If `doc` is NULL, returns NULL.
 @param vals A C array of sint numbers.
 @param count The number count. If this value is 0, an empty array is returned.
 @return The new array. NULL if arguments are invalid or allocation fails.

 @b Example
 @code
    const int64_t vals[3] = { -1, 0, 1 };
    fred_mut_val *arr = fred_mut_arr_with_sint64(doc, vals, 3);
 @endcode
 */
fred_api_inline fred_mut_val *fred_mut_arr_with_sint(
    fred_mut_doc *doc, const int64_t *vals, size_t count);

/**
 Creates and returns a new mutable array with the given uint numbers.

 @param doc A mutable document, used for memory allocation only.
    If `doc` is NULL, returns NULL.
 @param vals A C array of uint numbers.
 @param count The number count. If this value is 0, an empty array is returned.
 @return The new array. NULL if arguments are invalid or allocation fails.

 @b Example
 @code
    const uint64_t vals[3] = { 0, 1, 0 };
    fred_mut_val *arr = fred_mut_arr_with_uint(doc, vals, 3);
 @endcode
 */
fred_api_inline fred_mut_val *fred_mut_arr_with_uint(
    fred_mut_doc *doc, const uint64_t *vals, size_t count);

/**
 Creates and returns a new mutable array with the given real numbers.

 @param doc A mutable document, used for memory allocation only.
    If `doc` is NULL, returns NULL.
 @param vals A C array of real numbers.
 @param count The number count. If this value is 0, an empty array is returned.
 @return The new array. NULL if arguments are invalid or allocation fails.

 @b Example
 @code
    const double vals[3] = { 0.1, 0.2, 0.3 };
    fred_mut_val *arr = fred_mut_arr_with_real(doc, vals, 3);
 @endcode
 */
fred_api_inline fred_mut_val *fred_mut_arr_with_real(
    fred_mut_doc *doc, const double *vals, size_t count);

/**
 Creates and returns a new mutable array with the given int8 numbers.

 @param doc A mutable document, used for memory allocation only.
    If `doc` is NULL, returns NULL.
 @param vals A C array of int8 numbers.
 @param count The number count. If this value is 0, an empty array is returned.
 @return The new array. NULL if arguments are invalid or allocation fails.

 @b Example
 @code
    const int8_t vals[3] = { -1, 0, 1 };
    fred_mut_val *arr = fred_mut_arr_with_sint8(doc, vals, 3);
 @endcode
 */
fred_api_inline fred_mut_val *fred_mut_arr_with_sint8(
    fred_mut_doc *doc, const int8_t *vals, size_t count);

/**
 Creates and returns a new mutable array with the given int16 numbers.

 @param doc A mutable document, used for memory allocation only.
    If `doc` is NULL, returns NULL.
 @param vals A C array of int16 numbers.
 @param count The number count. If this value is 0, an empty array is returned.
 @return The new array. NULL if arguments are invalid or allocation fails.

 @b Example
 @code
    const int16_t vals[3] = { -1, 0, 1 };
    fred_mut_val *arr = fred_mut_arr_with_sint16(doc, vals, 3);
 @endcode
 */
fred_api_inline fred_mut_val *fred_mut_arr_with_sint16(
    fred_mut_doc *doc, const int16_t *vals, size_t count);

/**
 Creates and returns a new mutable array with the given int32 numbers.

 @param doc A mutable document, used for memory allocation only.
    If `doc` is NULL, returns NULL.
 @param vals A C array of int32 numbers.
 @param count The number count. If this value is 0, an empty array is returned.
 @return The new array. NULL if arguments are invalid or allocation fails.

 @b Example
 @code
    const int32_t vals[3] = { -1, 0, 1 };
    fred_mut_val *arr = fred_mut_arr_with_sint32(doc, vals, 3);
 @endcode
 */
fred_api_inline fred_mut_val *fred_mut_arr_with_sint32(
    fred_mut_doc *doc, const int32_t *vals, size_t count);

/**
 Creates and returns a new mutable array with the given int64 numbers.

 @param doc A mutable document, used for memory allocation only.
    If `doc` is NULL, returns NULL.
 @param vals A C array of int64 numbers.
 @param count The number count. If this value is 0, an empty array is returned.
 @return The new array. NULL if arguments are invalid or allocation fails.

 @b Example
 @code
    const int64_t vals[3] = { -1, 0, 1 };
    fred_mut_val *arr = fred_mut_arr_with_sint64(doc, vals, 3);
 @endcode
 */
fred_api_inline fred_mut_val *fred_mut_arr_with_sint64(
    fred_mut_doc *doc, const int64_t *vals, size_t count);

/**
 Creates and returns a new mutable array with the given uint8 numbers.

 @param doc A mutable document, used for memory allocation only.
    If `doc` is NULL, returns NULL.
 @param vals A C array of uint8 numbers.
 @param count The number count. If this value is 0, an empty array is returned.
 @return The new array. NULL if arguments are invalid or allocation fails.

 @b Example
 @code
    const uint8_t vals[3] = { 0, 1, 0 };
    fred_mut_val *arr = fred_mut_arr_with_uint8(doc, vals, 3);
 @endcode
 */
fred_api_inline fred_mut_val *fred_mut_arr_with_uint8(
    fred_mut_doc *doc, const uint8_t *vals, size_t count);

/**
 Creates and returns a new mutable array with the given uint16 numbers.

 @param doc A mutable document, used for memory allocation only.
    If `doc` is NULL, returns NULL.
 @param vals A C array of uint16 numbers.
 @param count The number count. If this value is 0, an empty array is returned.
 @return The new array. NULL if arguments are invalid or allocation fails.

 @b Example
 @code
    const uint16_t vals[3] = { 0, 1, 0 };
    fred_mut_val *arr = fred_mut_arr_with_uint16(doc, vals, 3);
 @endcode
 */
fred_api_inline fred_mut_val *fred_mut_arr_with_uint16(
    fred_mut_doc *doc, const uint16_t *vals, size_t count);

/**
 Creates and returns a new mutable array with the given uint32 numbers.

 @param doc A mutable document, used for memory allocation only.
    If `doc` is NULL, returns NULL.
 @param vals A C array of uint32 numbers.
 @param count The number count. If this value is 0, an empty array is returned.
 @return The new array. NULL if arguments are invalid or allocation fails.

 @b Example
 @code
    const uint32_t vals[3] = { 0, 1, 0 };
    fred_mut_val *arr = fred_mut_arr_with_uint32(doc, vals, 3);
 @endcode
 */
fred_api_inline fred_mut_val *fred_mut_arr_with_uint32(
    fred_mut_doc *doc, const uint32_t *vals, size_t count);

/**
 Creates and returns a new mutable array with the given uint64 numbers.

 @param doc A mutable document, used for memory allocation only.
    If `doc` is NULL, returns NULL.
 @param vals A C array of uint64 numbers.
 @param count The number count. If this value is 0, an empty array is returned.
 @return The new array. NULL if arguments are invalid or allocation fails.

 @b Example
 @code
     const uint64_t vals[3] = { 0, 1, 0 };
     fred_mut_val *arr = fred_mut_arr_with_uint64(doc, vals, 3);
 @endcode
 */
fred_api_inline fred_mut_val *fred_mut_arr_with_uint64(
    fred_mut_doc *doc, const uint64_t *vals, size_t count);

/**
 Creates and returns a new mutable array with the given float numbers.

 @param doc A mutable document, used for memory allocation only.
    If `doc` is NULL, returns NULL.
 @param vals A C array of float numbers.
 @param count The number count. If this value is 0, an empty array is returned.
 @return The new array. NULL if arguments are invalid or allocation fails.

 @b Example
 @code
    const float vals[3] = { -1.0f, 0.0f, 1.0f };
    fred_mut_val *arr = fred_mut_arr_with_float(doc, vals, 3);
 @endcode
 */
fred_api_inline fred_mut_val *fred_mut_arr_with_float(
    fred_mut_doc *doc, const float *vals, size_t count);

/**
 Creates and returns a new mutable array with the given double numbers.

 @param doc A mutable document, used for memory allocation only.
    If `doc` is NULL, returns NULL.
 @param vals A C array of double numbers.
 @param count The number count. If this value is 0, an empty array is returned.
 @return The new array. NULL if arguments are invalid or allocation fails.

 @b Example
 @code
    const double vals[3] = { -1.0, 0.0, 1.0 };
    fred_mut_val *arr = fred_mut_arr_with_double(doc, vals, 3);
 @endcode
 */
fred_api_inline fred_mut_val *fred_mut_arr_with_double(
    fred_mut_doc *doc, const double *vals, size_t count);

/**
 Creates and returns a new mutable array with the given strings, these strings
 will not be copied.

 @param doc A mutable document, used for memory allocation only.
    If `doc` is NULL, returns NULL.
 @param vals A C array of UTF-8 null-terminator strings.
    If `vals` contains NULL, returns NULL.
 @param count The number of values in `vals`.
    If this value is 0, an empty array is returned.
 @return The new array. NULL if arguments are invalid or allocation fails.

 @warning The input strings are not copied, you should keep these strings
    unmodified for the lifetime of this JSON document. If these strings will be
    modified, you should use `fred_mut_arr_with_strcpy()` instead.

 @b Example
 @code
    const char *vals[3] = { "a", "b", "c" };
    fred_mut_val *arr = fred_mut_arr_with_str(doc, vals, 3);
 @endcode
 */
fred_api_inline fred_mut_val *fred_mut_arr_with_str(
    fred_mut_doc *doc, const char **vals, size_t count);

/**
 Creates and returns a new mutable array with the given strings and string
 lengths, these strings will not be copied.

 @param doc A mutable document, used for memory allocation only.
    If `doc` is NULL, returns NULL.
 @param vals A C array of UTF-8 strings, null-terminator is not required.
    If `vals` contains NULL, returns NULL.
 @param lens A C array of string lengths, in bytes.
 @param count The number of strings in `vals`.
    If this value is 0, an empty array is returned.
 @return The new array. NULL if arguments are invalid or allocation fails.

 @warning The input strings are not copied, you should keep these strings
    unmodified for the lifetime of this JSON document. If these strings will be
    modified, you should use `fred_mut_arr_with_strncpy()` instead.

 @b Example
 @code
    const char *vals[3] = { "a", "bb", "c" };
    const size_t lens[3] = { 1, 2, 1 };
    fred_mut_val *arr = fred_mut_arr_with_strn(doc, vals, lens, 3);
 @endcode
 */
fred_api_inline fred_mut_val *fred_mut_arr_with_strn(
    fred_mut_doc *doc, const char **vals, const size_t *lens, size_t count);

/**
 Creates and returns a new mutable array with the given strings, these strings
 will be copied.

 @param doc A mutable document, used for memory allocation only.
    If `doc` is NULL, returns NULL.
 @param vals A C array of UTF-8 null-terminator strings.
    If `vals` contains NULL, returns NULL.
 @param count The number of values in `vals`.
    If this value is 0, an empty array is returned.
 @return The new array. NULL if arguments are invalid or allocation fails.

 @b Example
 @code
    const char *vals[3] = { "a", "b", "c" };
    fred_mut_val *arr = fred_mut_arr_with_strcpy(doc, vals, 3);
 @endcode
 */
fred_api_inline fred_mut_val *fred_mut_arr_with_strcpy(
    fred_mut_doc *doc, const char **vals, size_t count);

/**
 Creates and returns a new mutable array with the given strings and string
 lengths, these strings will be copied.

 @param doc A mutable document, used for memory allocation only.
    If `doc` is NULL, returns NULL.
 @param vals A C array of UTF-8 strings, null-terminator is not required.
    If `vals` contains NULL, returns NULL.
 @param lens A C array of string lengths, in bytes.
 @param count The number of strings in `vals`.
    If this value is 0, an empty array is returned.
 @return The new array. NULL if arguments are invalid or allocation fails.

 @b Example
 @code
    const char *vals[3] = { "a", "bb", "c" };
    const size_t lens[3] = { 1, 2, 1 };
    fred_mut_val *arr = fred_mut_arr_with_strn(doc, vals, lens, 3);
 @endcode
 */
fred_api_inline fred_mut_val *fred_mut_arr_with_strncpy(
    fred_mut_doc *doc, const char **vals, const size_t *lens, size_t count);



/*==============================================================================
 * MARK: - Mutable JSON Array Modification API
 *============================================================================*/

/**
 Inserts a value into an array at a given index.
 @param arr The array to which the value is to be inserted.
    Returns false if it is NULL or not an array.
 @param val The value to be inserted. Returns false if it is NULL.
 @param idx The index to which to insert the new value.
    Returns false if the index is out of range.
 @return Whether the operation was successful.
 @warning This function takes a linear search time.
 */
fred_api_inline bool fred_mut_arr_insert(fred_mut_val *arr,
                                             fred_mut_val *val, size_t idx);

/**
 Inserts a value at the end of the array.
 @param arr The array to which the value is to be inserted.
    Returns false if it is NULL or not an array.
 @param val The value to be inserted. Returns false if it is NULL.
 @return Whether the operation was successful.
 */
fred_api_inline bool fred_mut_arr_append(fred_mut_val *arr,
                                             fred_mut_val *val);

/**
 Inserts a value at the head of the array.
 @param arr The array to which the value is to be inserted.
    Returns false if it is NULL or not an array.
 @param val The value to be inserted. Returns false if it is NULL.
 @return    Whether successful.
 */
fred_api_inline bool fred_mut_arr_prepend(fred_mut_val *arr,
                                              fred_mut_val *val);

/**
 Replaces a value at index and returns old value.
 @param arr The array to which the value is to be replaced.
    Returns false if it is NULL or not an array.
 @param idx The index to which to replace the value.
    Returns false if the index is out of range.
 @param val The new value to replace. Returns false if it is NULL.
 @return Old value, or NULL on error.
 @warning This function takes a linear search time.
 */
fred_api_inline fred_mut_val *fred_mut_arr_replace(fred_mut_val *arr,
                                                         size_t idx,
                                                         fred_mut_val *val);

/**
 Removes and returns a value at index.
 @param arr The array from which the value is to be removed.
    Returns false if it is NULL or not an array.
 @param idx The index from which to remove the value.
    Returns false if the index is out of range.
 @return Old value, or NULL on error.
 @warning This function takes a linear search time.
 */
fred_api_inline fred_mut_val *fred_mut_arr_remove(fred_mut_val *arr,
                                                        size_t idx);

/**
 Removes and returns the first value in this array.
 @param arr The array from which the value is to be removed.
    Returns false if it is NULL or not an array.
 @return The first value, or NULL on error.
 */
fred_api_inline fred_mut_val *fred_mut_arr_remove_first(
    fred_mut_val *arr);

/**
 Removes and returns the last value in this array.
 @param arr The array from which the value is to be removed.
    Returns false if it is NULL or not an array.
 @return The last value, or NULL on error.
 */
fred_api_inline fred_mut_val *fred_mut_arr_remove_last(
    fred_mut_val *arr);

/**
 Removes all values within a specified range in the array.
 @param arr The array from which the value is to be removed.
    Returns false if it is NULL or not an array.
 @param idx The start index of the range (0 is the first).
 @param len The number of items in the range (can be 0).
 @return Whether the operation was successful.
 @warning This function takes a linear search time.
 */
fred_api_inline bool fred_mut_arr_remove_range(fred_mut_val *arr,
                                                   size_t idx, size_t len);

/**
 Removes all values in this array.
 @param arr The array from which all of the values are to be removed.
    Returns false if it is NULL or not an array.
 @return Whether the operation was successful.
 */
fred_api_inline bool fred_mut_arr_clear(fred_mut_val *arr);

/**
 Rotates values in this array for the given number of times.
 For example: `[1,2,3,4,5]` rotate 2 is `[3,4,5,1,2]`.
 @param arr The array to be rotated.
 @param idx Index (or times) to rotate.
 @warning This function takes a linear search time.
 */
fred_api_inline bool fred_mut_arr_rotate(fred_mut_val *arr,
                                             size_t idx);



/*==============================================================================
 * MARK: - Mutable JSON Array Modification Convenience API
 *============================================================================*/

/**
 Adds a value at the end of the array.
 @param arr The array to which the value is to be inserted.
    Returns false if it is NULL or not an array.
 @param val The value to be inserted. Returns false if it is NULL.
 @return Whether the operation was successful.
 */
fred_api_inline bool fred_mut_arr_add_val(fred_mut_val *arr,
                                              fred_mut_val *val);

/**
 Adds a `null` value at the end of the array.
 @param doc The `doc` is only used for memory allocation.
 @param arr The array to which the value is to be inserted.
    Returns false if it is NULL or not an array.
 @return Whether the operation was successful.
 */
fred_api_inline bool fred_mut_arr_add_null(fred_mut_doc *doc,
                                               fred_mut_val *arr);

/**
 Adds a `true` value at the end of the array.
 @param doc The `doc` is only used for memory allocation.
 @param arr The array to which the value is to be inserted.
    Returns false if it is NULL or not an array.
 @return Whether the operation was successful.
 */
fred_api_inline bool fred_mut_arr_add_true(fred_mut_doc *doc,
                                               fred_mut_val *arr);

/**
 Adds a `false` value at the end of the array.
 @param doc The `doc` is only used for memory allocation.
 @param arr The array to which the value is to be inserted.
    Returns false if it is NULL or not an array.
 @return Whether the operation was successful.
 */
fred_api_inline bool fred_mut_arr_add_false(fred_mut_doc *doc,
                                                fred_mut_val *arr);

/**
 Adds a bool value at the end of the array.
 @param doc The `doc` is only used for memory allocation.
 @param arr The array to which the value is to be inserted.
    Returns false if it is NULL or not an array.
 @param val The bool value to be added.
 @return Whether the operation was successful.
 */
fred_api_inline bool fred_mut_arr_add_bool(fred_mut_doc *doc,
                                               fred_mut_val *arr,
                                               bool val);

/**
 Adds an unsigned integer value at the end of the array.
 @param doc The `doc` is only used for memory allocation.
 @param arr The array to which the value is to be inserted.
    Returns false if it is NULL or not an array.
 @param num The number to be added.
 @return Whether the operation was successful.
 */
fred_api_inline bool fred_mut_arr_add_uint(fred_mut_doc *doc,
                                               fred_mut_val *arr,
                                               uint64_t num);

/**
 Adds a signed integer value at the end of the array.
 @param doc The `doc` is only used for memory allocation.
 @param arr The array to which the value is to be inserted.
    Returns false if it is NULL or not an array.
 @param num The number to be added.
 @return Whether the operation was successful.
 */
fred_api_inline bool fred_mut_arr_add_sint(fred_mut_doc *doc,
                                               fred_mut_val *arr,
                                               int64_t num);

/**
 Adds an integer value at the end of the array.
 @param doc The `doc` is only used for memory allocation.
 @param arr The array to which the value is to be inserted.
    Returns false if it is NULL or not an array.
 @param num The number to be added.
 @return Whether the operation was successful.
 */
fred_api_inline bool fred_mut_arr_add_int(fred_mut_doc *doc,
                                              fred_mut_val *arr,
                                              int64_t num);

/**
 Adds a float value at the end of the array.
 @param doc The `doc` is only used for memory allocation.
 @param arr The array to which the value is to be inserted.
    Returns false if it is NULL or not an array.
 @param num The number to be added.
 @return Whether the operation was successful.
 */
fred_api_inline bool fred_mut_arr_add_float(fred_mut_doc *doc,
                                                fred_mut_val *arr,
                                                float num);

/**
 Adds a double value at the end of the array.
 @param doc The `doc` is only used for memory allocation.
 @param arr The array to which the value is to be inserted.
    Returns false if it is NULL or not an array.
 @param num The number to be added.
 @return Whether the operation was successful.
 */
fred_api_inline bool fred_mut_arr_add_double(fred_mut_doc *doc,
                                                 fred_mut_val *arr,
                                                 double num);

/**
 Adds a double value at the end of the array.
 @param doc The `doc` is only used for memory allocation.
 @param arr The array to which the value is to be inserted.
    Returns false if it is NULL or not an array.
 @param num The number to be added.
 @return Whether the operation was successful.
 */
fred_api_inline bool fred_mut_arr_add_real(fred_mut_doc *doc,
                                               fred_mut_val *arr,
                                               double num);

/**
 Adds a string value at the end of the array (no copy).
 @param doc The `doc` is only used for memory allocation.
 @param arr The array to which the value is to be inserted.
    Returns false if it is NULL or not an array.
 @param str A null-terminated UTF-8 string.
 @return Whether the operation was successful.
 @warning The input string is not copied, you should keep this string unmodified
    for the lifetime of this JSON document.
 */
fred_api_inline bool fred_mut_arr_add_str(fred_mut_doc *doc,
                                              fred_mut_val *arr,
                                              const char *str);

/**
 Adds a string value at the end of the array (no copy).
 @param doc The `doc` is only used for memory allocation.
 @param arr The array to which the value is to be inserted.
    Returns false if it is NULL or not an array.
 @param str A UTF-8 string, null-terminator is not required.
 @param len The length of the string, in bytes.
 @return Whether the operation was successful.
 @warning The input string is not copied, you should keep this string unmodified
    for the lifetime of this JSON document.
 */
fred_api_inline bool fred_mut_arr_add_strn(fred_mut_doc *doc,
                                               fred_mut_val *arr,
                                               const char *str,
                                               size_t len);

/**
 Adds a string value at the end of the array (copied).
 @param doc The `doc` is only used for memory allocation.
 @param arr The array to which the value is to be inserted.
    Returns false if it is NULL or not an array.
 @param str A null-terminated UTF-8 string.
 @return Whether the operation was successful.
 */
fred_api_inline bool fred_mut_arr_add_strcpy(fred_mut_doc *doc,
                                                 fred_mut_val *arr,
                                                 const char *str);

/**
 Adds a string value at the end of the array (copied).
 @param doc The `doc` is only used for memory allocation.
 @param arr The array to which the value is to be inserted.
    Returns false if it is NULL or not an array.
 @param str A UTF-8 string, null-terminator is not required.
 @param len The length of the string, in bytes.
 @return Whether the operation was successful.
 */
fred_api_inline bool fred_mut_arr_add_strncpy(fred_mut_doc *doc,
                                                  fred_mut_val *arr,
                                                  const char *str,
                                                  size_t len);

/**
 Creates and adds a new array at the end of the array.
 @param doc The `doc` is only used for memory allocation.
 @param arr The array to which the value is to be inserted.
    Returns false if it is NULL or not an array.
 @return The new array, or NULL on error.
 */
fred_api_inline fred_mut_val *fred_mut_arr_add_arr(fred_mut_doc *doc,
                                                         fred_mut_val *arr);

/**
 Creates and adds a new object at the end of the array.
 @param doc The `doc` is only used for memory allocation.
 @param arr The array to which the value is to be inserted.
    Returns false if it is NULL or not an array.
 @return The new object, or NULL on error.
 */
fred_api_inline fred_mut_val *fred_mut_arr_add_obj(fred_mut_doc *doc,
                                                         fred_mut_val *arr);



/*==============================================================================
 * MARK: - Mutable JSON Object API
 *============================================================================*/

/** Returns the number of key-value pairs in this object.
    Returns 0 if `obj` is NULL or type is not object. */
fred_api_inline size_t fred_mut_obj_size(const fred_mut_val *obj);

/** Returns the value to which the specified key is mapped, the last one if the
    key is repeated.
    Returns NULL if this object contains no mapping for the key.
    Returns NULL if `obj/key` is NULL, or type is not object.

    The `key` should be a null-terminated UTF-8 string.

    @warning This function takes a linear search time. */
fred_api_inline fred_mut_val *fred_mut_obj_get(const fred_mut_val *obj,
                                                     const char *key);

/** Returns the value to which the specified key is mapped, the last one if the
    key is repeated.
    Returns NULL if this object contains no mapping for the key.
    Returns NULL if `obj/key` is NULL, or type is not object.

    The `key` should be a UTF-8 string, null-terminator is not required.
    The `key_len` should be the length of the key, in bytes.

    @warning This function takes a linear search time. */
fred_api_inline fred_mut_val *fred_mut_obj_getn(const fred_mut_val *obj,
                                                      const char *key,
                                                      size_t key_len);



/*==============================================================================
 * MARK: - Mutable JSON Object Iterator API
 *============================================================================*/

/**
 A mutable JSON object iterator.

 @warning You should not modify the object while iterating over it, but you can
    use `fred_mut_obj_iter_remove()` to remove current value.

 @b Example
 @code
    fred_mut_val *key, *val;
    fred_mut_obj_iter iter = fred_mut_obj_iter_with(obj);
    while ((key = fred_mut_obj_iter_next(&iter))) {
        val = fred_mut_obj_iter_get_val(key);
        your_func(key, val);
        if (your_val_is_unused(key, val)) {
            fred_mut_obj_iter_remove(&iter);
        }
    }
 @endcode

 If the ordering of the keys is known at compile-time, you can use this method
 to speed up value lookups:
 @code
    // {"k1":1, "k2": 3, "k3": 3}
    fred_mut_val *key, *val;
    fred_mut_obj_iter iter = fred_mut_obj_iter_with(obj);
    fred_mut_val *v1 = fred_mut_obj_iter_get(&iter, "k1");
    fred_mut_val *v3 = fred_mut_obj_iter_get(&iter, "k3");
 @endcode
 @see `fred_mut_obj_iter_get()` and `fred_mut_obj_iter_getn()`
 */
typedef struct fred_mut_obj_iter {
    size_t idx; /**< next key's index */
    size_t max; /**< maximum key index (obj.size) */
    fred_mut_val *cur; /**< current key */
    fred_mut_val *pre; /**< previous key */
    fred_mut_val *obj; /**< the object being iterated */
} fred_mut_obj_iter;

/**
 Initialize an iterator for this object.

 @param obj The object to be iterated over.
    If `obj` is NULL or not an object, `iter` is cleared.
 @param iter The iterator to be initialized.
    If `iter` is NULL, returns false.
 @return true if the `iter` has been successfully initialized.

 @note The iterator does not need to be destroyed.
 */
fred_api_inline bool fred_mut_obj_iter_init(fred_mut_val *obj,
    fred_mut_obj_iter *iter);

/**
 Create an iterator with an object, same as `fred_mut_obj_iter_init()`.

 @param obj The object to be iterated over.
    If `obj` is NULL or not an object, returns an empty iterator.
 @return A new iterator for the object.

 @note The iterator does not need to be destroyed.
 */
fred_api_inline fred_mut_obj_iter fred_mut_obj_iter_with(
    fred_mut_val *obj);

/**
 Returns whether the iteration has more elements.
 If `iter` is NULL, returns false.
 */
fred_api_inline bool fred_mut_obj_iter_has_next(
    fred_mut_obj_iter *iter);

/**
 Returns the next key in the iteration, or NULL on end.
 If `iter` is NULL, returns NULL.
 */
fred_api_inline fred_mut_val *fred_mut_obj_iter_next(
    fred_mut_obj_iter *iter);

/**
 Returns the value for key inside the iteration.
 If `iter` is NULL, returns NULL.
 */
fred_api_inline fred_mut_val *fred_mut_obj_iter_get_val(
    fred_mut_val *key);

/**
 Removes current key-value pair in the iteration, returns the removed value.
 If `iter` is NULL, returns NULL.
 */
fred_api_inline fred_mut_val *fred_mut_obj_iter_remove(
    fred_mut_obj_iter *iter);

/**
 Iterates to a specified key and returns the value.

 This function is like `fred_mut_obj_get()`, but returns the next member with
 the key instead of the last one if the key is repeated, and is much faster
 if the ordering of the keys is known at compile-time and you are using the same
 order to look up the values. If the key exists in this object, then the
 iterator will stop at the next key, otherwise the iterator will not change and
 NULL is returned.

 @param iter The object iterator, should not be NULL.
 @param key The key, should be a UTF-8 string with null-terminator.
 @return The value to which the specified key is mapped.
    NULL if the key is not found or arguments are invalid.

 @warning This function takes a linear search time if the key is not nearby.
 */
fred_api_inline fred_mut_val *fred_mut_obj_iter_get(
    fred_mut_obj_iter *iter, const char *key);

/**
 Iterates to a specified key and returns the value.

 This function is like `fred_mut_obj_getn()`, but returns the next member with
 the key instead of the last one if the key is repeated, and is much faster
 if the ordering of the keys is known at compile-time and you are using the same
 order to look up the values. If the key exists in this object, then the
 iterator will stop at the next key, otherwise the iterator will not change and
 NULL is returned.

 @param iter The object iterator, should not be NULL.
 @param key The key, should be a UTF-8 string, null-terminator is not required.
 @param key_len The length of `key`, in bytes.
 @return The value to which the specified key is mapped.
    NULL if the key is not found or arguments are invalid.

 @warning This function takes a linear search time if the key is not nearby.
 */
fred_api_inline fred_mut_val *fred_mut_obj_iter_getn(
    fred_mut_obj_iter *iter, const char *key, size_t key_len);

/**
 Macro for iterating over an object.
 It works like iterator, but with a more intuitive API.

 @warning You should not modify the object while iterating over it.

 @b Example
 @code
    size_t idx, max;
    fred_mut_val *key, *val;
    fred_mut_obj_foreach(obj, idx, max, key, val) {
        your_func(key, val);
    }
 @endcode
 */
#define fred_mut_obj_foreach(obj, idx, max, key, val) \
    for ((idx) = 0, \
        (max) = fred_mut_obj_size(obj), \
        (key) = (max) ? ((fred_mut_val *)(obj)->uni.ptr)->next->next : NULL, \
        (val) = (key) ? (key)->next : NULL; \
        (idx) < (max); \
        (idx)++, \
        (key) = (val)->next, \
        (val) = (key)->next)



/*==============================================================================
 * MARK: - Mutable JSON Object Creation API
 *============================================================================*/

/** Creates and returns a mutable object, returns NULL on error. */
fred_api_inline fred_mut_val *fred_mut_obj(fred_mut_doc *doc);

/**
 Creates and returns a mutable object with keys and values, returns NULL on
 error. The keys and values are not copied. They should be null-terminated
 UTF-8 strings.

 @warning The input strings are not copied; you should keep them
    unmodified for the lifetime of this JSON document.

 @b Example
 @code
    const char *keys[2] = { "id", "name" };
    const char *vals[2] = { "01", "Harry" };
    fred_mut_val *obj = fred_mut_obj_with_str(doc, keys, vals, 2);
 @endcode
 */
fred_api_inline fred_mut_val *fred_mut_obj_with_str(fred_mut_doc *doc,
                                                          const char **keys,
                                                          const char **vals,
                                                          size_t count);

/**
 Creates and returns a mutable object with key-value pairs and pair count,
 returns NULL on error. The keys and values are not copied. They should be
 null-terminated UTF-8 strings.

 @warning The input strings are not copied; you should keep them
    unmodified for the lifetime of this JSON document.

 @b Example
 @code
    const char *kv_pairs[4] = { "id", "01", "name", "Harry" };
    fred_mut_val *obj = fred_mut_obj_with_kv(doc, kv_pairs, 2);
 @endcode
 */
fred_api_inline fred_mut_val *fred_mut_obj_with_kv(fred_mut_doc *doc,
                                                         const char **kv_pairs,
                                                         size_t pair_count);



/*==============================================================================
 * MARK: - Mutable JSON Object Modification API
 *============================================================================*/

/**
 Adds a key-value pair at the end of the object.
 This function allows duplicate keys in one object.
 @param obj The object to which the new key-value pair is to be added.
 @param key The key, should be a string which is created by `fred_mut_str()`,
    `fred_mut_strn()`, `fred_mut_strcpy()` or `fred_mut_strncpy()`.
 @param val The value to add to the object.
 @return Whether the operation was successful.
 */
fred_api_inline bool fred_mut_obj_add(fred_mut_val *obj,
                                          fred_mut_val *key,
                                          fred_mut_val *val);
/**
 Sets a key-value pair at the end of the object.
 This function may remove all key-value pairs for the given key before adding.
 @param obj The object to which the new key-value pair is to be added.
 @param key The key, should be a string which is created by `fred_mut_str()`,
    `fred_mut_strn()`, `fred_mut_strcpy()` or `fred_mut_strncpy()`.
 @param val The value to add to the object. If this value is null, the behavior
    is the same as `fred_mut_obj_remove()`.
 @return Whether the operation was successful.
 */
fred_api_inline bool fred_mut_obj_put(fred_mut_val *obj,
                                          fred_mut_val *key,
                                          fred_mut_val *val);

/**
 Inserts a key-value pair to the object at the given position.
 This function allows duplicate keys in one object.
 @param obj The object to which the new key-value pair is to be added.
 @param key The key, should be a string which is created by `fred_mut_str()`,
    `fred_mut_strn()`, `fred_mut_strcpy()` or `fred_mut_strncpy()`.
 @param val The value to add to the object.
 @param idx The index to which to insert the new pair.
 @return Whether the operation was successful.
 */
fred_api_inline bool fred_mut_obj_insert(fred_mut_val *obj,
                                             fred_mut_val *key,
                                             fred_mut_val *val,
                                             size_t idx);

/**
 Removes all key-value pairs from the object with the given key.
 @param obj The object from which the key-value pair is to be removed.
 @param key The key, should be a string value.
 @return The first matched value, or NULL if no matched value.
 @warning This function takes a linear search time.
 */
fred_api_inline fred_mut_val *fred_mut_obj_remove(fred_mut_val *obj,
                                                        fred_mut_val *key);

/**
 Removes all key-value pairs from the object with the given key.
 @param obj The object from which the key-value pair is to be removed.
 @param key The key, should be a UTF-8 string with null-terminator.
 @return The first matched value, or NULL if no matched value.
 @warning This function takes a linear search time.
 */
fred_api_inline fred_mut_val *fred_mut_obj_remove_key(
    fred_mut_val *obj, const char *key);

/**
 Removes all key-value pairs from the object with the given key.
 @param obj The object from which the key-value pair is to be removed.
 @param key The key, should be a UTF-8 string, null-terminator is not required.
 @param key_len The length of the key.
 @return The first matched value, or NULL if no matched value.
 @warning This function takes a linear search time.
 */
fred_api_inline fred_mut_val *fred_mut_obj_remove_keyn(
    fred_mut_val *obj, const char *key, size_t key_len);

/**
 Removes all key-value pairs in this object.
 @param obj The object from which all of the values are to be removed.
 @return Whether the operation was successful.
 */
fred_api_inline bool fred_mut_obj_clear(fred_mut_val *obj);

/**
 Replaces value from the object with given key.
 If the key does not exist, or the value is NULL, it will fail.
 @param obj The object to which the value is to be replaced.
 @param key The key, should be a string value.
 @param val The value to replace into the object.
 @return Whether the operation was successful.
 @warning This function takes a linear search time.
 */
fred_api_inline bool fred_mut_obj_replace(fred_mut_val *obj,
                                              fred_mut_val *key,
                                              fred_mut_val *val);

/**
 Rotates key-value pairs in the object for the given number of times.
 For example: `{"a":1,"b":2,"c":3,"d":4}` rotate 1 is
 `{"b":2,"c":3,"d":4,"a":1}`.
 @param obj The object to be rotated.
 @param idx Index (or times) to rotate.
 @return Whether the operation was successful.
 @warning This function takes a linear search time.
 */
fred_api_inline bool fred_mut_obj_rotate(fred_mut_val *obj,
                                             size_t idx);



/*==============================================================================
 * MARK: - Mutable JSON Object Modification Convenience API
 *============================================================================*/

/** Adds a `null` value at the end of the object.
    The `key` should be a null-terminated UTF-8 string.
    This function allows duplicate keys in one object.

    @warning The key string is not copied, you should keep the string
        unmodified for the lifetime of this JSON document. */
fred_api_inline bool fred_mut_obj_add_null(fred_mut_doc *doc,
                                               fred_mut_val *obj,
                                               const char *key);

/** Adds a `true` value at the end of the object.
    The `key` should be a null-terminated UTF-8 string.
    This function allows duplicate keys in one object.

    @warning The key string is not copied, you should keep the string
        unmodified for the lifetime of this JSON document. */
fred_api_inline bool fred_mut_obj_add_true(fred_mut_doc *doc,
                                               fred_mut_val *obj,
                                               const char *key);

/** Adds a `false` value at the end of the object.
    The `key` should be a null-terminated UTF-8 string.
    This function allows duplicate keys in one object.

    @warning The key string is not copied, you should keep the string
        unmodified for the lifetime of this JSON document. */
fred_api_inline bool fred_mut_obj_add_false(fred_mut_doc *doc,
                                                fred_mut_val *obj,
                                                const char *key);

/** Adds a bool value at the end of the object.
    The `key` should be a null-terminated UTF-8 string.
    This function allows duplicate keys in one object.

    @warning The key string is not copied, you should keep the string
        unmodified for the lifetime of this JSON document. */
fred_api_inline bool fred_mut_obj_add_bool(fred_mut_doc *doc,
                                               fred_mut_val *obj,
                                               const char *key, bool val);

/** Adds an unsigned integer value at the end of the object.
    The `key` should be a null-terminated UTF-8 string.
    This function allows duplicate keys in one object.

    @warning The key string is not copied, you should keep the string
        unmodified for the lifetime of this JSON document. */
fred_api_inline bool fred_mut_obj_add_uint(fred_mut_doc *doc,
                                               fred_mut_val *obj,
                                               const char *key, uint64_t val);

/** Adds a signed integer value at the end of the object.
    The `key` should be a null-terminated UTF-8 string.
    This function allows duplicate keys in one object.

    @warning The key string is not copied, you should keep the string
        unmodified for the lifetime of this JSON document. */
fred_api_inline bool fred_mut_obj_add_sint(fred_mut_doc *doc,
                                               fred_mut_val *obj,
                                               const char *key, int64_t val);

/** Adds an int value at the end of the object.
    The `key` should be a null-terminated UTF-8 string.
    This function allows duplicate keys in one object.

    @warning The key string is not copied, you should keep the string
        unmodified for the lifetime of this JSON document. */
fred_api_inline bool fred_mut_obj_add_int(fred_mut_doc *doc,
                                              fred_mut_val *obj,
                                              const char *key, int64_t val);

/** Adds a float value at the end of the object.
    The `key` should be a null-terminated UTF-8 string.
    This function allows duplicate keys in one object.

    @warning The key string is not copied, you should keep the string
        unmodified for the lifetime of this JSON document. */
fred_api_inline bool fred_mut_obj_add_float(fred_mut_doc *doc,
                                                fred_mut_val *obj,
                                                const char *key, float val);

/** Adds a double value at the end of the object.
    The `key` should be a null-terminated UTF-8 string.
    This function allows duplicate keys in one object.

    @warning The key string is not copied, you should keep the string
        unmodified for the lifetime of this JSON document. */
fred_api_inline bool fred_mut_obj_add_double(fred_mut_doc *doc,
                                                 fred_mut_val *obj,
                                                 const char *key, double val);

/** Adds a real value at the end of the object.
    The `key` should be a null-terminated UTF-8 string.
    This function allows duplicate keys in one object.

    @warning The key string is not copied, you should keep the string
        unmodified for the lifetime of this JSON document. */
fred_api_inline bool fred_mut_obj_add_real(fred_mut_doc *doc,
                                               fred_mut_val *obj,
                                               const char *key, double val);

/** Adds a string value at the end of the object.
    The `key` and `val` should be null-terminated UTF-8 strings.
    This function allows duplicate keys in one object.

    @warning The key/value strings are not copied, you should keep these strings
        unmodified for the lifetime of this JSON document. */
fred_api_inline bool fred_mut_obj_add_str(fred_mut_doc *doc,
                                              fred_mut_val *obj,
                                              const char *key, const char *val);

/** Adds a string value at the end of the object.
    The `key` should be a null-terminated UTF-8 string.
    The `val` should be a UTF-8 string, null-terminator is not required.
    The `len` should be the length of the `val`, in bytes.
    This function allows duplicate keys in one object.

    @warning The key/value strings are not copied, you should keep these strings
        unmodified for the lifetime of this JSON document. */
fred_api_inline bool fred_mut_obj_add_strn(fred_mut_doc *doc,
                                               fred_mut_val *obj,
                                               const char *key,
                                               const char *val, size_t len);

/** Adds a string value at the end of the object.
    The `key` and `val` should be null-terminated UTF-8 strings.
    The value string is copied.
    This function allows duplicate keys in one object.

    @warning The key string is not copied, you should keep the string
        unmodified for the lifetime of this JSON document. */
fred_api_inline bool fred_mut_obj_add_strcpy(fred_mut_doc *doc,
                                                 fred_mut_val *obj,
                                                 const char *key,
                                                 const char *val);

/** Adds a string value at the end of the object.
    The `key` should be a null-terminated UTF-8 string.
    The `val` should be a UTF-8 string, null-terminator is not required.
    The `len` should be the length of the `val`, in bytes.
    This function allows duplicate keys in one object.

    @warning The key strings are not copied, you should keep these strings
        unmodified for the lifetime of this JSON document. */
fred_api_inline bool fred_mut_obj_add_strncpy(fred_mut_doc *doc,
                                                  fred_mut_val *obj,
                                                  const char *key,
                                                  const char *val, size_t len);

/**
 Creates and adds a new array to the target object.
 The `key` should be a null-terminated UTF-8 string.
 This function allows duplicate keys in one object.

 @warning The key string is not copied, you should keep these strings
          unmodified for the lifetime of this JSON document.
 @return The new array, or NULL on error.
 */
fred_api_inline fred_mut_val *fred_mut_obj_add_arr(fred_mut_doc *doc,
                                                         fred_mut_val *obj,
                                                         const char *key);

/**
 Creates and adds a new object to the target object.
 The `key` should be a null-terminated UTF-8 string.
 This function allows duplicate keys in one object.

 @warning The key string is not copied, you should keep these strings
          unmodified for the lifetime of this JSON document.
 @return The new object, or NULL on error.
 */
fred_api_inline fred_mut_val *fred_mut_obj_add_obj(fred_mut_doc *doc,
                                                         fred_mut_val *obj,
                                                         const char *key);

/** Adds a JSON value at the end of the object.
    The `key` should be a null-terminated UTF-8 string.
    This function allows duplicate keys in one object.

    @warning The key string is not copied, you should keep the string
        unmodified for the lifetime of this JSON document. */
fred_api_inline bool fred_mut_obj_add_val(fred_mut_doc *doc,
                                              fred_mut_val *obj,
                                              const char *key,
                                              fred_mut_val *val);

/** Removes all key-value pairs for the given key.
    Returns the first value to which the specified key is mapped or NULL if this
    object contains no mapping for the key.
    The `key` should be a null-terminated UTF-8 string.

    @warning This function takes a linear search time. */
fred_api_inline fred_mut_val *fred_mut_obj_remove_str(
    fred_mut_val *obj, const char *key);

/** Removes all key-value pairs for the given key.
    Returns the first value to which the specified key is mapped or NULL if this
    object contains no mapping for the key.
    The `key` should be a UTF-8 string, null-terminator is not required.
    The `len` should be the length of the key, in bytes.

    @warning This function takes a linear search time. */
fred_api_inline fred_mut_val *fred_mut_obj_remove_strn(
    fred_mut_val *obj, const char *key, size_t len);

/** Replaces all matching keys with the new key.
    Returns true if at least one key was renamed.
    The `key` and `new_key` should be a null-terminated UTF-8 string.
    The `new_key` is copied and held by doc.

    @warning This function takes a linear search time.
    If `new_key` already exists, it will cause duplicate keys.
 */
fred_api_inline bool fred_mut_obj_rename_key(fred_mut_doc *doc,
                                                 fred_mut_val *obj,
                                                 const char *key,
                                                 const char *new_key);

/** Replaces all matching keys with the new key.
    Returns true if at least one key was renamed.
    The `key` and `new_key` should be a UTF-8 string,
    null-terminator is not required. The `new_key` is copied and held by doc.

    @warning This function takes a linear search time.
    If `new_key` already exists, it will cause duplicate keys.
 */
fred_api_inline bool fred_mut_obj_rename_keyn(fred_mut_doc *doc,
                                                  fred_mut_val *obj,
                                                  const char *key,
                                                  size_t len,
                                                  const char *new_key,
                                                  size_t new_len);



/*==============================================================================
 * MARK: - FRED Value API
 * The values that JSON does not have: tags, dates and times, byte strings and
 * integers beyond 64 bits. `fred_mut_xxx` are the same for mutable values.
 *============================================================================*/

/**
 The fields of a date or a time. The kind of the value says which fields have a
 meaning; the others are 0.
 */
typedef struct fred_temporal {
    /** The kind: `FRED_SUBTYPE_DATE`, `FRED_SUBTYPE_TIME`,
        `FRED_SUBTYPE_LOCAL` or `FRED_SUBTYPE_OFFSET`. */
    fred_subtype kind;
    uint8_t month;  /**< 1 to 12 */
    uint8_t day;    /**< 1 to 31 */
    uint8_t hour;   /**< 0 to 23 */
    uint8_t minute; /**< 0 to 59 */
    uint8_t second; /**< 0 to 60, 60 is a leap second */
    /** Number of digits in the fraction of the second, 0 to 9.
        When reading, this is the count in the text, without the zeros after
        the ninth digit. When writing, this is the minimum: more digits are
        written if `nanosecond` needs them. */
    uint8_t fraction;
    /** The offset is `-00:00`: UTC time, with an unknown local offset. */
    bool unknown_offset;
    int16_t year;        /**< 0 to 9999, proleptic Gregorian calendar */
    int16_t offset;      /**< minutes east of UTC, -1439 to 1439 */
    uint32_t nanosecond; /**< 0 to 999999999 */
} fred_temporal;

/**
 Read the fields from the text of a date or a time.
 @param str The text, such as `2026-12-17T14:35:54.5Z`. Null-terminator is not
    required.
 @param len The length of the text, in bytes. All of it must be used.
 @param out The fields. It can be NULL, to only check the text.
 @return false if the text is not a FRED date or time, or if `out` is not NULL
    and the fraction has digits beyond the nanosecond that are not 0.
 */
fred_api bool fred_temporal_parse(const char *str, size_t len,
                                      fred_temporal *out);

/** Size of the buffer for `fred_temporal_write()`. */
#define FRED_TEMPORAL_BUF_LEN 40

/**
 Write the text of a date or a time. An offset of 0 is written as `Z`.
 @param tmp The fields.
 @param buf At least `FRED_TEMPORAL_BUF_LEN` bytes. A null-terminator is added.
 @return The length of the text, or 0 if a field is out of range.
 */
fred_api size_t fred_temporal_write(const fred_temporal *tmp, char *buf);

/** Returns whether the string can be a bare key: it is a FRED identifier or one
    of the keywords `true`, `false`, `null`, `inf`, `nan`. */
fred_api bool fred_is_identifier(const char *str, size_t len);

/** Returns whether the value is an integer beyond 64 bits, kept as text.
    Returns false if `val` is NULL. */
fred_api_inline bool fred_is_bigint(const fred_val *val);

/** Returns whether the value is a date, a time or a date-time.
    Returns false if `val` is NULL. */
fred_api_inline bool fred_is_temporal(const fred_val *val);

/** Returns whether the value is a date, such as `2026-12-17`.
    Returns false if `val` is NULL. */
fred_api_inline bool fred_is_date(const fred_val *val);

/** Returns whether the value is a local time, such as `14:35:54.83`.
    Returns false if `val` is NULL. */
fred_api_inline bool fred_is_time(const fred_val *val);

/** Returns whether the value is a date-time without offset.
    Returns false if `val` is NULL. */
fred_api_inline bool fred_is_local_datetime(const fred_val *val);

/** Returns whether the value is a date-time with an offset.
    Returns false if `val` is NULL. */
fred_api_inline bool fred_is_offset_datetime(const fred_val *val);

/** Returns whether the value is a byte string.
    Returns false if `val` is NULL. */
fred_api_inline bool fred_is_bytes(const fred_val *val);

/** Returns whether the value is a tagged value.
    Returns false if `val` is NULL. */
fred_api_inline bool fred_is_tag(const fred_val *val);

/** Returns the text of a BIGINT, such as `18446744073709551616` or
    `-9223372036854775809`. The text has no `_`, and an integer read with a base
    prefix keeps it: `0x10000000000000000`. The length is `fred_get_len()`.
    Returns NULL if `val` is NULL or type is not BIGINT. */
fred_api_inline const char *fred_get_bigint(const fred_val *val);

/** Returns the text of a date or a time, as it was read. The length is
    `fred_get_len()`.
    Returns NULL if `val` is NULL or type is not temporal. */
fred_api_inline const char *fred_get_temporal_str(const fred_val *val);

/** Get the fields of a date or a time.
    Returns false if `val` or `out` is NULL, if type is not temporal, or if the
    fraction of the second has digits beyond the nanosecond that are not 0;
    `fred_get_temporal_str()` has all the digits. */
fred_api bool fred_get_temporal(const fred_val *val, fred_temporal *out);

/** Returns the data of a byte string. The length is `fred_get_len()`, and
    there is a 0 after the last byte.
    Returns NULL if `val` is NULL or type is not bytes. */
fred_api_inline const uint8_t *fred_get_bytes(const fred_val *val);

/** Returns the name of a tag, a string value.
    Returns NULL if `val` is NULL or type is not tag. */
fred_api_inline fred_val *fred_tag_get_name(const fred_val *val);

/** Returns the metadata of a tag, an object.
    Returns NULL if `val` is NULL, type is not tag, or there is no metadata. */
fred_api_inline fred_val *fred_tag_get_meta(const fred_val *val);

/** Returns the value of a tag; the value of `.a` is `null`.
    Returns NULL if `val` is NULL or type is not tag. */
fred_api_inline fred_val *fred_tag_get_val(const fred_val *val);

/** Returns whether the value is a tag with this name.
    The `name` should be a null-terminated UTF-8 string.
    Returns false if `val` or `name` is NULL, or type is not tag. */
fred_api_inline bool fred_tag_equals_name(const fred_val *val,
                                              const char *name);

/** Returns whether the value is an integer beyond 64 bits, kept as text.
    Returns false if `val` is NULL. */
fred_api_inline bool fred_mut_is_bigint(const fred_mut_val *val);

/** Returns whether the value is a date, a time or a date-time.
    Returns false if `val` is NULL. */
fred_api_inline bool fred_mut_is_temporal(const fred_mut_val *val);

/** Returns whether the value is a date, such as `2026-12-17`.
    Returns false if `val` is NULL. */
fred_api_inline bool fred_mut_is_date(const fred_mut_val *val);

/** Returns whether the value is a local time, such as `14:35:54.83`.
    Returns false if `val` is NULL. */
fred_api_inline bool fred_mut_is_time(const fred_mut_val *val);

/** Returns whether the value is a date-time without offset.
    Returns false if `val` is NULL. */
fred_api_inline bool fred_mut_is_local_datetime(const fred_mut_val *val);

/** Returns whether the value is a date-time with an offset.
    Returns false if `val` is NULL. */
fred_api_inline bool fred_mut_is_offset_datetime(const fred_mut_val *val);

/** Returns whether the value is a byte string.
    Returns false if `val` is NULL. */
fred_api_inline bool fred_mut_is_bytes(const fred_mut_val *val);

/** Returns whether the value is a tagged value.
    Returns false if `val` is NULL. */
fred_api_inline bool fred_mut_is_tag(const fred_mut_val *val);

/** Returns the text of a BIGINT, such as `18446744073709551616` or
    `-9223372036854775809`. The text has no `_`, and an integer read with a base
    prefix keeps it: `0x10000000000000000`. The length is `fred_mut_get_len()`.
    Returns NULL if `val` is NULL or type is not BIGINT. */
fred_api_inline const char *fred_mut_get_bigint(const fred_mut_val *val);

/** Returns the text of a date or a time, as it was read. The length is
    `fred_mut_get_len()`.
    Returns NULL if `val` is NULL or type is not temporal. */
fred_api_inline const char *fred_mut_get_temporal_str(const fred_mut_val *val);

/** Get the fields of a date or a time.
    Returns false if `val` or `out` is NULL, if type is not temporal, or if the
    fraction of the second has digits beyond the nanosecond that are not 0;
    `fred_mut_get_temporal_str()` has all the digits. */
fred_api bool fred_mut_get_temporal(const fred_mut_val *val,
                                        fred_temporal *out);

/** Returns the data of a byte string. The length is `fred_mut_get_len()`, and
    there is a 0 after the last byte.
    Returns NULL if `val` is NULL or type is not bytes. */
fred_api_inline const uint8_t *fred_mut_get_bytes(const fred_mut_val *val);

/** Returns the name of a tag, a string value.
    Returns NULL if `val` is NULL or type is not tag. */
fred_api_inline fred_mut_val *fred_mut_tag_get_name(const fred_mut_val *val);

/** Returns the metadata of a tag, an object.
    Returns NULL if `val` is NULL, type is not tag, or there is no metadata. */
fred_api_inline fred_mut_val *fred_mut_tag_get_meta(const fred_mut_val *val);

/** Returns the value of a tag; the value of `.a` is `null`.
    Returns NULL if `val` is NULL or type is not tag. */
fred_api_inline fred_mut_val *fred_mut_tag_get_val(const fred_mut_val *val);

/** Returns whether the value is a tag with this name.
    The `name` should be a null-terminated UTF-8 string.
    Returns false if `val` or `name` is NULL, or type is not tag. */
fred_api_inline bool fred_mut_tag_equals_name(const fred_mut_val *val,
                                                  const char *name);

/** Creates and returns a BIGINT value, returns NULL on error.
    The `str` should be a FRED integer without `_`: `-?[0-9]+`, or hexadecimal,
    octal or binary digits after `0x`, `0o` or `0b`. The text is copied. An
    integer that fits in 64 bits becomes a normal integer value. */
fred_api fred_mut_val *fred_mut_bigint(fred_mut_doc *doc,
                                             const char *str, size_t len);

/** Creates and returns a date or a time from its fields, returns NULL on error
    or if a field is out of range. */
fred_api fred_mut_val *fred_mut_temporal(fred_mut_doc *doc,
                                               const fred_temporal *tmp);

/** Creates and returns a date or a time from its text, returns NULL on error or
    if the text is not a FRED date or time. The text is copied, and can have any
    number of digits in the fraction of the second. */
fred_api fred_mut_val *fred_mut_temporal_strn(fred_mut_doc *doc,
                                                    const char *str,
                                                    size_t len);

/** Creates and returns a byte string, returns NULL on error.
    The `dat` may be NULL if `len` is 0.
    @warning The data is not copied, you should keep it unmodified for the
        lifetime of this document. */
fred_api_inline fred_mut_val *fred_mut_bytes(fred_mut_doc *doc,
                                                   const uint8_t *dat,
                                                   size_t len);

/** Creates and returns a byte string, returns NULL on error.
    The data is copied and held by the document.
    The `dat` may be NULL if `len` is 0. */
fred_api_inline fred_mut_val *fred_mut_bytescpy(fred_mut_doc *doc,
                                                      const uint8_t *dat,
                                                      size_t len);

/** Creates and returns a tag, returns NULL on error.
    The `name` should be a null-terminated UTF-8 string. It is checked when the
    tag is written, not here: it must be an identifier and not a keyword.
    The tag takes `val`, which must not belong to a container. Pass NULL as
    `val` for a tag without value, such as `.a`: the value is `null`.
    @warning The name is not copied, you should keep it unmodified for the
        lifetime of this document. */
fred_api_inline fred_mut_val *fred_mut_tag(fred_mut_doc *doc,
                                                 const char *name,
                                                 fred_mut_val *val);

/** Creates and returns a tag, returns NULL on error. Same as `fred_mut_tag()`,
    but the name has a length, and it is copied and held by the document. */
fred_api_inline fred_mut_val *fred_mut_tagncpy(fred_mut_doc *doc,
                                                     const char *name,
                                                     size_t len,
                                                     fred_mut_val *val);

/** Sets the metadata of a tag and returns true on success.
    The tag takes `meta`, an object which must not belong to a container. An
    empty object is the same as no metadata. NULL removes the metadata. */
fred_api_inline bool fred_mut_tag_set_meta(fred_mut_val *tag,
                                               fred_mut_val *meta);

/** Sets the value of a tag and returns true on success.
    The tag takes `val`, which must not belong to a container. */
fred_api_inline bool fred_mut_tag_set_val(fred_mut_val *tag,
                                              fred_mut_val *val);



#if !defined(FRED_DISABLE_UTILS) || !FRED_DISABLE_UTILS

/*==============================================================================
 * MARK: - JSON Pointer API (RFC 6901)
 * https://tools.ietf.org/html/rfc6901
 *============================================================================*/

/** JSON Pointer error code. */
typedef uint32_t fred_ptr_code;

/** No JSON pointer error. */
static const fred_ptr_code FRED_PTR_ERR_NONE = 0;

/** Invalid input parameter, such as NULL input. */
static const fred_ptr_code FRED_PTR_ERR_PARAMETER = 1;

/** JSON pointer syntax error, such as invalid escape or missing prefix. */
static const fred_ptr_code FRED_PTR_ERR_SYNTAX = 2;

/** JSON pointer resolve failed, such as index out of range, key not found. */
static const fred_ptr_code FRED_PTR_ERR_RESOLVE = 3;

/** Document's root is NULL, but it is required for the function call. */
static const fred_ptr_code FRED_PTR_ERR_NULL_ROOT = 4;

/** Cannot set root as the target is not a document. */
static const fred_ptr_code FRED_PTR_ERR_SET_ROOT = 5;

/** The memory allocation failed and a new value could not be created. */
static const fred_ptr_code FRED_PTR_ERR_MEMORY_ALLOCATION = 6;

/** Error information for JSON pointer. */
typedef struct fred_ptr_err {
    /** Error code, see `fred_ptr_code` for all possible values. */
    fred_ptr_code code;
    /** Error message, constant, no need to free (NULL if no error). */
    const char *msg;
    /** Error byte position for input JSON pointer (0 if no error). */
    size_t pos;
} fred_ptr_err;

/**
 A context for JSON pointer operation.

 This struct stores the context of JSON Pointer operation result. The struct
 can be used with three helper functions: `ctx_append()`, `ctx_replace()`, and
 `ctx_remove()`, which perform the corresponding operations on the container
 without re-parsing the JSON Pointer.

 For example:
 @code
    // doc before: {"a":[0,1,null]}
    // ptr: "/a/2"
    val = fred_mut_doc_ptr_getx(doc, ptr, strlen(ptr), &ctx, &err);
    if (fred_is_null(val)) {
        fred_ptr_ctx_remove(&ctx);
    }
    // doc after: {"a":[0,1]}
 @endcode
 */
typedef struct fred_ptr_ctx {
    /**
     The container (parent) of the target value. It can be either an array or
     an object. If the target location has no value, but all its parent
     containers exist, and the target location can be used to insert a new
     value, then `ctn` is the parent container of the target location.
     Otherwise, `ctn` is NULL.
     */
    fred_mut_val *ctn;
    /**
     The previous sibling of the target value. It can be either a value in an
     array or a key in an object. As the container is a `circular linked list`
     of elements, `pre` is the previous node of the target value. If the
     operation is `add` or `set`, then `pre` is the previous node of the new
     value, not the original target value. If the target value does not exist,
     `pre` is NULL.
     */
    fred_mut_val *pre;
    /**
     The removed value if the operation is `set`, `replace` or `remove`. It can
     be used to restore the original state of the document if needed.
     */
    fred_mut_val *old;
} fred_ptr_ctx;

/**
 Get value by a JSON Pointer.
 @param doc The JSON document to be queried.
 @param ptr The JSON pointer string (UTF-8 with null-terminator).
 @return The value referenced by the JSON pointer.
    NULL if `doc` or `ptr` is NULL, or the JSON pointer cannot be resolved.
 */
fred_api_inline fred_val *fred_doc_ptr_get(const fred_doc *doc,
                                                 const char *ptr);

/**
 Get value by a JSON Pointer.
 @param doc The JSON document to be queried.
 @param ptr The JSON pointer string (UTF-8, null-terminator is not required).
 @param len The length of `ptr` in bytes.
 @return The value referenced by the JSON pointer.
    NULL if `doc` or `ptr` is NULL, or the JSON pointer cannot be resolved.
 */
fred_api_inline fred_val *fred_doc_ptr_getn(const fred_doc *doc,
                                                  const char *ptr, size_t len);

/**
 Get value by a JSON Pointer.
 @param doc The JSON document to be queried.
 @param ptr The JSON pointer string (UTF-8, null-terminator is not required).
 @param len The length of `ptr` in bytes.
 @param err A pointer to store the error information, or NULL if not needed.
 @return The value referenced by the JSON pointer.
    NULL if `doc` or `ptr` is NULL, or the JSON pointer cannot be resolved.
 */
fred_api_inline fred_val *fred_doc_ptr_getx(const fred_doc *doc,
                                                  const char *ptr, size_t len,
                                                  fred_ptr_err *err);

/**
 Get value by a JSON Pointer.
 @param val The JSON value to be queried.
 @param ptr The JSON pointer string (UTF-8 with null-terminator).
 @return The value referenced by the JSON pointer.
    NULL if `val` or `ptr` is NULL, or the JSON pointer cannot be resolved.
 */
fred_api_inline fred_val *fred_ptr_get(const fred_val *val,
                                             const char *ptr);

/**
 Get value by a JSON Pointer.
 @param val The JSON value to be queried.
 @param ptr The JSON pointer string (UTF-8, null-terminator is not required).
 @param len The length of `ptr` in bytes.
 @return The value referenced by the JSON pointer.
    NULL if `val` or `ptr` is NULL, or the JSON pointer cannot be resolved.
 */
fred_api_inline fred_val *fred_ptr_getn(const fred_val *val,
                                              const char *ptr, size_t len);

/**
 Get value by a JSON Pointer.
 @param val The JSON value to be queried.
 @param ptr The JSON pointer string (UTF-8, null-terminator is not required).
 @param len The length of `ptr` in bytes.
 @param err A pointer to store the error information, or NULL if not needed.
 @return The value referenced by the JSON pointer.
    NULL if `val` or `ptr` is NULL, or the JSON pointer cannot be resolved.
 */
fred_api_inline fred_val *fred_ptr_getx(const fred_val *val,
                                              const char *ptr, size_t len,
                                              fred_ptr_err *err);

/**
 Get value by a JSON Pointer.
 @param doc The JSON document to be queried.
 @param ptr The JSON pointer string (UTF-8 with null-terminator).
 @return The value referenced by the JSON pointer.
    NULL if `doc` or `ptr` is NULL, or the JSON pointer cannot be resolved.
 */
fred_api_inline fred_mut_val *fred_mut_doc_ptr_get(
    const fred_mut_doc *doc, const char *ptr);

/**
 Get value by a JSON Pointer.
 @param doc The JSON document to be queried.
 @param ptr The JSON pointer string (UTF-8, null-terminator is not required).
 @param len The length of `ptr` in bytes.
 @return The value referenced by the JSON pointer.
    NULL if `doc` or `ptr` is NULL, or the JSON pointer cannot be resolved.
 */
fred_api_inline fred_mut_val *fred_mut_doc_ptr_getn(
    const fred_mut_doc *doc, const char *ptr, size_t len);

/**
 Get value by a JSON Pointer.
 @param doc The JSON document to be queried.
 @param ptr The JSON pointer string (UTF-8, null-terminator is not required).
 @param len The length of `ptr` in bytes.
 @param ctx A pointer to store the result context, or NULL if not needed.
 @param err A pointer to store the error information, or NULL if not needed.
 @return The value referenced by the JSON pointer.
    NULL if `doc` or `ptr` is NULL, or the JSON pointer cannot be resolved.
 */
fred_api_inline fred_mut_val *fred_mut_doc_ptr_getx(
    const fred_mut_doc *doc, const char *ptr, size_t len,
    fred_ptr_ctx *ctx, fred_ptr_err *err);

/**
 Get value by a JSON Pointer.
 @param val The JSON value to be queried.
 @param ptr The JSON pointer string (UTF-8 with null-terminator).
 @return The value referenced by the JSON pointer.
    NULL if `val` or `ptr` is NULL, or the JSON pointer cannot be resolved.
 */
fred_api_inline fred_mut_val *fred_mut_ptr_get(const fred_mut_val *val,
                                                     const char *ptr);

/**
 Get value by a JSON Pointer.
 @param val The JSON value to be queried.
 @param ptr The JSON pointer string (UTF-8, null-terminator is not required).
 @param len The length of `ptr` in bytes.
 @return The value referenced by the JSON pointer.
    NULL if `val` or `ptr` is NULL, or the JSON pointer cannot be resolved.
 */
fred_api_inline fred_mut_val *fred_mut_ptr_getn(const fred_mut_val *val,
                                                      const char *ptr,
                                                      size_t len);

/**
 Get value by a JSON Pointer.
 @param val The JSON value to be queried.
 @param ptr The JSON pointer string (UTF-8, null-terminator is not required).
 @param len The length of `ptr` in bytes.
 @param ctx A pointer to store the result context, or NULL if not needed.
 @param err A pointer to store the error information, or NULL if not needed.
 @return The value referenced by the JSON pointer.
    NULL if `val` or `ptr` is NULL, or the JSON pointer cannot be resolved.
 */
fred_api_inline fred_mut_val *fred_mut_ptr_getx(const fred_mut_val *val,
                                                      const char *ptr,
                                                      size_t len,
                                                      fred_ptr_ctx *ctx,
                                                      fred_ptr_err *err);

/**
 Add (insert) value by a JSON pointer.
 @param doc The target JSON document.
 @param ptr The JSON pointer string (UTF-8 with null-terminator).
 @param new_val The value to be added.
 @return true if JSON pointer is valid and new value is added, false otherwise.
 @note The parent nodes will be created if they do not exist.
 */
fred_api_inline bool fred_mut_doc_ptr_add(fred_mut_doc *doc,
                                              const char *ptr,
                                              fred_mut_val *new_val);

/**
 Add (insert) value by a JSON pointer.
 @param doc The target JSON document.
 @param ptr The JSON pointer string (UTF-8, null-terminator is not required).
 @param len The length of `ptr` in bytes.
 @param new_val The value to be added.
 @return true if JSON pointer is valid and new value is added, false otherwise.
 @note The parent nodes will be created if they do not exist.
 */
fred_api_inline bool fred_mut_doc_ptr_addn(fred_mut_doc *doc,
                                               const char *ptr, size_t len,
                                               fred_mut_val *new_val);

/**
 Add (insert) value by a JSON pointer.
 @param doc The target JSON document.
 @param ptr The JSON pointer string (UTF-8, null-terminator is not required).
 @param len The length of `ptr` in bytes.
 @param new_val The value to be added.
 @param create_parent Whether to create parent nodes if they do not exist.
 @param ctx A pointer to store the result context, or NULL if not needed.
 @param err A pointer to store the error information, or NULL if not needed.
 @return true if JSON pointer is valid and new value is added, false otherwise.
 */
fred_api_inline bool fred_mut_doc_ptr_addx(fred_mut_doc *doc,
                                               const char *ptr, size_t len,
                                               fred_mut_val *new_val,
                                               bool create_parent,
                                               fred_ptr_ctx *ctx,
                                               fred_ptr_err *err);

/**
 Add (insert) value by a JSON pointer.
 @param val The target JSON value.
 @param ptr The JSON pointer string (UTF-8 with null-terminator).
 @param doc Only used to create new values when needed.
 @param new_val The value to be added.
 @return true if JSON pointer is valid and new value is added, false otherwise.
 @note The parent nodes will be created if they do not exist.
 */
fred_api_inline bool fred_mut_ptr_add(fred_mut_val *val,
                                          const char *ptr,
                                          fred_mut_val *new_val,
                                          fred_mut_doc *doc);

/**
 Add (insert) value by a JSON pointer.
 @param val The target JSON value.
 @param ptr The JSON pointer string (UTF-8, null-terminator is not required).
 @param len The length of `ptr` in bytes.
 @param doc Only used to create new values when needed.
 @param new_val The value to be added.
 @return true if JSON pointer is valid and new value is added, false otherwise.
 @note The parent nodes will be created if they do not exist.
 */
fred_api_inline bool fred_mut_ptr_addn(fred_mut_val *val,
                                           const char *ptr, size_t len,
                                           fred_mut_val *new_val,
                                           fred_mut_doc *doc);

/**
 Add (insert) value by a JSON pointer.
 @param val The target JSON value.
 @param ptr The JSON pointer string (UTF-8, null-terminator is not required).
 @param len The length of `ptr` in bytes.
 @param doc Only used to create new values when needed.
 @param new_val The value to be added.
 @param create_parent Whether to create parent nodes if they do not exist.
 @param ctx A pointer to store the result context, or NULL if not needed.
 @param err A pointer to store the error information, or NULL if not needed.
 @return true if JSON pointer is valid and new value is added, false otherwise.
 */
fred_api_inline bool fred_mut_ptr_addx(fred_mut_val *val,
                                           const char *ptr, size_t len,
                                           fred_mut_val *new_val,
                                           fred_mut_doc *doc,
                                           bool create_parent,
                                           fred_ptr_ctx *ctx,
                                           fred_ptr_err *err);

/**
 Set value by a JSON pointer.
 @param doc The target JSON document.
 @param ptr The JSON pointer string (UTF-8 with null-terminator).
 @param new_val The value to be set, pass NULL to remove.
 @return true if JSON pointer is valid and new value is set, false otherwise.
 @note The parent nodes will be created if they do not exist.
    If the target value already exists, it will be replaced by the new value.
 */
fred_api_inline bool fred_mut_doc_ptr_set(fred_mut_doc *doc,
                                              const char *ptr,
                                              fred_mut_val *new_val);

/**
 Set value by a JSON pointer.
 @param doc The target JSON document.
 @param ptr The JSON pointer string (UTF-8, null-terminator is not required).
 @param len The length of `ptr` in bytes.
 @param new_val The value to be set, pass NULL to remove.
 @return true if JSON pointer is valid and new value is set, false otherwise.
 @note The parent nodes will be created if they do not exist.
    If the target value already exists, it will be replaced by the new value.
 */
fred_api_inline bool fred_mut_doc_ptr_setn(fred_mut_doc *doc,
                                               const char *ptr, size_t len,
                                               fred_mut_val *new_val);

/**
 Set value by a JSON pointer.
 @param doc The target JSON document.
 @param ptr The JSON pointer string (UTF-8, null-terminator is not required).
 @param len The length of `ptr` in bytes.
 @param new_val The value to be set, pass NULL to remove.
 @param create_parent Whether to create parent nodes if they do not exist.
 @param ctx A pointer to store the result context, or NULL if not needed.
 @param err A pointer to store the error information, or NULL if not needed.
 @return true if JSON pointer is valid and new value is set, false otherwise.
 @note If the target value already exists, it will be replaced by the new value.
 */
fred_api_inline bool fred_mut_doc_ptr_setx(fred_mut_doc *doc,
                                               const char *ptr, size_t len,
                                               fred_mut_val *new_val,
                                               bool create_parent,
                                               fred_ptr_ctx *ctx,
                                               fred_ptr_err *err);

/**
 Set value by a JSON pointer.
 @param val The target JSON value.
 @param ptr The JSON pointer string (UTF-8 with null-terminator).
 @param new_val The value to be set, pass NULL to remove.
 @param doc Only used to create new values when needed.
 @return true if JSON pointer is valid and new value is set, false otherwise.
 @note The parent nodes will be created if they do not exist.
    If the target value already exists, it will be replaced by the new value.
 */
fred_api_inline bool fred_mut_ptr_set(fred_mut_val *val,
                                          const char *ptr,
                                          fred_mut_val *new_val,
                                          fred_mut_doc *doc);

/**
 Set value by a JSON pointer.
 @param val The target JSON value.
 @param ptr The JSON pointer string (UTF-8, null-terminator is not required).
 @param len The length of `ptr` in bytes.
 @param new_val The value to be set, pass NULL to remove.
 @param doc Only used to create new values when needed.
 @return true if JSON pointer is valid and new value is set, false otherwise.
 @note The parent nodes will be created if they do not exist.
    If the target value already exists, it will be replaced by the new value.
 */
fred_api_inline bool fred_mut_ptr_setn(fred_mut_val *val,
                                           const char *ptr, size_t len,
                                           fred_mut_val *new_val,
                                           fred_mut_doc *doc);

/**
 Set value by a JSON pointer.
 @param val The target JSON value.
 @param ptr The JSON pointer string (UTF-8, null-terminator is not required).
 @param len The length of `ptr` in bytes.
 @param new_val The value to be set, pass NULL to remove.
 @param doc Only used to create new values when needed.
 @param create_parent Whether to create parent nodes if they do not exist.
 @param ctx A pointer to store the result context, or NULL if not needed.
 @param err A pointer to store the error information, or NULL if not needed.
 @return true if JSON pointer is valid and new value is set, false otherwise.
 @note If the target value already exists, it will be replaced by the new value.
 */
fred_api_inline bool fred_mut_ptr_setx(fred_mut_val *val,
                                           const char *ptr, size_t len,
                                           fred_mut_val *new_val,
                                           fred_mut_doc *doc,
                                           bool create_parent,
                                           fred_ptr_ctx *ctx,
                                           fred_ptr_err *err);

/**
 Replace value by a JSON pointer.
 @param doc The target JSON document.
 @param ptr The JSON pointer string (UTF-8 with null-terminator).
 @param new_val The new value to replace the old one.
 @return The old value that was replaced, or NULL if not found.
 */
fred_api_inline fred_mut_val *fred_mut_doc_ptr_replace(
    fred_mut_doc *doc, const char *ptr, fred_mut_val *new_val);

/**
 Replace value by a JSON pointer.
 @param doc The target JSON document.
 @param ptr The JSON pointer string (UTF-8, null-terminator is not required).
 @param len The length of `ptr` in bytes.
 @param new_val The new value to replace the old one.
 @return The old value that was replaced, or NULL if not found.
 */
fred_api_inline fred_mut_val *fred_mut_doc_ptr_replacen(
    fred_mut_doc *doc, const char *ptr, size_t len, fred_mut_val *new_val);

/**
 Replace value by a JSON pointer.
 @param doc The target JSON document.
 @param ptr The JSON pointer string (UTF-8, null-terminator is not required).
 @param len The length of `ptr` in bytes.
 @param new_val The new value to replace the old one.
 @param ctx A pointer to store the result context, or NULL if not needed.
 @param err A pointer to store the error information, or NULL if not needed.
 @return The old value that was replaced, or NULL if not found.
 */
fred_api_inline fred_mut_val *fred_mut_doc_ptr_replacex(
    fred_mut_doc *doc, const char *ptr, size_t len, fred_mut_val *new_val,
    fred_ptr_ctx *ctx, fred_ptr_err *err);

/**
 Replace value by a JSON pointer.
 @param val The target JSON value.
 @param ptr The JSON pointer string (UTF-8 with null-terminator).
 @param new_val The new value to replace the old one.
 @return The old value that was replaced, or NULL if not found.
 */
fred_api_inline fred_mut_val *fred_mut_ptr_replace(
    fred_mut_val *val, const char *ptr, fred_mut_val *new_val);

/**
 Replace value by a JSON pointer.
 @param val The target JSON value.
 @param ptr The JSON pointer string (UTF-8, null-terminator is not required).
 @param len The length of `ptr` in bytes.
 @param new_val The new value to replace the old one.
 @return The old value that was replaced, or NULL if not found.
 */
fred_api_inline fred_mut_val *fred_mut_ptr_replacen(
    fred_mut_val *val, const char *ptr, size_t len, fred_mut_val *new_val);

/**
 Replace value by a JSON pointer.
 @param val The target JSON value.
 @param ptr The JSON pointer string (UTF-8, null-terminator is not required).
 @param len The length of `ptr` in bytes.
 @param new_val The new value to replace the old one.
 @param ctx A pointer to store the result context, or NULL if not needed.
 @param err A pointer to store the error information, or NULL if not needed.
 @return The old value that was replaced, or NULL if not found.
 */
fred_api_inline fred_mut_val *fred_mut_ptr_replacex(
    fred_mut_val *val, const char *ptr, size_t len, fred_mut_val *new_val,
    fred_ptr_ctx *ctx, fred_ptr_err *err);

/**
 Remove value by a JSON pointer.
 @param doc The target JSON document.
 @param ptr The JSON pointer string (UTF-8 with null-terminator).
 @return The removed value, or NULL on error.
 */
fred_api_inline fred_mut_val *fred_mut_doc_ptr_remove(
    fred_mut_doc *doc, const char *ptr);

/**
 Remove value by a JSON pointer.
 @param doc The target JSON document.
 @param ptr The JSON pointer string (UTF-8, null-terminator is not required).
 @param len The length of `ptr` in bytes.
 @return The removed value, or NULL on error.
 */
fred_api_inline fred_mut_val *fred_mut_doc_ptr_removen(
    fred_mut_doc *doc, const char *ptr, size_t len);

/**
 Remove value by a JSON pointer.
 @param doc The target JSON document.
 @param ptr The JSON pointer string (UTF-8, null-terminator is not required).
 @param len The length of `ptr` in bytes.
 @param ctx A pointer to store the result context, or NULL if not needed.
 @param err A pointer to store the error information, or NULL if not needed.
 @return The removed value, or NULL on error.
 */
fred_api_inline fred_mut_val *fred_mut_doc_ptr_removex(
    fred_mut_doc *doc, const char *ptr, size_t len,
    fred_ptr_ctx *ctx, fred_ptr_err *err);

/**
 Remove value by a JSON pointer.
 @param val The target JSON value.
 @param ptr The JSON pointer string (UTF-8 with null-terminator).
 @return The removed value, or NULL on error.
 */
fred_api_inline fred_mut_val *fred_mut_ptr_remove(fred_mut_val *val,
                                                        const char *ptr);

/**
 Remove value by a JSON pointer.
 @param val The target JSON value.
 @param ptr The JSON pointer string (UTF-8, null-terminator is not required).
 @param len The length of `ptr` in bytes.
 @return The removed value, or NULL on error.
 */
fred_api_inline fred_mut_val *fred_mut_ptr_removen(fred_mut_val *val,
                                                         const char *ptr,
                                                         size_t len);

/**
 Remove value by a JSON pointer.
 @param val The target JSON value.
 @param ptr The JSON pointer string (UTF-8, null-terminator is not required).
 @param len The length of `ptr` in bytes.
 @param ctx A pointer to store the result context, or NULL if not needed.
 @param err A pointer to store the error information, or NULL if not needed.
 @return The removed value, or NULL on error.
 */
fred_api_inline fred_mut_val *fred_mut_ptr_removex(fred_mut_val *val,
                                                         const char *ptr,
                                                         size_t len,
                                                         fred_ptr_ctx *ctx,
                                                         fred_ptr_err *err);

/**
 Append value by JSON pointer context.
 @param ctx The context from the `fred_mut_ptr_xxx()` calls.
 @param key New key if `ctx->ctn` is object, or NULL if `ctx->ctn` is array.
 @param val New value to be added.
 @return true on success or false on fail.
 */
fred_api_inline bool fred_ptr_ctx_append(fred_ptr_ctx *ctx,
                                             fred_mut_val *key,
                                             fred_mut_val *val);

/**
 Replace value by JSON pointer context.
 @param ctx The context from the `fred_mut_ptr_xxx()` calls.
 @param val New value to be replaced.
 @return true on success or false on fail.
 @note On success, the old value will be returned via `ctx->old`.
 */
fred_api_inline bool fred_ptr_ctx_replace(fred_ptr_ctx *ctx,
                                              fred_mut_val *val);

/**
 Remove value by JSON pointer context.
 @param ctx The context from the `fred_mut_ptr_xxx()` calls.
 @return true on success or false on fail.
 @note On success, the old value will be returned via `ctx->old`.
 */
fred_api_inline bool fred_ptr_ctx_remove(fred_ptr_ctx *ctx);



/*==============================================================================
 * MARK: - JSON Patch API (RFC 6902)
 * https://tools.ietf.org/html/rfc6902
 *============================================================================*/

/** Result code for JSON patch. */
typedef uint32_t fred_patch_code;

/** Success, no error. */
static const fred_patch_code FRED_PATCH_SUCCESS = 0;

/** Invalid parameter, such as NULL input or non-array patch. */
static const fred_patch_code FRED_PATCH_ERROR_INVALID_PARAMETER = 1;

/** Memory allocation failed. */
static const fred_patch_code FRED_PATCH_ERROR_MEMORY_ALLOCATION = 2;

/** JSON patch operation is not object type. */
static const fred_patch_code FRED_PATCH_ERROR_INVALID_OPERATION = 3;

/** JSON patch operation is missing a required key. */
static const fred_patch_code FRED_PATCH_ERROR_MISSING_KEY = 4;

/** JSON patch operation member is invalid. */
static const fred_patch_code FRED_PATCH_ERROR_INVALID_MEMBER = 5;

/** JSON patch `test` operation failed (values not equal). */
static const fred_patch_code FRED_PATCH_ERROR_EQUAL = 6;

/** JSON patch operation failed on JSON pointer. */
static const fred_patch_code FRED_PATCH_ERROR_POINTER = 7;

/** Error information for JSON patch. */
typedef struct fred_patch_err {
    /** Error code, see `fred_patch_code` for all possible values. */
    fred_patch_code code;
    /** Index of the error operation (0 if no error). */
    size_t idx;
    /** Error message, constant, no need to free (NULL if no error). */
    const char *msg;
    /** JSON pointer error if `code == FRED_PATCH_ERROR_POINTER`. */
    fred_ptr_err ptr;
} fred_patch_err;

/**
 Creates and returns a patched JSON value (RFC 6902).
 The memory of the returned value is allocated by the `doc`.
 The `err` is used to receive error information, pass NULL if not needed.
 Returns NULL if the patch could not be applied.
 */
fred_api fred_mut_val *fred_patch(fred_mut_doc *doc,
                                        const fred_val *orig,
                                        const fred_val *patch,
                                        fred_patch_err *err);

/**
 Creates and returns a patched JSON value (RFC 6902).
 The memory of the returned value is allocated by the `doc`.
 The `err` is used to receive error information, pass NULL if not needed.
 Returns NULL if the patch could not be applied.
 */
fred_api fred_mut_val *fred_mut_patch(fred_mut_doc *doc,
                                            const fred_mut_val *orig,
                                            const fred_mut_val *patch,
                                            fred_patch_err *err);



/*==============================================================================
 * MARK: - JSON Merge-Patch API (RFC 7386)
 * https://tools.ietf.org/html/rfc7386
 *============================================================================*/

/**
 Creates and returns a merge-patched JSON value (RFC 7386).
 The memory of the returned value is allocated by the `doc`.
 Returns NULL if the patch could not be applied.

 @warning This function is recursive and may cause a stack overflow if the
    object level is too deep.
 */
fred_api fred_mut_val *fred_merge_patch(fred_mut_doc *doc,
                                              const fred_val *orig,
                                              const fred_val *patch);

/**
 Creates and returns a merge-patched JSON value (RFC 7386).
 The memory of the returned value is allocated by the `doc`.
 Returns NULL if the patch could not be applied.

 @warning This function is recursive and may cause a stack overflow if the
    object level is too deep.
 */
fred_api fred_mut_val *fred_mut_merge_patch(fred_mut_doc *doc,
                                                  const fred_mut_val *orig,
                                                  const fred_mut_val *patch);

#endif /* FRED_DISABLE_UTILS */



/*==============================================================================
 * MARK: - JSON Structure (Implementation)
 *============================================================================*/

/** Payload of a JSON value (8 bytes). */
typedef union fred_val_uni {
    uint64_t    u64;
    int64_t     i64;
    double      f64;
    const char *str;
    void       *ptr;
    size_t      ofs;
} fred_val_uni;

/**
 Immutable JSON value, 16 bytes.
 */
struct fred_val {
    uint64_t tag; /**< type, subtype and length */
    fred_val_uni uni; /**< payload */
};

struct fred_doc {
    /** Root value of the document (nonnull). */
    fred_val *root;
    /** Allocator used by document (nonnull). */
    fred_alc alc;
    /** The total number of bytes read when parsing JSON (nonzero). */
    size_t dat_read;
    /** The total number of values read when parsing JSON (nonzero). */
    size_t val_read;
    /** The string pool used by JSON values (nullable). */
    char *str_pool;
};



/*==============================================================================
 * MARK: - Unsafe JSON Value API (Implementation)
 *============================================================================*/

/*
 Whether the string does not need to be escaped for serialization.
 This function is used to optimize the writing speed of small constant strings.
 This function works only if the compiler can evaluate it at compile time.

 Clang supports it since v8.0,
    earlier versions do not support constant_p(strlen) and return false.
 GCC supports it since at least v4.4,
    earlier versions may compile it as run-time instructions.
 ICC supports it since at least v16,
    earlier versions are uncertain.

 @param str The C string.
 @param len The returned value from strlen(str).
 */
fred_api_inline bool unsafe_fred_is_str_noesc(const char *str, size_t len) {
#if FRED_HAS_CONSTANT_P && \
    (!FRED_IS_REAL_GCC || fred_gcc_available(4, 4, 0))
    if (fred_constant_p(len) && len <= 32) {
        /*
         Same as the following loop:

         for (size_t i = 0; i < len; i++) {
             char c = str[i];
             if (c < ' ' || c > '~' || c == '"' || c == '\\') return false;
         }

         GCC evaluates it at compile time only if the string length is within 17
         and -O3 (which turns on the -fpeel-loops flag) is used.
         So the loop is unrolled for GCC.
         */
#       define fred_repeat32_incr(x) \
            x(0)  x(1)  x(2)  x(3)  x(4)  x(5)  x(6)  x(7)  \
            x(8)  x(9)  x(10) x(11) x(12) x(13) x(14) x(15) \
            x(16) x(17) x(18) x(19) x(20) x(21) x(22) x(23) \
            x(24) x(25) x(26) x(27) x(28) x(29) x(30) x(31)
#       define fred_check_char_noesc(i) \
            if (i < len) { \
                char c = str[i]; \
                if (c < ' ' || c > '~' || c == '"' || c == '\\') return false; }
        fred_repeat32_incr(fred_check_char_noesc)
#       undef fred_repeat32_incr
#       undef fred_check_char_noesc
        return true;
    }
#else
    (void)str;
    (void)len;
#endif
    return false;
}

fred_api_inline double unsafe_fred_u64_to_f64(uint64_t num) {
#if FRED_U64_TO_F64_NO_IMPL
        uint64_t msb = ((uint64_t)1) << 63;
        if ((num & msb) == 0) {
            return (double)(int64_t)num;
        } else {
            return ((double)(int64_t)((num >> 1) | (num & 1))) * (double)2.0;
        }
#else
        return (double)num;
#endif
}

fred_api_inline fred_type unsafe_fred_get_type(const void *val) {
    uint8_t tag = (uint8_t)((const fred_val *)val)->tag;
    return (fred_type)(tag & FRED_TYPE_MASK);
}

fred_api_inline fred_subtype unsafe_fred_get_subtype(const void *val) {
    uint8_t tag = (uint8_t)((const fred_val *)val)->tag;
    return (fred_subtype)(tag & FRED_SUBTYPE_MASK);
}

fred_api_inline uint8_t unsafe_fred_get_tag(const void *val) {
    uint8_t tag = (uint8_t)((const fred_val *)val)->tag;
    return (uint8_t)(tag & FRED_TAG_MASK);
}

fred_api_inline bool unsafe_fred_is_raw(const void *val) {
    return unsafe_fred_get_type(val) == FRED_TYPE_RAW;
}

fred_api_inline bool unsafe_fred_is_null(const void *val) {
    return unsafe_fred_get_type(val) == FRED_TYPE_NULL;
}

fred_api_inline bool unsafe_fred_is_bool(const void *val) {
    return unsafe_fred_get_type(val) == FRED_TYPE_BOOL;
}

fred_api_inline bool unsafe_fred_is_num(const void *val) {
    return unsafe_fred_get_type(val) == FRED_TYPE_NUM;
}

fred_api_inline bool unsafe_fred_is_str(const void *val) {
    return unsafe_fred_get_type(val) == FRED_TYPE_STR;
}

fred_api_inline bool unsafe_fred_is_arr(const void *val) {
    return unsafe_fred_get_type(val) == FRED_TYPE_ARR;
}

fred_api_inline bool unsafe_fred_is_obj(const void *val) {
    return unsafe_fred_get_type(val) == FRED_TYPE_OBJ;
}

fred_api_inline bool unsafe_fred_is_ctn(const void *val) {
    const uint8_t mask = 0x26;
    const uint8_t patt = FRED_TYPE_ARR & FRED_TYPE_OBJ;
    return (unsafe_fred_get_tag(val) & mask) == patt;
}

/* An array, an object or a tag: a value that holds other values. */
fred_api_inline bool unsafe_fred_has_child(const void *val) {
    const uint8_t mask = FRED_TYPE_ARR & FRED_TYPE_OBJ;
    return (unsafe_fred_get_tag(val) & mask) == mask;
}

fred_api_inline bool unsafe_fred_is_bigint(const void *val) {
    const uint8_t patt = FRED_TYPE_NUM | FRED_SUBTYPE_BIGINT;
    return unsafe_fred_get_tag(val) == patt;
}

fred_api_inline bool unsafe_fred_is_temporal(const void *val) {
    return unsafe_fred_get_type(val) == FRED_TYPE_TEMPORAL;
}

fred_api_inline bool unsafe_fred_is_bytes(const void *val) {
    return unsafe_fred_get_type(val) == FRED_TYPE_BYTES;
}

fred_api_inline bool unsafe_fred_is_tag(const void *val) {
    return unsafe_fred_get_type(val) == FRED_TYPE_TAG;
}

fred_api_inline bool unsafe_fred_is_uint(const void *val) {
    const uint8_t patt = FRED_TYPE_NUM | FRED_SUBTYPE_UINT;
    return unsafe_fred_get_tag(val) == patt;
}

fred_api_inline bool unsafe_fred_is_sint(const void *val) {
    const uint8_t patt = FRED_TYPE_NUM | FRED_SUBTYPE_SINT;
    return unsafe_fred_get_tag(val) == patt;
}

fred_api_inline bool unsafe_fred_is_int(const void *val) {
    const uint8_t mask = FRED_TAG_MASK & (~FRED_SUBTYPE_SINT);
    const uint8_t patt = FRED_TYPE_NUM | FRED_SUBTYPE_UINT;
    return (unsafe_fred_get_tag(val) & mask) == patt;
}

fred_api_inline bool unsafe_fred_is_real(const void *val) {
    const uint8_t patt = FRED_TYPE_NUM | FRED_SUBTYPE_REAL;
    return unsafe_fred_get_tag(val) == patt;
}

fred_api_inline bool unsafe_fred_is_true(const void *val) {
    const uint8_t patt = FRED_TYPE_BOOL | FRED_SUBTYPE_TRUE;
    return unsafe_fred_get_tag(val) == patt;
}

fred_api_inline bool unsafe_fred_is_false(const void *val) {
    const uint8_t patt = FRED_TYPE_BOOL | FRED_SUBTYPE_FALSE;
    return unsafe_fred_get_tag(val) == patt;
}

fred_api_inline bool unsafe_fred_arr_is_flat(const fred_val *val) {
    size_t ofs = val->uni.ofs;
    size_t len = (size_t)(val->tag >> FRED_TAG_BIT);
    return len * sizeof(fred_val) + sizeof(fred_val) == ofs;
}

fred_api_inline const char *unsafe_fred_get_raw(const void *val) {
    return ((const fred_val *)val)->uni.str;
}

fred_api_inline bool unsafe_fred_get_bool(const void *val) {
    uint8_t tag = unsafe_fred_get_tag(val);
    return (bool)((tag & FRED_SUBTYPE_MASK) >> FRED_TYPE_BIT);
}

fred_api_inline uint64_t unsafe_fred_get_uint(const void *val) {
    return ((const fred_val *)val)->uni.u64;
}

fred_api_inline int64_t unsafe_fred_get_sint(const void *val) {
    return ((const fred_val *)val)->uni.i64;
}

fred_api_inline int unsafe_fred_get_int(const void *val) {
    return (int)((const fred_val *)val)->uni.i64;
}

fred_api_inline double unsafe_fred_get_real(const void *val) {
    return ((const fred_val *)val)->uni.f64;
}

/* Round a BIGINT to double, infinity if it is too large. */
fred_api double unsafe_fred_bigint_to_f64(const fred_val *val);

fred_api_inline double unsafe_fred_get_num(const void *val) {
    uint8_t tag = unsafe_fred_get_tag(val);
    if (tag == (FRED_TYPE_NUM | FRED_SUBTYPE_REAL)) {
        return ((const fred_val *)val)->uni.f64;
    } else if (tag == (FRED_TYPE_NUM | FRED_SUBTYPE_SINT)) {
        return (double)((const fred_val *)val)->uni.i64;
    } else if (tag == (FRED_TYPE_NUM | FRED_SUBTYPE_UINT)) {
        return unsafe_fred_u64_to_f64(((const fred_val *)val)->uni.u64);
    } else if (tag == (FRED_TYPE_NUM | FRED_SUBTYPE_BIGINT)) {
        return unsafe_fred_bigint_to_f64((const fred_val *)val);
    }
    return 0.0;
}

fred_api_inline const char *unsafe_fred_get_str(const void *val) {
    return ((const fred_val *)val)->uni.str;
}

fred_api_inline size_t unsafe_fred_get_len(const void *val) {
    return (size_t)(((const fred_val *)val)->tag >> FRED_TAG_BIT);
}

fred_api_inline fred_val *unsafe_fred_get_first(const fred_val *ctn) {
    return fred_constcast(fred_val *)ctn + 1;
}

fred_api_inline fred_val *unsafe_fred_get_next(const fred_val *val) {
    bool is_ctn = unsafe_fred_has_child(val);
    size_t ctn_ofs = val->uni.ofs;
    size_t ofs = (is_ctn ? ctn_ofs : sizeof(fred_val));
    uint8_t *ptr = fred_constcast(uint8_t *)val;
    return (fred_val *)(void *)(ptr + ofs);
}

fred_api_inline bool unsafe_fred_equals_strn(const void *val,
                                                 const char *str, size_t len) {
    return unsafe_fred_get_len(val) == len &&
           memcmp(((const fred_val *)val)->uni.str, str, len) == 0;
}

fred_api_inline bool unsafe_fred_equals_str(const void *val,
                                                const char *str) {
    return unsafe_fred_equals_strn(val, str, strlen(str));
}

fred_api_inline void unsafe_fred_set_type(void *val, fred_type type,
                                              fred_subtype subtype) {
    uint8_t tag = (type | subtype);
    uint64_t new_tag = ((fred_val *)val)->tag;
    new_tag = (new_tag & (~(uint64_t)FRED_TAG_MASK)) | (uint64_t)tag;
    ((fred_val *)val)->tag = new_tag;
}

fred_api_inline void unsafe_fred_set_len(void *val, size_t len) {
    uint64_t tag = ((fred_val *)val)->tag & FRED_TAG_MASK;
    tag |= (uint64_t)len << FRED_TAG_BIT;
    ((fred_val *)val)->tag = tag;
}

fred_api_inline void unsafe_fred_set_tag(void *val, fred_type type,
                                             fred_subtype subtype,
                                             size_t len) {
    uint64_t tag = (uint64_t)len << FRED_TAG_BIT;
    tag |= (type | subtype);
    ((fred_val *)val)->tag = tag;
}

fred_api_inline void unsafe_fred_inc_len(void *val) {
    uint64_t tag = ((fred_val *)val)->tag;
    tag += (uint64_t)(1 << FRED_TAG_BIT);
    ((fred_val *)val)->tag = tag;
}

fred_api_inline void unsafe_fred_set_raw(void *val, const char *raw,
                                             size_t len) {
    unsafe_fred_set_tag(val, FRED_TYPE_RAW, FRED_SUBTYPE_NONE, len);
    ((fred_val *)val)->uni.str = raw;
}

fred_api_inline void unsafe_fred_set_null(void *val) {
    unsafe_fred_set_tag(val, FRED_TYPE_NULL, FRED_SUBTYPE_NONE, 0);
}

fred_api_inline void unsafe_fred_set_bool(void *val, bool num) {
    fred_subtype subtype = num ? FRED_SUBTYPE_TRUE : FRED_SUBTYPE_FALSE;
    unsafe_fred_set_tag(val, FRED_TYPE_BOOL, subtype, 0);
}

fred_api_inline void unsafe_fred_set_uint(void *val, uint64_t num) {
    unsafe_fred_set_tag(val, FRED_TYPE_NUM, FRED_SUBTYPE_UINT, 0);
    ((fred_val *)val)->uni.u64 = num;
}

fred_api_inline void unsafe_fred_set_sint(void *val, int64_t num) {
    unsafe_fred_set_tag(val, FRED_TYPE_NUM, FRED_SUBTYPE_SINT, 0);
    ((fred_val *)val)->uni.i64 = num;
}

fred_api_inline void unsafe_fred_set_fp_to_fixed(void *val, int prec) {
    ((fred_val *)val)->tag &= ~((uint64_t)FRED_WRITE_FP_TO_FIXED(15) << 32);
    ((fred_val *)val)->tag |= (uint64_t)FRED_WRITE_FP_TO_FIXED(prec) << 32;
}

fred_api_inline void unsafe_fred_set_fp_to_float(void *val, bool flt) {
    uint64_t flag = (uint64_t)FRED_WRITE_FP_TO_FLOAT << 32;
    if (flt) ((fred_val *)val)->tag |= flag;
    else ((fred_val *)val)->tag &= ~flag;
}

fred_api_inline void unsafe_fred_set_float(void *val, float num) {
    unsafe_fred_set_tag(val, FRED_TYPE_NUM, FRED_SUBTYPE_REAL, 0);
    ((fred_val *)val)->tag |= (uint64_t)FRED_WRITE_FP_TO_FLOAT << 32;
    ((fred_val *)val)->uni.f64 = (double)num;
}

fred_api_inline void unsafe_fred_set_double(void *val, double num) {
    unsafe_fred_set_tag(val, FRED_TYPE_NUM, FRED_SUBTYPE_REAL, 0);
    ((fred_val *)val)->uni.f64 = num;
}

fred_api_inline void unsafe_fred_set_real(void *val, double num) {
    unsafe_fred_set_tag(val, FRED_TYPE_NUM, FRED_SUBTYPE_REAL, 0);
    ((fred_val *)val)->uni.f64 = num;
}

fred_api_inline void unsafe_fred_set_str_noesc(void *val, bool noesc) {
    ((fred_val *)val)->tag &= ~(uint64_t)FRED_SUBTYPE_MASK;
    if (noesc) ((fred_val *)val)->tag |= (uint64_t)FRED_SUBTYPE_NOESC;
}

fred_api_inline void unsafe_fred_set_strn(void *val, const char *str,
                                              size_t len) {
    unsafe_fred_set_tag(val, FRED_TYPE_STR, FRED_SUBTYPE_NONE, len);
    ((fred_val *)val)->uni.str = str;
}

fred_api_inline void unsafe_fred_set_str(void *val, const char *str) {
    size_t len = strlen(str);
    bool noesc = unsafe_fred_is_str_noesc(str, len);
    fred_subtype subtype = noesc ? FRED_SUBTYPE_NOESC : FRED_SUBTYPE_NONE;
    unsafe_fred_set_tag(val, FRED_TYPE_STR, subtype, len);
    ((fred_val *)val)->uni.str = str;
}

fred_api_inline void unsafe_fred_set_arr(void *val, size_t size) {
    unsafe_fred_set_tag(val, FRED_TYPE_ARR, FRED_SUBTYPE_NONE, size);
}

fred_api_inline void unsafe_fred_set_obj(void *val, size_t size) {
    unsafe_fred_set_tag(val, FRED_TYPE_OBJ, FRED_SUBTYPE_NONE, size);
}



/*==============================================================================
 * MARK: - JSON Document API (Implementation)
 *============================================================================*/

fred_api_inline fred_val *fred_doc_get_root(const fred_doc *doc) {
    return doc ? doc->root : NULL;
}

fred_api_inline size_t fred_doc_get_read_size(const fred_doc *doc) {
    return doc ? doc->dat_read : 0;
}

fred_api_inline size_t fred_doc_get_val_count(const fred_doc *doc) {
    return doc ? doc->val_read : 0;
}

fred_api_inline void fred_doc_free(fred_doc *doc) {
    if (doc) {
        fred_alc alc = doc->alc;
        memset(&doc->alc, 0, sizeof(alc));
        if (doc->str_pool) alc.free(alc.ctx, doc->str_pool);
        alc.free(alc.ctx, doc);
    }
}



/*==============================================================================
 * MARK: - JSON Value Type API (Implementation)
 *============================================================================*/

fred_api_inline bool fred_is_raw(const fred_val *val) {
    return val ? unsafe_fred_is_raw(val) : false;
}

fred_api_inline bool fred_is_null(const fred_val *val) {
    return val ? unsafe_fred_is_null(val) : false;
}

fred_api_inline bool fred_is_true(const fred_val *val) {
    return val ? unsafe_fred_is_true(val) : false;
}

fred_api_inline bool fred_is_false(const fred_val *val) {
    return val ? unsafe_fred_is_false(val) : false;
}

fred_api_inline bool fred_is_bool(const fred_val *val) {
    return val ? unsafe_fred_is_bool(val) : false;
}

fred_api_inline bool fred_is_uint(const fred_val *val) {
    return val ? unsafe_fred_is_uint(val) : false;
}

fred_api_inline bool fred_is_sint(const fred_val *val) {
    return val ? unsafe_fred_is_sint(val) : false;
}

fred_api_inline bool fred_is_int(const fred_val *val) {
    return val ? unsafe_fred_is_int(val) : false;
}

fred_api_inline bool fred_is_real(const fred_val *val) {
    return val ? unsafe_fred_is_real(val) : false;
}

fred_api_inline bool fred_is_num(const fred_val *val) {
    return val ? unsafe_fred_is_num(val) : false;
}

fred_api_inline bool fred_is_str(const fred_val *val) {
    return val ? unsafe_fred_is_str(val) : false;
}

fred_api_inline bool fred_is_arr(const fred_val *val) {
    return val ? unsafe_fred_is_arr(val) : false;
}

fred_api_inline bool fred_is_obj(const fred_val *val) {
    return val ? unsafe_fred_is_obj(val) : false;
}

fred_api_inline bool fred_is_ctn(const fred_val *val) {
    return val ? unsafe_fred_is_ctn(val) : false;
}



/*==============================================================================
 * MARK: - JSON Value Content API (Implementation)
 *============================================================================*/

fred_api_inline fred_type fred_get_type(const fred_val *val) {
    return val ? unsafe_fred_get_type(val) : FRED_TYPE_NONE;
}

fred_api_inline fred_subtype fred_get_subtype(const fred_val *val) {
    return val ? unsafe_fred_get_subtype(val) : FRED_SUBTYPE_NONE;
}

fred_api_inline uint8_t fred_get_tag(const fred_val *val) {
    return val ? unsafe_fred_get_tag(val) : 0;
}

fred_api_inline const char *fred_get_type_desc(const fred_val *val) {
    switch (fred_get_tag(val)) {
        case FRED_TYPE_RAW  | FRED_SUBTYPE_NONE:  return "raw";
        case FRED_TYPE_NULL | FRED_SUBTYPE_NONE:  return "null";
        case FRED_TYPE_STR  | FRED_SUBTYPE_NONE:  return "string";
        case FRED_TYPE_STR  | FRED_SUBTYPE_NOESC: return "string";
        case FRED_TYPE_ARR  | FRED_SUBTYPE_NONE:  return "array";
        case FRED_TYPE_OBJ  | FRED_SUBTYPE_NONE:  return "object";
        case FRED_TYPE_BOOL | FRED_SUBTYPE_TRUE:  return "true";
        case FRED_TYPE_BOOL | FRED_SUBTYPE_FALSE: return "false";
        case FRED_TYPE_NUM  | FRED_SUBTYPE_UINT:  return "uint";
        case FRED_TYPE_NUM  | FRED_SUBTYPE_SINT:  return "sint";
        case FRED_TYPE_NUM  | FRED_SUBTYPE_REAL:  return "real";
        case FRED_TYPE_NUM  | FRED_SUBTYPE_BIGINT: return "bigint";
        case FRED_TYPE_TEMPORAL | FRED_SUBTYPE_DATE: return "date";
        case FRED_TYPE_TEMPORAL | FRED_SUBTYPE_TIME: return "time";
        case FRED_TYPE_TEMPORAL | FRED_SUBTYPE_LOCAL: return "datetime";
        case FRED_TYPE_TEMPORAL | FRED_SUBTYPE_OFFSET: return "datetime";
        case FRED_TYPE_BYTES | FRED_SUBTYPE_NONE: return "bytes";
        case FRED_TYPE_TAG  | FRED_SUBTYPE_NONE:  return "tag";
        default:                                      return "unknown";
    }
}

fred_api_inline const char *fred_get_raw(const fred_val *val) {
    return fred_is_raw(val) ? unsafe_fred_get_raw(val) : NULL;
}

fred_api_inline bool fred_get_bool(const fred_val *val) {
    return fred_is_bool(val) ? unsafe_fred_get_bool(val) : false;
}

fred_api_inline uint64_t fred_get_uint(const fred_val *val) {
    return fred_is_int(val) ? unsafe_fred_get_uint(val) : 0;
}

fred_api_inline int64_t fred_get_sint(const fred_val *val) {
    return fred_is_int(val) ? unsafe_fred_get_sint(val) : 0;
}

fred_api_inline int fred_get_int(const fred_val *val) {
    return fred_is_int(val) ? unsafe_fred_get_int(val) : 0;
}

fred_api_inline double fred_get_real(const fred_val *val) {
    return fred_is_real(val) ? unsafe_fred_get_real(val) : 0.0;
}

fred_api_inline double fred_get_num(const fred_val *val) {
    return val ? unsafe_fred_get_num(val) : 0.0;
}

fred_api_inline const char *fred_get_str(const fred_val *val) {
    return fred_is_str(val) ? unsafe_fred_get_str(val) : NULL;
}

fred_api_inline size_t fred_get_len(const fred_val *val) {
    return val ? unsafe_fred_get_len(val) : 0;
}

fred_api_inline bool fred_equals_str(const fred_val *val,
                                         const char *str) {
    if (fred_likely(val && str)) {
        return unsafe_fred_is_str(val) &&
               unsafe_fred_equals_str(val, str);
    }
    return false;
}

fred_api_inline bool fred_equals_strn(const fred_val *val,
                                          const char *str, size_t len) {
    if (fred_likely(val && str)) {
        return unsafe_fred_is_str(val) &&
               unsafe_fred_equals_strn(val, str, len);
    }
    return false;
}

fred_api bool unsafe_fred_equals(const fred_val *lhs,
                                     const fred_val *rhs);

fred_api_inline bool fred_equals(const fred_val *lhs,
                                     const fred_val *rhs) {
    if (fred_unlikely(!lhs || !rhs)) return false;
    return unsafe_fred_equals(lhs, rhs);
}

fred_api_inline bool fred_set_raw(fred_val *val,
                                      const char *raw, size_t len) {
    if (fred_unlikely(!val || unsafe_fred_has_child(val))) return false;
    if (fred_unlikely(!raw)) return false;
    unsafe_fred_set_raw(val, raw, len);
    return true;
}

fred_api_inline bool fred_set_null(fred_val *val) {
    if (fred_unlikely(!val || unsafe_fred_has_child(val))) return false;
    unsafe_fred_set_null(val);
    return true;
}

fred_api_inline bool fred_set_bool(fred_val *val, bool num) {
    if (fred_unlikely(!val || unsafe_fred_has_child(val))) return false;
    unsafe_fred_set_bool(val, num);
    return true;
}

fred_api_inline bool fred_set_uint(fred_val *val, uint64_t num) {
    if (fred_unlikely(!val || unsafe_fred_has_child(val))) return false;
    unsafe_fred_set_uint(val, num);
    return true;
}

fred_api_inline bool fred_set_sint(fred_val *val, int64_t num) {
    if (fred_unlikely(!val || unsafe_fred_has_child(val))) return false;
    unsafe_fred_set_sint(val, num);
    return true;
}

fred_api_inline bool fred_set_int(fred_val *val, int64_t num) {
    if (fred_unlikely(!val || unsafe_fred_has_child(val))) return false;
    unsafe_fred_set_sint(val, num);
    return true;
}

fred_api_inline bool fred_set_float(fred_val *val, float num) {
    if (fred_unlikely(!val || unsafe_fred_has_child(val))) return false;
    unsafe_fred_set_float(val, num);
    return true;
}

fred_api_inline bool fred_set_double(fred_val *val, double num) {
    if (fred_unlikely(!val || unsafe_fred_has_child(val))) return false;
    unsafe_fred_set_double(val, num);
    return true;
}

fred_api_inline bool fred_set_real(fred_val *val, double num) {
    if (fred_unlikely(!val || unsafe_fred_has_child(val))) return false;
    unsafe_fred_set_real(val, num);
    return true;
}

fred_api_inline bool fred_set_fp_to_fixed(fred_val *val, int prec) {
    if (fred_unlikely(!fred_is_real(val))) return false;
    unsafe_fred_set_fp_to_fixed(val, prec);
    return true;
}

fred_api_inline bool fred_set_fp_to_float(fred_val *val, bool flt) {
    if (fred_unlikely(!fred_is_real(val))) return false;
    unsafe_fred_set_fp_to_float(val, flt);
    return true;
}

fred_api_inline bool fred_set_str(fred_val *val, const char *str) {
    if (fred_unlikely(!val || unsafe_fred_has_child(val))) return false;
    if (fred_unlikely(!str)) return false;
    unsafe_fred_set_str(val, str);
    return true;
}

fred_api_inline bool fred_set_strn(fred_val *val,
                                       const char *str, size_t len) {
    if (fred_unlikely(!val || unsafe_fred_has_child(val))) return false;
    if (fred_unlikely(!str)) return false;
    unsafe_fred_set_strn(val, str, len);
    return true;
}

fred_api_inline bool fred_set_str_noesc(fred_val *val, bool noesc) {
    if (fred_unlikely(!fred_is_str(val))) return false;
    unsafe_fred_set_str_noesc(val, noesc);
    return true;
}



/*==============================================================================
 * MARK: - JSON Array API (Implementation)
 *============================================================================*/

fred_api_inline size_t fred_arr_size(const fred_val *arr) {
    return fred_is_arr(arr) ? unsafe_fred_get_len(arr) : 0;
}

fred_api_inline fred_val *fred_arr_get(const fred_val *arr,
                                             size_t idx) {
    if (fred_likely(fred_is_arr(arr))) {
        if (fred_likely(unsafe_fred_get_len(arr) > idx)) {
            fred_val *val = unsafe_fred_get_first(arr);
            if (unsafe_fred_arr_is_flat(arr)) {
                return val + idx;
            } else {
                while (idx-- > 0) val = unsafe_fred_get_next(val);
                return val;
            }
        }
    }
    return NULL;
}

fred_api_inline fred_val *fred_arr_get_first(const fred_val *arr) {
    if (fred_likely(fred_is_arr(arr))) {
        if (fred_likely(unsafe_fred_get_len(arr) > 0)) {
            return unsafe_fred_get_first(arr);
        }
    }
    return NULL;
}

fred_api_inline fred_val *fred_arr_get_last(const fred_val *arr) {
    if (fred_likely(fred_is_arr(arr))) {
        size_t len = unsafe_fred_get_len(arr);
        if (fred_likely(len > 0)) {
            fred_val *val = unsafe_fred_get_first(arr);
            if (unsafe_fred_arr_is_flat(arr)) {
                return val + (len - 1);
            } else {
                while (len-- > 1) val = unsafe_fred_get_next(val);
                return val;
            }
        }
    }
    return NULL;
}



/*==============================================================================
 * MARK: - JSON Array Iterator API (Implementation)
 *============================================================================*/

fred_api_inline bool fred_arr_iter_init(const fred_val *arr,
                                            fred_arr_iter *iter) {
    if (fred_likely(fred_is_arr(arr) && iter)) {
        iter->idx = 0;
        iter->max = unsafe_fred_get_len(arr);
        iter->cur = unsafe_fred_get_first(arr);
        return true;
    }
    if (iter) memset(iter, 0, sizeof(fred_arr_iter));
    return false;
}

fred_api_inline fred_arr_iter fred_arr_iter_with(const fred_val *arr) {
    fred_arr_iter iter;
    fred_arr_iter_init(arr, &iter);
    return iter;
}

fred_api_inline bool fred_arr_iter_has_next(fred_arr_iter *iter) {
    return iter ? iter->idx < iter->max : false;
}

fred_api_inline fred_val *fred_arr_iter_next(fred_arr_iter *iter) {
    fred_val *val;
    if (iter && iter->idx < iter->max) {
        val = iter->cur;
        iter->cur = unsafe_fred_get_next(val);
        iter->idx++;
        return val;
    }
    return NULL;
}



/*==============================================================================
 * MARK: - JSON Object API (Implementation)
 *============================================================================*/

fred_api_inline size_t fred_obj_size(const fred_val *obj) {
    return fred_is_obj(obj) ? unsafe_fred_get_len(obj) : 0;
}

fred_api_inline fred_val *fred_obj_get(const fred_val *obj,
                                             const char *key) {
    return fred_obj_getn(obj, key, key ? strlen(key) : 0);
}

fred_api_inline fred_val *fred_obj_getn(const fred_val *obj,
                                              const char *_key,
                                              size_t key_len) {
    if (fred_likely(fred_is_obj(obj) && _key)) {
        size_t len = unsafe_fred_get_len(obj);
        fred_val *key = unsafe_fred_get_first(obj);
        fred_val *val = NULL; /* the last member with a key wins */
        while (len-- > 0) {
            if (unsafe_fred_equals_strn(key, _key, key_len)) val = key + 1;
            key = unsafe_fred_get_next(key + 1);
        }
        return val;
    }
    return NULL;
}



/*==============================================================================
 * MARK: - JSON Object Iterator API (Implementation)
 *============================================================================*/

fred_api_inline bool fred_obj_iter_init(const fred_val *obj,
                                            fred_obj_iter *iter) {
    if (fred_likely(fred_is_obj(obj) && iter)) {
        iter->idx = 0;
        iter->max = unsafe_fred_get_len(obj);
        iter->cur = unsafe_fred_get_first(obj);
        iter->obj = fred_constcast(fred_val *)obj;
        return true;
    }
    if (iter) memset(iter, 0, sizeof(fred_obj_iter));
    return false;
}

fred_api_inline fred_obj_iter fred_obj_iter_with(const fred_val *obj) {
    fred_obj_iter iter;
    fred_obj_iter_init(obj, &iter);
    return iter;
}

fred_api_inline bool fred_obj_iter_has_next(fred_obj_iter *iter) {
    return iter ? iter->idx < iter->max : false;
}

fred_api_inline fred_val *fred_obj_iter_next(fred_obj_iter *iter) {
    if (iter && iter->idx < iter->max) {
        fred_val *key = iter->cur;
        iter->idx++;
        iter->cur = unsafe_fred_get_next(key + 1);
        return key;
    }
    return NULL;
}

fred_api_inline fred_val *fred_obj_iter_get_val(fred_val *key) {
    return key ? key + 1 : NULL;
}

fred_api_inline fred_val *fred_obj_iter_get(fred_obj_iter *iter,
                                                  const char *key) {
    return fred_obj_iter_getn(iter, key, key ? strlen(key) : 0);
}

fred_api_inline fred_val *fred_obj_iter_getn(fred_obj_iter *iter,
                                                   const char *key,
                                                   size_t key_len) {
    if (iter && key) {
        size_t idx = iter->idx;
        size_t max = iter->max;
        fred_val *cur = iter->cur;
        if (fred_unlikely(idx == max)) {
            idx = 0;
            cur = unsafe_fred_get_first(iter->obj);
        }
        while (idx++ < max) {
            fred_val *next = unsafe_fred_get_next(cur + 1);
            if (unsafe_fred_equals_strn(cur, key, key_len)) {
                iter->idx = idx;
                iter->cur = next;
                return cur + 1;
            }
            cur = next;
            if (idx == iter->max && iter->idx < iter->max) {
                idx = 0;
                max = iter->idx;
                cur = unsafe_fred_get_first(iter->obj);
            }
        }
    }
    return NULL;
}



/*==============================================================================
 * MARK: - Mutable JSON Structure (Implementation)
 *============================================================================*/

/**
 Mutable JSON value, 24 bytes.
 The 'tag' and 'uni' fields are the same as immutable value.
 The 'next' field links all elements inside the container to be a cycle.
 */
struct fred_mut_val {
    uint64_t tag; /**< type, subtype and length */
    fred_val_uni uni; /**< payload */
    fred_mut_val *next; /**< the next value in circular linked list */
};

/**
 A memory chunk in string memory pool.
 */
typedef struct fred_str_chunk {
    struct fred_str_chunk *next; /* next chunk linked list */
    size_t chunk_size; /* chunk size in bytes */
    /* char str[]; flexible array member */
} fred_str_chunk;

/**
 A memory pool to hold all strings in a mutable document.
 */
typedef struct fred_str_pool {
    char *cur; /* cursor inside current chunk */
    char *end; /* the end of current chunk */
    size_t chunk_size; /* chunk size in bytes while creating new chunk */
    size_t chunk_size_max; /* maximum chunk size in bytes */
    fred_str_chunk *chunks; /* a linked list of chunks, nullable */
} fred_str_pool;

/**
 A memory chunk in value memory pool.
 `sizeof(fred_val_chunk)` should not be larger than `sizeof(fred_mut_val)`.
 */
typedef struct fred_val_chunk {
    struct fred_val_chunk *next; /* next chunk linked list */
    size_t chunk_size; /* chunk size in bytes */
    /* char pad[sizeof(fred_mut_val) - sizeof(fred_val_chunk)]; padding */
    /* fred_mut_val vals[]; flexible array member */
} fred_val_chunk;

/**
 A memory pool to hold all values in a mutable document.
 */
typedef struct fred_val_pool {
    fred_mut_val *cur; /* cursor inside current chunk */
    fred_mut_val *end; /* the end of current chunk */
    size_t chunk_size; /* chunk size in bytes while creating new chunk */
    size_t chunk_size_max; /* maximum chunk size in bytes */
    fred_val_chunk *chunks; /* a linked list of chunks, nullable */
} fred_val_pool;

struct fred_mut_doc {
    fred_mut_val *root; /**< root value of the JSON document, nullable */
    fred_alc alc; /**< a valid allocator, nonnull */
    fred_str_pool str_pool; /**< string memory pool */
    fred_val_pool val_pool; /**< value memory pool */
};

/* Ensures the capacity to at least equal to the specified byte length. */
fred_api bool unsafe_fred_str_pool_grow(fred_str_pool *pool,
                                            const fred_alc *alc,
                                            size_t len);

/* Ensures the capacity to at least equal to the specified value count. */
fred_api bool unsafe_fred_val_pool_grow(fred_val_pool *pool,
                                            const fred_alc *alc,
                                            size_t count);

/* Allocate memory for string. */
fred_api_inline char *unsafe_fred_mut_str_alc(fred_mut_doc *doc,
                                                  size_t len) {
    char *mem;
    const fred_alc *alc = &doc->alc;
    fred_str_pool *pool = &doc->str_pool;
    /* `len + 1` is used below to reserve space for a null terminator;
       reject the value that would wrap it to 0 and produce an under-sized
       allocation with an out-of-bounds memcpy at the call sites. */
    if (fred_unlikely(len == (size_t)-1)) return NULL;
    if (fred_unlikely((size_t)(pool->end - pool->cur) <= len)) {
        if (fred_unlikely(!unsafe_fred_str_pool_grow(pool, alc, len + 1))) {
            return NULL;
        }
    }
    mem = pool->cur;
    pool->cur = mem + len + 1;
    return mem;
}

fred_api_inline char *unsafe_fred_mut_strncpy(fred_mut_doc *doc,
                                                  const char *str, size_t len) {
    char *mem = unsafe_fred_mut_str_alc(doc, len);
    if (fred_unlikely(!mem)) return NULL;
    memcpy((void *)mem, (const void *)str, len);
    mem[len] = '\0';
    return mem;
}

fred_api_inline fred_mut_val *unsafe_fred_mut_val(fred_mut_doc *doc,
                                                        size_t count) {
    fred_mut_val *val;
    fred_alc *alc = &doc->alc;
    fred_val_pool *pool = &doc->val_pool;
    if (fred_unlikely((size_t)(pool->end - pool->cur) < count)) {
        if (fred_unlikely(!unsafe_fred_val_pool_grow(pool, alc, count))) {
            return NULL;
        }
    }
    val = pool->cur;
    pool->cur += count;
    return val;
}



/*==============================================================================
 * MARK: - Mutable JSON Document API (Implementation)
 *============================================================================*/

fred_api_inline fred_mut_val *fred_mut_doc_get_root(fred_mut_doc *doc) {
    return doc ? doc->root : NULL;
}

fred_api_inline void fred_mut_doc_set_root(fred_mut_doc *doc,
                                               fred_mut_val *root) {
    if (doc) doc->root = root;
}



/*==============================================================================
 * MARK: - Mutable JSON Value Type API (Implementation)
 *============================================================================*/

fred_api_inline bool fred_mut_is_raw(const fred_mut_val *val) {
    return val ? unsafe_fred_is_raw(val) : false;
}

fred_api_inline bool fred_mut_is_null(const fred_mut_val *val) {
    return val ? unsafe_fred_is_null(val) : false;
}

fred_api_inline bool fred_mut_is_true(const fred_mut_val *val) {
    return val ? unsafe_fred_is_true(val) : false;
}

fred_api_inline bool fred_mut_is_false(const fred_mut_val *val) {
    return val ? unsafe_fred_is_false(val) : false;
}

fred_api_inline bool fred_mut_is_bool(const fred_mut_val *val) {
    return val ? unsafe_fred_is_bool(val) : false;
}

fred_api_inline bool fred_mut_is_uint(const fred_mut_val *val) {
    return val ? unsafe_fred_is_uint(val) : false;
}

fred_api_inline bool fred_mut_is_sint(const fred_mut_val *val) {
    return val ? unsafe_fred_is_sint(val) : false;
}

fred_api_inline bool fred_mut_is_int(const fred_mut_val *val) {
    return val ? unsafe_fred_is_int(val) : false;
}

fred_api_inline bool fred_mut_is_real(const fred_mut_val *val) {
    return val ? unsafe_fred_is_real(val) : false;
}

fred_api_inline bool fred_mut_is_num(const fred_mut_val *val) {
    return val ? unsafe_fred_is_num(val) : false;
}

fred_api_inline bool fred_mut_is_str(const fred_mut_val *val) {
    return val ? unsafe_fred_is_str(val) : false;
}

fred_api_inline bool fred_mut_is_arr(const fred_mut_val *val) {
    return val ? unsafe_fred_is_arr(val) : false;
}

fred_api_inline bool fred_mut_is_obj(const fred_mut_val *val) {
    return val ? unsafe_fred_is_obj(val) : false;
}

fred_api_inline bool fred_mut_is_ctn(const fred_mut_val *val) {
    return val ? unsafe_fred_is_ctn(val) : false;
}



/*==============================================================================
 * MARK: - Mutable JSON Value Content API (Implementation)
 *============================================================================*/

fred_api_inline fred_type fred_mut_get_type(const fred_mut_val *val) {
    return fred_get_type((const fred_val *)val);
}

fred_api_inline fred_subtype fred_mut_get_subtype(
    const fred_mut_val *val) {
    return fred_get_subtype((const fred_val *)val);
}

fred_api_inline uint8_t fred_mut_get_tag(const fred_mut_val *val) {
    return fred_get_tag((const fred_val *)val);
}

fred_api_inline const char *fred_mut_get_type_desc(
    const fred_mut_val *val) {
    return fred_get_type_desc((const fred_val *)val);
}

fred_api_inline const char *fred_mut_get_raw(const fred_mut_val *val) {
    return fred_get_raw((const fred_val *)val);
}

fred_api_inline bool fred_mut_get_bool(const fred_mut_val *val) {
    return fred_get_bool((const fred_val *)val);
}

fred_api_inline uint64_t fred_mut_get_uint(const fred_mut_val *val) {
    return fred_get_uint((const fred_val *)val);
}

fred_api_inline int64_t fred_mut_get_sint(const fred_mut_val *val) {
    return fred_get_sint((const fred_val *)val);
}

fred_api_inline int fred_mut_get_int(const fred_mut_val *val) {
    return fred_get_int((const fred_val *)val);
}

fred_api_inline double fred_mut_get_real(const fred_mut_val *val) {
    return fred_get_real((const fred_val *)val);
}

fred_api_inline double fred_mut_get_num(const fred_mut_val *val) {
    return fred_get_num((const fred_val *)val);
}

fred_api_inline const char *fred_mut_get_str(const fred_mut_val *val) {
    return fred_get_str((const fred_val *)val);
}

fred_api_inline size_t fred_mut_get_len(const fred_mut_val *val) {
    return fred_get_len((const fred_val *)val);
}

fred_api_inline bool fred_mut_equals_str(const fred_mut_val *val,
                                             const char *str) {
    return fred_equals_str((const fred_val *)val, str);
}

fred_api_inline bool fred_mut_equals_strn(const fred_mut_val *val,
                                              const char *str, size_t len) {
    return fred_equals_strn((const fred_val *)val, str, len);
}

fred_api bool unsafe_fred_mut_equals(const fred_mut_val *lhs,
                                         const fred_mut_val *rhs);

fred_api_inline bool fred_mut_equals(const fred_mut_val *lhs,
                                         const fred_mut_val *rhs) {
    if (fred_unlikely(!lhs || !rhs)) return false;
    return unsafe_fred_mut_equals(lhs, rhs);
}

fred_api_inline bool fred_mut_set_raw(fred_mut_val *val,
                                          const char *raw, size_t len) {
    if (fred_unlikely(!val || !raw)) return false;
    unsafe_fred_set_raw(val, raw, len);
    return true;
}

fred_api_inline bool fred_mut_set_null(fred_mut_val *val) {
    if (fred_unlikely(!val)) return false;
    unsafe_fred_set_null(val);
    return true;
}

fred_api_inline bool fred_mut_set_bool(fred_mut_val *val, bool num) {
    if (fred_unlikely(!val)) return false;
    unsafe_fred_set_bool(val, num);
    return true;
}

fred_api_inline bool fred_mut_set_uint(fred_mut_val *val, uint64_t num) {
    if (fred_unlikely(!val)) return false;
    unsafe_fred_set_uint(val, num);
    return true;
}

fred_api_inline bool fred_mut_set_sint(fred_mut_val *val, int64_t num) {
    if (fred_unlikely(!val)) return false;
    unsafe_fred_set_sint(val, num);
    return true;
}

fred_api_inline bool fred_mut_set_int(fred_mut_val *val, int64_t num) {
    if (fred_unlikely(!val)) return false;
    unsafe_fred_set_sint(val, num);
    return true;
}

fred_api_inline bool fred_mut_set_float(fred_mut_val *val, float num) {
    if (fred_unlikely(!val)) return false;
    unsafe_fred_set_float(val, num);
    return true;
}

fred_api_inline bool fred_mut_set_double(fred_mut_val *val, double num) {
    if (fred_unlikely(!val)) return false;
    unsafe_fred_set_double(val, num);
    return true;
}

fred_api_inline bool fred_mut_set_real(fred_mut_val *val, double num) {
    if (fred_unlikely(!val)) return false;
    unsafe_fred_set_real(val, num);
    return true;
}

fred_api_inline bool fred_mut_set_fp_to_fixed(fred_mut_val *val,
                                                  int prec) {
    if (fred_unlikely(!fred_mut_is_real(val))) return false;
    unsafe_fred_set_fp_to_fixed(val, prec);
    return true;
}

fred_api_inline bool fred_mut_set_fp_to_float(fred_mut_val *val,
                                                  bool flt) {
    if (fred_unlikely(!fred_mut_is_real(val))) return false;
    unsafe_fred_set_fp_to_float(val, flt);
    return true;
}

fred_api_inline bool fred_mut_set_str(fred_mut_val *val,
                                          const char *str) {
    if (fred_unlikely(!val || !str)) return false;
    unsafe_fred_set_str(val, str);
    return true;
}

fred_api_inline bool fred_mut_set_strn(fred_mut_val *val,
                                           const char *str, size_t len) {
    if (fred_unlikely(!val || !str)) return false;
    unsafe_fred_set_strn(val, str, len);
    return true;
}

fred_api_inline bool fred_mut_set_str_noesc(fred_mut_val *val,
                                                bool noesc) {
    if (fred_unlikely(!fred_mut_is_str(val))) return false;
    unsafe_fred_set_str_noesc(val, noesc);
    return true;
}

fred_api_inline bool fred_mut_set_arr(fred_mut_val *val) {
    if (fred_unlikely(!val)) return false;
    unsafe_fred_set_arr(val, 0);
    return true;
}

fred_api_inline bool fred_mut_set_obj(fred_mut_val *val) {
    if (fred_unlikely(!val)) return false;
    unsafe_fred_set_obj(val, 0);
    return true;
}



/*==============================================================================
 * MARK: - Mutable JSON Value Creation API (Implementation)
 *============================================================================*/

#define fred_mut_val_one(func) \
    if (fred_likely(doc)) { \
        fred_mut_val *val = unsafe_fred_mut_val(doc, 1); \
        if (fred_likely(val)) { \
            func \
            return val; \
        } \
    } \
    return NULL

#define fred_mut_val_one_str(func) \
    if (fred_likely(doc && str)) { \
        fred_mut_val *val = unsafe_fred_mut_val(doc, 1); \
        if (fred_likely(val)) { \
            func \
            return val; \
        } \
    } \
    return NULL

fred_api_inline fred_mut_val *fred_mut_raw(fred_mut_doc *doc,
                                                 const char *str) {
    fred_mut_val_one_str({ unsafe_fred_set_raw(val, str, strlen(str)); });
}

fred_api_inline fred_mut_val *fred_mut_rawn(fred_mut_doc *doc,
                                                  const char *str,
                                                  size_t len) {
    fred_mut_val_one_str({ unsafe_fred_set_raw(val, str, len); });
}

fred_api_inline fred_mut_val *fred_mut_rawcpy(fred_mut_doc *doc,
                                                    const char *str) {
    fred_mut_val_one_str({
        size_t len = strlen(str);
        char *new_str = unsafe_fred_mut_strncpy(doc, str, len);
        if (fred_unlikely(!new_str)) return NULL;
        unsafe_fred_set_raw(val, new_str, len);
    });
}

fred_api_inline fred_mut_val *fred_mut_rawncpy(fred_mut_doc *doc,
                                                     const char *str,
                                                     size_t len) {
    fred_mut_val_one_str({
        char *new_str = unsafe_fred_mut_strncpy(doc, str, len);
        if (fred_unlikely(!new_str)) return NULL;
        unsafe_fred_set_raw(val, new_str, len);
    });
}

fred_api_inline fred_mut_val *fred_mut_null(fred_mut_doc *doc) {
    fred_mut_val_one({ unsafe_fred_set_null(val); });
}

fred_api_inline fred_mut_val *fred_mut_true(fred_mut_doc *doc) {
    fred_mut_val_one({ unsafe_fred_set_bool(val, true); });
}

fred_api_inline fred_mut_val *fred_mut_false(fred_mut_doc *doc) {
    fred_mut_val_one({ unsafe_fred_set_bool(val, false); });
}

fred_api_inline fred_mut_val *fred_mut_bool(fred_mut_doc *doc,
                                                  bool _val) {
    fred_mut_val_one({ unsafe_fred_set_bool(val, _val); });
}

fred_api_inline fred_mut_val *fred_mut_uint(fred_mut_doc *doc,
                                                  uint64_t num) {
    fred_mut_val_one({ unsafe_fred_set_uint(val, num); });
}

fred_api_inline fred_mut_val *fred_mut_sint(fred_mut_doc *doc,
                                                  int64_t num) {
    fred_mut_val_one({ unsafe_fred_set_sint(val, num); });
}

fred_api_inline fred_mut_val *fred_mut_int(fred_mut_doc *doc,
                                                 int64_t num) {
    fred_mut_val_one({ unsafe_fred_set_sint(val, num); });
}

fred_api_inline fred_mut_val *fred_mut_float(fred_mut_doc *doc,
                                                   float num) {
    fred_mut_val_one({ unsafe_fred_set_float(val, num); });
}

fred_api_inline fred_mut_val *fred_mut_double(fred_mut_doc *doc,
                                                    double num) {
    fred_mut_val_one({ unsafe_fred_set_double(val, num); });
}

fred_api_inline fred_mut_val *fred_mut_real(fred_mut_doc *doc,
                                                  double num) {
    fred_mut_val_one({ unsafe_fred_set_real(val, num); });
}

fred_api_inline fred_mut_val *fred_mut_str(fred_mut_doc *doc,
                                                 const char *str) {
    fred_mut_val_one_str({ unsafe_fred_set_str(val, str); });
}

fred_api_inline fred_mut_val *fred_mut_strn(fred_mut_doc *doc,
                                                  const char *str,
                                                  size_t len) {
    fred_mut_val_one_str({ unsafe_fred_set_strn(val, str, len); });
}

fred_api_inline fred_mut_val *fred_mut_strcpy(fred_mut_doc *doc,
                                                    const char *str) {
    fred_mut_val_one_str({
        size_t len = strlen(str);
        bool noesc = unsafe_fred_is_str_noesc(str, len);
        fred_subtype sub = noesc ? FRED_SUBTYPE_NOESC : FRED_SUBTYPE_NONE;
        char *new_str = unsafe_fred_mut_strncpy(doc, str, len);
        if (fred_unlikely(!new_str)) return NULL;
        unsafe_fred_set_tag(val, FRED_TYPE_STR, sub, len);
        val->uni.str = new_str;
    });
}

fred_api_inline fred_mut_val *fred_mut_strncpy(fred_mut_doc *doc,
                                                     const char *str,
                                                     size_t len) {
    fred_mut_val_one_str({
        char *new_str = unsafe_fred_mut_strncpy(doc, str, len);
        if (fred_unlikely(!new_str)) return NULL;
        unsafe_fred_set_strn(val, new_str, len);
    });
}

#undef fred_mut_val_one
#undef fred_mut_val_one_str



/*==============================================================================
 * MARK: - Mutable JSON Array API (Implementation)
 *============================================================================*/

fred_api_inline size_t fred_mut_arr_size(const fred_mut_val *arr) {
    return fred_mut_is_arr(arr) ? unsafe_fred_get_len(arr) : 0;
}

fred_api_inline fred_mut_val *fred_mut_arr_get(const fred_mut_val *arr,
                                                     size_t idx) {
    if (fred_likely(idx < fred_mut_arr_size(arr))) {
        fred_mut_val *val = (fred_mut_val *)arr->uni.ptr;
        while (idx-- > 0) val = val->next;
        return val->next;
    }
    return NULL;
}

fred_api_inline fred_mut_val *fred_mut_arr_get_first(
    const fred_mut_val *arr) {
    if (fred_likely(fred_mut_arr_size(arr) > 0)) {
        return ((fred_mut_val *)arr->uni.ptr)->next;
    }
    return NULL;
}

fred_api_inline fred_mut_val *fred_mut_arr_get_last(
    const fred_mut_val *arr) {
    if (fred_likely(fred_mut_arr_size(arr) > 0)) {
        return ((fred_mut_val *)arr->uni.ptr);
    }
    return NULL;
}



/*==============================================================================
 * MARK: - Mutable JSON Array Iterator API (Implementation)
 *============================================================================*/

fred_api_inline bool fred_mut_arr_iter_init(fred_mut_val *arr,
                                                fred_mut_arr_iter *iter) {
    if (fred_likely(fred_mut_is_arr(arr) && iter)) {
        iter->idx = 0;
        iter->max = unsafe_fred_get_len(arr);
        iter->cur = iter->max ? (fred_mut_val *)arr->uni.ptr : NULL;
        iter->pre = NULL;
        iter->arr = arr;
        return true;
    }
    if (iter) memset(iter, 0, sizeof(fred_mut_arr_iter));
    return false;
}

fred_api_inline fred_mut_arr_iter fred_mut_arr_iter_with(
    fred_mut_val *arr) {
    fred_mut_arr_iter iter;
    fred_mut_arr_iter_init(arr, &iter);
    return iter;
}

fred_api_inline bool fred_mut_arr_iter_has_next(fred_mut_arr_iter *iter) {
    return iter ? iter->idx < iter->max : false;
}

fred_api_inline fred_mut_val *fred_mut_arr_iter_next(
    fred_mut_arr_iter *iter) {
    if (iter && iter->idx < iter->max) {
        fred_mut_val *val = iter->cur;
        iter->pre = val;
        iter->cur = val->next;
        iter->idx++;
        return iter->cur;
    }
    return NULL;
}

fred_api_inline fred_mut_val *fred_mut_arr_iter_remove(
    fred_mut_arr_iter *iter) {
    if (fred_likely(iter && iter->pre &&
                      0 < iter->idx && iter->idx <= iter->max)) {
        fred_mut_val *prev = iter->pre;
        fred_mut_val *cur = iter->cur;
        fred_mut_val *next = cur->next;
        if (fred_unlikely(iter->idx == iter->max)) iter->arr->uni.ptr = prev;
        iter->idx--;
        iter->max--;
        unsafe_fred_set_len(iter->arr, iter->max);
        prev->next = next;
        iter->cur = prev;
        iter->pre = NULL;
        return cur;
    }
    return NULL;
}



/*==============================================================================
 * MARK: - Mutable JSON Array Creation API (Implementation)
 *============================================================================*/

fred_api_inline fred_mut_val *fred_mut_arr(fred_mut_doc *doc) {
    if (fred_likely(doc)) {
        fred_mut_val *val = unsafe_fred_mut_val(doc, 1);
        if (fred_likely(val)) {
            val->tag = FRED_TYPE_ARR | FRED_SUBTYPE_NONE;
            return val;
        }
    }
    return NULL;
}

#define fred_mut_arr_with_func(func) \
    if (fred_likely(doc && ((0 < count && count < \
        (~(size_t)0) / sizeof(fred_mut_val) && vals) || count == 0))) { \
        fred_mut_val *arr = unsafe_fred_mut_val(doc, 1 + count); \
        if (fred_likely(arr)) { \
            arr->tag = ((uint64_t)count << FRED_TAG_BIT) | FRED_TYPE_ARR; \
            if (count > 0) { \
                size_t i; \
                for (i = 0; i < count; i++) { \
                    fred_mut_val *val = arr + i + 1; \
                    func \
                    val->next = val + 1; \
                } \
                arr[count].next = arr + 1; \
                arr->uni.ptr = arr + count; \
            } \
            return arr; \
        } \
    } \
    return NULL

fred_api_inline fred_mut_val *fred_mut_arr_with_bool(
    fred_mut_doc *doc, const bool *vals, size_t count) {
    fred_mut_arr_with_func({
        unsafe_fred_set_bool(val, vals[i]);
    });
}

fred_api_inline fred_mut_val *fred_mut_arr_with_sint(
    fred_mut_doc *doc, const int64_t *vals, size_t count) {
    return fred_mut_arr_with_sint64(doc, vals, count);
}

fred_api_inline fred_mut_val *fred_mut_arr_with_uint(
    fred_mut_doc *doc, const uint64_t *vals, size_t count) {
    return fred_mut_arr_with_uint64(doc, vals, count);
}

fred_api_inline fred_mut_val *fred_mut_arr_with_real(
    fred_mut_doc *doc, const double *vals, size_t count) {
    fred_mut_arr_with_func({
        unsafe_fred_set_real(val, vals[i]);
    });
}

fred_api_inline fred_mut_val *fred_mut_arr_with_sint8(
    fred_mut_doc *doc, const int8_t *vals, size_t count) {
    fred_mut_arr_with_func({
        unsafe_fred_set_sint(val, vals[i]);
    });
}

fred_api_inline fred_mut_val *fred_mut_arr_with_sint16(
    fred_mut_doc *doc, const int16_t *vals, size_t count) {
    fred_mut_arr_with_func({
        unsafe_fred_set_sint(val, vals[i]);
    });
}

fred_api_inline fred_mut_val *fred_mut_arr_with_sint32(
    fred_mut_doc *doc, const int32_t *vals, size_t count) {
    fred_mut_arr_with_func({
        unsafe_fred_set_sint(val, vals[i]);
    });
}

fred_api_inline fred_mut_val *fred_mut_arr_with_sint64(
    fred_mut_doc *doc, const int64_t *vals, size_t count) {
    fred_mut_arr_with_func({
        unsafe_fred_set_sint(val, vals[i]);
    });
}

fred_api_inline fred_mut_val *fred_mut_arr_with_uint8(
    fred_mut_doc *doc, const uint8_t *vals, size_t count) {
    fred_mut_arr_with_func({
        unsafe_fred_set_uint(val, vals[i]);
    });
}

fred_api_inline fred_mut_val *fred_mut_arr_with_uint16(
    fred_mut_doc *doc, const uint16_t *vals, size_t count) {
    fred_mut_arr_with_func({
        unsafe_fred_set_uint(val, vals[i]);
    });
}

fred_api_inline fred_mut_val *fred_mut_arr_with_uint32(
    fred_mut_doc *doc, const uint32_t *vals, size_t count) {
    fred_mut_arr_with_func({
        unsafe_fred_set_uint(val, vals[i]);
    });
}

fred_api_inline fred_mut_val *fred_mut_arr_with_uint64(
    fred_mut_doc *doc, const uint64_t *vals, size_t count) {
    fred_mut_arr_with_func({
        unsafe_fred_set_uint(val, vals[i]);
    });
}

fred_api_inline fred_mut_val *fred_mut_arr_with_float(
    fred_mut_doc *doc, const float *vals, size_t count) {
    fred_mut_arr_with_func({
        unsafe_fred_set_float(val, vals[i]);
    });
}

fred_api_inline fred_mut_val *fred_mut_arr_with_double(
    fred_mut_doc *doc, const double *vals, size_t count) {
    fred_mut_arr_with_func({
        unsafe_fred_set_double(val, vals[i]);
    });
}

fred_api_inline fred_mut_val *fred_mut_arr_with_str(
    fred_mut_doc *doc, const char **vals, size_t count) {
    fred_mut_arr_with_func({
        if (fred_unlikely(!vals[i])) return NULL;
        unsafe_fred_set_str(val, vals[i]);
    });
}

fred_api_inline fred_mut_val *fred_mut_arr_with_strn(
    fred_mut_doc *doc, const char **vals, const size_t *lens, size_t count) {
    if (fred_unlikely(count > 0 && !lens)) return NULL;
    fred_mut_arr_with_func({
        if (fred_unlikely(!vals[i])) return NULL;
        unsafe_fred_set_strn(val, vals[i], lens[i]);
    });
}

fred_api_inline fred_mut_val *fred_mut_arr_with_strcpy(
    fred_mut_doc *doc, const char **vals, size_t count) {
    size_t len;
    const char *str, *new_str;
    fred_mut_arr_with_func({
        str = vals[i];
        if (fred_unlikely(!str)) return NULL;
        len = strlen(str);
        new_str = unsafe_fred_mut_strncpy(doc, str, len);
        if (fred_unlikely(!new_str)) return NULL;
        unsafe_fred_set_strn(val, new_str, len);
    });
}

fred_api_inline fred_mut_val *fred_mut_arr_with_strncpy(
    fred_mut_doc *doc, const char **vals, const size_t *lens, size_t count) {
    size_t len;
    const char *str, *new_str;
    if (fred_unlikely(count > 0 && !lens)) return NULL;
    fred_mut_arr_with_func({
        str = vals[i];
        if (fred_unlikely(!str)) return NULL;
        len = lens[i];
        new_str = unsafe_fred_mut_strncpy(doc, str, len);
        if (fred_unlikely(!new_str)) return NULL;
        unsafe_fred_set_strn(val, new_str, len);
    });
}

#undef fred_mut_arr_with_func



/*==============================================================================
 * MARK: - Mutable JSON Array Modification API (Implementation)
 *============================================================================*/

fred_api_inline bool fred_mut_arr_insert(fred_mut_val *arr,
                                             fred_mut_val *val, size_t idx) {
    if (fred_likely(fred_mut_is_arr(arr) && val)) {
        size_t len = unsafe_fred_get_len(arr);
        if (fred_likely(idx <= len)) {
            unsafe_fred_set_len(arr, len + 1);
            if (len == 0) {
                val->next = val;
                arr->uni.ptr = val;
            } else {
                fred_mut_val *prev = ((fred_mut_val *)arr->uni.ptr);
                fred_mut_val *next = prev->next;
                if (idx == len) {
                    prev->next = val;
                    val->next = next;
                    arr->uni.ptr = val;
                } else {
                    while (idx-- > 0) {
                        prev = next;
                        next = next->next;
                    }
                    prev->next = val;
                    val->next = next;
                }
            }
            return true;
        }
    }
    return false;
}

fred_api_inline bool fred_mut_arr_append(fred_mut_val *arr,
                                             fred_mut_val *val) {
    if (fred_likely(fred_mut_is_arr(arr) && val)) {
        size_t len = unsafe_fred_get_len(arr);
        unsafe_fred_set_len(arr, len + 1);
        if (len == 0) {
            val->next = val;
        } else {
            fred_mut_val *prev = ((fred_mut_val *)arr->uni.ptr);
            fred_mut_val *next = prev->next;
            prev->next = val;
            val->next = next;
        }
        arr->uni.ptr = val;
        return true;
    }
    return false;
}

fred_api_inline bool fred_mut_arr_prepend(fred_mut_val *arr,
                                              fred_mut_val *val) {
    if (fred_likely(fred_mut_is_arr(arr) && val)) {
        size_t len = unsafe_fred_get_len(arr);
        unsafe_fred_set_len(arr, len + 1);
        if (len == 0) {
            val->next = val;
            arr->uni.ptr = val;
        } else {
            fred_mut_val *prev = ((fred_mut_val *)arr->uni.ptr);
            fred_mut_val *next = prev->next;
            prev->next = val;
            val->next = next;
        }
        return true;
    }
    return false;
}

fred_api_inline fred_mut_val *fred_mut_arr_replace(fred_mut_val *arr,
                                                         size_t idx,
                                                         fred_mut_val *val) {
    if (fred_likely(fred_mut_is_arr(arr) && val)) {
        size_t len = unsafe_fred_get_len(arr);
        if (fred_likely(idx < len)) {
            if (fred_likely(len > 1)) {
                fred_mut_val *prev = ((fred_mut_val *)arr->uni.ptr);
                fred_mut_val *next = prev->next;
                while (idx-- > 0) {
                    prev = next;
                    next = next->next;
                }
                prev->next = val;
                val->next = next->next;
                if ((void *)next == arr->uni.ptr) arr->uni.ptr = val;
                return next;
            } else {
                fred_mut_val *prev = ((fred_mut_val *)arr->uni.ptr);
                val->next = val;
                arr->uni.ptr = val;
                return prev;
            }
        }
    }
    return NULL;
}

fred_api_inline fred_mut_val *fred_mut_arr_remove(fred_mut_val *arr,
                                                        size_t idx) {
    if (fred_likely(fred_mut_is_arr(arr))) {
        size_t len = unsafe_fred_get_len(arr);
        if (fred_likely(idx < len)) {
            unsafe_fred_set_len(arr, len - 1);
            if (fred_likely(len > 1)) {
                fred_mut_val *prev = ((fred_mut_val *)arr->uni.ptr);
                fred_mut_val *next = prev->next;
                while (idx-- > 0) {
                    prev = next;
                    next = next->next;
                }
                prev->next = next->next;
                if ((void *)next == arr->uni.ptr) arr->uni.ptr = prev;
                return next;
            } else {
                return ((fred_mut_val *)arr->uni.ptr);
            }
        }
    }
    return NULL;
}

fred_api_inline fred_mut_val *fred_mut_arr_remove_first(
    fred_mut_val *arr) {
    if (fred_likely(fred_mut_is_arr(arr))) {
        size_t len = unsafe_fred_get_len(arr);
        if (len > 1) {
            fred_mut_val *prev = ((fred_mut_val *)arr->uni.ptr);
            fred_mut_val *next = prev->next;
            prev->next = next->next;
            unsafe_fred_set_len(arr, len - 1);
            return next;
        } else if (len == 1) {
            fred_mut_val *prev = ((fred_mut_val *)arr->uni.ptr);
            unsafe_fred_set_len(arr, 0);
            return prev;
        }
    }
    return NULL;
}

fred_api_inline fred_mut_val *fred_mut_arr_remove_last(
    fred_mut_val *arr) {
    if (fred_likely(fred_mut_is_arr(arr))) {
        size_t len = unsafe_fred_get_len(arr);
        if (fred_likely(len > 1)) {
            fred_mut_val *prev = ((fred_mut_val *)arr->uni.ptr);
            fred_mut_val *next = prev->next;
            unsafe_fred_set_len(arr, len - 1);
            while (--len > 0) prev = prev->next;
            prev->next = next;
            next = (fred_mut_val *)arr->uni.ptr;
            arr->uni.ptr = prev;
            return next;
        } else if (len == 1) {
            fred_mut_val *prev = ((fred_mut_val *)arr->uni.ptr);
            unsafe_fred_set_len(arr, 0);
            return prev;
        }
    }
    return NULL;
}

fred_api_inline bool fred_mut_arr_remove_range(fred_mut_val *arr,
                                                   size_t _idx, size_t _len) {
    if (fred_likely(fred_mut_is_arr(arr))) {
        fred_mut_val *prev, *next;
        bool tail_removed;
        size_t len = unsafe_fred_get_len(arr);
        if (fred_unlikely(_len > len || _idx > len - _len)) return false;
        if (fred_unlikely(_len == 0)) return true;
        unsafe_fred_set_len(arr, len - _len);
        if (fred_unlikely(len == _len)) return true;
        tail_removed = (_idx + _len == len);
        prev = ((fred_mut_val *)arr->uni.ptr);
        while (_idx-- > 0) prev = prev->next;
        next = prev->next;
        while (_len-- > 0) next = next->next;
        prev->next = next;
        if (fred_unlikely(tail_removed)) arr->uni.ptr = prev;
        return true;
    }
    return false;
}

fred_api_inline bool fred_mut_arr_clear(fred_mut_val *arr) {
    if (fred_likely(fred_mut_is_arr(arr))) {
        unsafe_fred_set_len(arr, 0);
        return true;
    }
    return false;
}

fred_api_inline bool fred_mut_arr_rotate(fred_mut_val *arr,
                                             size_t idx) {
    if (fred_likely(fred_mut_is_arr(arr) &&
                      unsafe_fred_get_len(arr) > idx)) {
        fred_mut_val *val = (fred_mut_val *)arr->uni.ptr;
        while (idx-- > 0) val = val->next;
        arr->uni.ptr = (void *)val;
        return true;
    }
    return false;
}



/*==============================================================================
 * MARK: - Mutable JSON Array Modification Convenience API (Implementation)
 *============================================================================*/

fred_api_inline bool fred_mut_arr_add_val(fred_mut_val *arr,
                                              fred_mut_val *val) {
    return fred_mut_arr_append(arr, val);
}

fred_api_inline bool fred_mut_arr_add_null(fred_mut_doc *doc,
                                               fred_mut_val *arr) {
    if (fred_likely(doc && fred_mut_is_arr(arr))) {
        fred_mut_val *val = fred_mut_null(doc);
        return fred_mut_arr_append(arr, val);
    }
    return false;
}

fred_api_inline bool fred_mut_arr_add_true(fred_mut_doc *doc,
                                               fred_mut_val *arr) {
    if (fred_likely(doc && fred_mut_is_arr(arr))) {
        fred_mut_val *val = fred_mut_true(doc);
        return fred_mut_arr_append(arr, val);
    }
    return false;
}

fred_api_inline bool fred_mut_arr_add_false(fred_mut_doc *doc,
                                                fred_mut_val *arr) {
    if (fred_likely(doc && fred_mut_is_arr(arr))) {
        fred_mut_val *val = fred_mut_false(doc);
        return fred_mut_arr_append(arr, val);
    }
    return false;
}

fred_api_inline bool fred_mut_arr_add_bool(fred_mut_doc *doc,
                                               fred_mut_val *arr,
                                               bool _val) {
    if (fred_likely(doc && fred_mut_is_arr(arr))) {
        fred_mut_val *val = fred_mut_bool(doc, _val);
        return fred_mut_arr_append(arr, val);
    }
    return false;
}

fred_api_inline bool fred_mut_arr_add_uint(fred_mut_doc *doc,
                                               fred_mut_val *arr,
                                               uint64_t num) {
    if (fred_likely(doc && fred_mut_is_arr(arr))) {
        fred_mut_val *val = fred_mut_uint(doc, num);
        return fred_mut_arr_append(arr, val);
    }
    return false;
}

fred_api_inline bool fred_mut_arr_add_sint(fred_mut_doc *doc,
                                               fred_mut_val *arr,
                                               int64_t num) {
    if (fred_likely(doc && fred_mut_is_arr(arr))) {
        fred_mut_val *val = fred_mut_sint(doc, num);
        return fred_mut_arr_append(arr, val);
    }
    return false;
}

fred_api_inline bool fred_mut_arr_add_int(fred_mut_doc *doc,
                                              fred_mut_val *arr,
                                              int64_t num) {
    if (fred_likely(doc && fred_mut_is_arr(arr))) {
        fred_mut_val *val = fred_mut_sint(doc, num);
        return fred_mut_arr_append(arr, val);
    }
    return false;
}

fred_api_inline bool fred_mut_arr_add_float(fred_mut_doc *doc,
                                                fred_mut_val *arr,
                                                float num) {
    if (fred_likely(doc && fred_mut_is_arr(arr))) {
        fred_mut_val *val = fred_mut_float(doc, num);
        return fred_mut_arr_append(arr, val);
    }
    return false;
}

fred_api_inline bool fred_mut_arr_add_double(fred_mut_doc *doc,
                                                 fred_mut_val *arr,
                                                 double num) {
    if (fred_likely(doc && fred_mut_is_arr(arr))) {
        fred_mut_val *val = fred_mut_double(doc, num);
        return fred_mut_arr_append(arr, val);
    }
    return false;
}

fred_api_inline bool fred_mut_arr_add_real(fred_mut_doc *doc,
                                               fred_mut_val *arr,
                                               double num) {
    if (fred_likely(doc && fred_mut_is_arr(arr))) {
        fred_mut_val *val = fred_mut_real(doc, num);
        return fred_mut_arr_append(arr, val);
    }
    return false;
}

fred_api_inline bool fred_mut_arr_add_str(fred_mut_doc *doc,
                                              fred_mut_val *arr,
                                              const char *str) {
    if (fred_likely(doc && fred_mut_is_arr(arr))) {
        fred_mut_val *val = fred_mut_str(doc, str);
        return fred_mut_arr_append(arr, val);
    }
    return false;
}

fred_api_inline bool fred_mut_arr_add_strn(fred_mut_doc *doc,
                                               fred_mut_val *arr,
                                               const char *str, size_t len) {
    if (fred_likely(doc && fred_mut_is_arr(arr))) {
        fred_mut_val *val = fred_mut_strn(doc, str, len);
        return fred_mut_arr_append(arr, val);
    }
    return false;
}

fred_api_inline bool fred_mut_arr_add_strcpy(fred_mut_doc *doc,
                                                 fred_mut_val *arr,
                                                 const char *str) {
    if (fred_likely(doc && fred_mut_is_arr(arr))) {
        fred_mut_val *val = fred_mut_strcpy(doc, str);
        return fred_mut_arr_append(arr, val);
    }
    return false;
}

fred_api_inline bool fred_mut_arr_add_strncpy(fred_mut_doc *doc,
                                                  fred_mut_val *arr,
                                                  const char *str, size_t len) {
    if (fred_likely(doc && fred_mut_is_arr(arr))) {
        fred_mut_val *val = fred_mut_strncpy(doc, str, len);
        return fred_mut_arr_append(arr, val);
    }
    return false;
}

fred_api_inline fred_mut_val *fred_mut_arr_add_arr(fred_mut_doc *doc,
                                                         fred_mut_val *arr) {
    if (fred_likely(doc && fred_mut_is_arr(arr))) {
        fred_mut_val *val = fred_mut_arr(doc);
        return fred_mut_arr_append(arr, val) ? val : NULL;
    }
    return NULL;
}

fred_api_inline fred_mut_val *fred_mut_arr_add_obj(fred_mut_doc *doc,
                                                         fred_mut_val *arr) {
    if (fred_likely(doc && fred_mut_is_arr(arr))) {
        fred_mut_val *val = fred_mut_obj(doc);
        return fred_mut_arr_append(arr, val) ? val : NULL;
    }
    return NULL;
}



/*==============================================================================
 * MARK: - Mutable JSON Object API (Implementation)
 *============================================================================*/

fred_api_inline size_t fred_mut_obj_size(const fred_mut_val *obj) {
    return fred_mut_is_obj(obj) ? unsafe_fred_get_len(obj) : 0;
}

fred_api_inline fred_mut_val *fred_mut_obj_get(const fred_mut_val *obj,
                                                     const char *key) {
    return fred_mut_obj_getn(obj, key, key ? strlen(key) : 0);
}

fred_api_inline fred_mut_val *fred_mut_obj_getn(const fred_mut_val *obj,
                                                      const char *_key,
                                                      size_t key_len) {
    size_t len = fred_mut_obj_size(obj);
    if (fred_likely(len && _key)) {
        fred_mut_val *key = ((fred_mut_val *)obj->uni.ptr)->next->next;
        fred_mut_val *val = NULL; /* the last member with a key wins */
        while (len-- > 0) {
            if (unsafe_fred_equals_strn(key, _key, key_len)) val = key->next;
            key = key->next->next;
        }
        return val;
    }
    return NULL;
}



/*==============================================================================
 * MARK: - Mutable JSON Object Iterator API (Implementation)
 *============================================================================*/

fred_api_inline bool fred_mut_obj_iter_init(fred_mut_val *obj,
                                                fred_mut_obj_iter *iter) {
    if (fred_likely(fred_mut_is_obj(obj) && iter)) {
        iter->idx = 0;
        iter->max = unsafe_fred_get_len(obj);
        iter->cur = iter->max ? (fred_mut_val *)obj->uni.ptr : NULL;
        iter->pre = NULL;
        iter->obj = obj;
        return true;
    }
    if (iter) memset(iter, 0, sizeof(fred_mut_obj_iter));
    return false;
}

fred_api_inline fred_mut_obj_iter fred_mut_obj_iter_with(
    fred_mut_val *obj) {
    fred_mut_obj_iter iter;
    fred_mut_obj_iter_init(obj, &iter);
    return iter;
}

fred_api_inline bool fred_mut_obj_iter_has_next(fred_mut_obj_iter *iter) {
    return iter ? iter->idx < iter->max : false;
}

fred_api_inline fred_mut_val *fred_mut_obj_iter_next(
    fred_mut_obj_iter *iter) {
    if (iter && iter->idx < iter->max) {
        fred_mut_val *key = iter->cur;
        iter->pre = key;
        iter->cur = key->next->next;
        iter->idx++;
        return iter->cur;
    }
    return NULL;
}

fred_api_inline fred_mut_val *fred_mut_obj_iter_get_val(
    fred_mut_val *key) {
    return key ? key->next : NULL;
}

fred_api_inline fred_mut_val *fred_mut_obj_iter_remove(
    fred_mut_obj_iter *iter) {
    if (fred_likely(iter && iter->pre &&
                      0 < iter->idx && iter->idx <= iter->max)) {
        fred_mut_val *prev = iter->pre;
        fred_mut_val *cur = iter->cur;
        fred_mut_val *next = cur->next->next;
        if (fred_unlikely(iter->idx == iter->max)) iter->obj->uni.ptr = prev;
        iter->idx--;
        iter->max--;
        unsafe_fred_set_len(iter->obj, iter->max);
        prev->next->next = next;
        iter->cur = prev;
        iter->pre = NULL;
        return cur->next;
    }
    return NULL;
}

fred_api_inline fred_mut_val *fred_mut_obj_iter_get(
    fred_mut_obj_iter *iter, const char *key) {
    return fred_mut_obj_iter_getn(iter, key, key ? strlen(key) : 0);
}

fred_api_inline fred_mut_val *fred_mut_obj_iter_getn(
    fred_mut_obj_iter *iter, const char *key, size_t key_len) {
    if (iter && key) {
        size_t idx = 0;
        size_t max = iter->max;
        fred_mut_val *pre, *cur = iter->cur;
        while (idx++ < max) {
            pre = cur;
            cur = cur->next->next;
            if (unsafe_fred_equals_strn(cur, key, key_len)) {
                iter->idx += idx;
                if (iter->idx > max) iter->idx -= max;
                iter->pre = pre;
                iter->cur = cur;
                return cur->next;
            }
        }
    }
    return NULL;
}



/*==============================================================================
 * MARK: - Mutable JSON Object Creation API (Implementation)
 *============================================================================*/

fred_api_inline fred_mut_val *fred_mut_obj(fred_mut_doc *doc) {
    if (fred_likely(doc)) {
        fred_mut_val *val = unsafe_fred_mut_val(doc, 1);
        if (fred_likely(val)) {
            val->tag = FRED_TYPE_OBJ | FRED_SUBTYPE_NONE;
            return val;
        }
    }
    return NULL;
}

fred_api_inline fred_mut_val *fred_mut_obj_with_str(fred_mut_doc *doc,
                                                          const char **keys,
                                                          const char **vals,
                                                          size_t count) {
    if (fred_likely(doc && ((count > 0 && count <
        (~(size_t)0) / sizeof(fred_mut_val) / 2 &&
        keys && vals) || (count == 0)))) {
        fred_mut_val *obj = unsafe_fred_mut_val(doc, 1 + count * 2);
        if (fred_likely(obj)) {
            obj->tag = ((uint64_t)count << FRED_TAG_BIT) | FRED_TYPE_OBJ;
            if (count > 0) {
                size_t i;
                for (i = 0; i < count; i++) {
                    fred_mut_val *key = obj + (i * 2 + 1);
                    fred_mut_val *val = obj + (i * 2 + 2);
                    uint64_t key_len, val_len;
                    if (fred_unlikely(!keys[i] || !vals[i])) return NULL;
                    key_len = (uint64_t)strlen(keys[i]);
                    val_len = (uint64_t)strlen(vals[i]);
                    key->tag = (key_len << FRED_TAG_BIT) | FRED_TYPE_STR;
                    val->tag = (val_len << FRED_TAG_BIT) | FRED_TYPE_STR;
                    key->uni.str = keys[i];
                    val->uni.str = vals[i];
                    key->next = val;
                    val->next = val + 1;
                }
                obj[count * 2].next = obj + 1;
                obj->uni.ptr = obj + (count * 2 - 1);
            }
            return obj;
        }
    }
    return NULL;
}

fred_api_inline fred_mut_val *fred_mut_obj_with_kv(fred_mut_doc *doc,
                                                         const char **pairs,
                                                         size_t count) {
    if (fred_likely(doc && ((count > 0 && count <
        (~(size_t)0) / sizeof(fred_mut_val) / 2 &&
        pairs) || (count == 0)))) {
        fred_mut_val *obj = unsafe_fred_mut_val(doc, 1 + count * 2);
        if (fred_likely(obj)) {
            obj->tag = ((uint64_t)count << FRED_TAG_BIT) | FRED_TYPE_OBJ;
            if (count > 0) {
                size_t i;
                for (i = 0; i < count; i++) {
                    fred_mut_val *key = obj + (i * 2 + 1);
                    fred_mut_val *val = obj + (i * 2 + 2);
                    const char *key_str = pairs[i * 2 + 0];
                    const char *val_str = pairs[i * 2 + 1];
                    uint64_t key_len, val_len;
                    if (fred_unlikely(!key_str || !val_str)) return NULL;
                    key_len = (uint64_t)strlen(key_str);
                    val_len = (uint64_t)strlen(val_str);
                    key->tag = (key_len << FRED_TAG_BIT) | FRED_TYPE_STR;
                    val->tag = (val_len << FRED_TAG_BIT) | FRED_TYPE_STR;
                    key->uni.str = key_str;
                    val->uni.str = val_str;
                    key->next = val;
                    val->next = val + 1;
                }
                obj[count * 2].next = obj + 1;
                obj->uni.ptr = obj + (count * 2 - 1);
            }
            return obj;
        }
    }
    return NULL;
}



/*==============================================================================
 * MARK: - Mutable JSON Object Modification API (Implementation)
 *============================================================================*/

fred_api_inline void unsafe_fred_mut_obj_add(fred_mut_val *obj,
                                                 fred_mut_val *key,
                                                 fred_mut_val *val,
                                                 size_t len) {
    if (fred_likely(len)) {
        fred_mut_val *prev_val = ((fred_mut_val *)obj->uni.ptr)->next;
        fred_mut_val *next_key = prev_val->next;
        prev_val->next = key;
        val->next = next_key;
    } else {
        val->next = key;
    }
    key->next = val;
    obj->uni.ptr = (void *)key;
    unsafe_fred_set_len(obj, len + 1);
}

fred_api_inline fred_mut_val *unsafe_fred_mut_obj_remove(
    fred_mut_val *obj, const char *key, size_t key_len) {
    size_t obj_len = unsafe_fred_get_len(obj);
    if (obj_len) {
        fred_mut_val *pre_key = (fred_mut_val *)obj->uni.ptr;
        fred_mut_val *cur_key = pre_key->next->next;
        fred_mut_val *removed_item = NULL;
        size_t i;
        for (i = 0; i < obj_len; i++) {
            if (unsafe_fred_equals_strn(cur_key, key, key_len)) {
                if (!removed_item) removed_item = cur_key->next;
                cur_key = cur_key->next->next;
                pre_key->next->next = cur_key;
                if (i + 1 == obj_len) obj->uni.ptr = pre_key;
                i--;
                obj_len--;
            } else {
                pre_key = cur_key;
                cur_key = cur_key->next->next;
            }
        }
        unsafe_fred_set_len(obj, obj_len);
        return removed_item;
    } else {
        return NULL;
    }
}

fred_api_inline bool unsafe_fred_mut_obj_replace(fred_mut_val *obj,
                                                     fred_mut_val *key,
                                                     fred_mut_val *val) {
    size_t key_len = unsafe_fred_get_len(key);
    size_t obj_len = unsafe_fred_get_len(obj);
    if (obj_len) {
        fred_mut_val *pre_key = (fred_mut_val *)obj->uni.ptr;
        fred_mut_val *cur_key = pre_key->next->next;
        size_t i;
        for (i = 0; i < obj_len; i++) {
            if (unsafe_fred_equals_strn(cur_key, key->uni.str, key_len)) {
                cur_key->next->tag = val->tag;
                cur_key->next->uni.u64 = val->uni.u64;
                return true;
            } else {
                cur_key = cur_key->next->next;
            }
        }
    }
    return false;
}

fred_api_inline void unsafe_fred_mut_obj_rotate(fred_mut_val *obj,
                                                    size_t idx) {
    fred_mut_val *key = (fred_mut_val *)obj->uni.ptr;
    while (idx-- > 0) key = key->next->next;
    obj->uni.ptr = (void *)key;
}

fred_api_inline bool fred_mut_obj_add(fred_mut_val *obj,
                                          fred_mut_val *key,
                                          fred_mut_val *val) {
    if (fred_likely(fred_mut_is_obj(obj) &&
                      fred_mut_is_str(key) && val)) {
        unsafe_fred_mut_obj_add(obj, key, val, unsafe_fred_get_len(obj));
        return true;
    }
    return false;
}

fred_api_inline bool fred_mut_obj_put(fred_mut_val *obj,
                                          fred_mut_val *key,
                                          fred_mut_val *val) {
    bool replaced = false;
    size_t key_len;
    fred_mut_obj_iter iter;
    fred_mut_val *cur_key;
    if (fred_unlikely(!fred_mut_is_obj(obj) ||
                        !fred_mut_is_str(key))) return false;
    key_len = unsafe_fred_get_len(key);
    fred_mut_obj_iter_init(obj, &iter);
    while ((cur_key = fred_mut_obj_iter_next(&iter)) != 0) {
        if (unsafe_fred_equals_strn(cur_key, key->uni.str, key_len)) {
            if (!replaced && val) {
                replaced = true;
                val->next = cur_key->next->next;
                cur_key->next = val;
            } else {
                fred_mut_obj_iter_remove(&iter);
            }
        }
    }
    if (!replaced && val) unsafe_fred_mut_obj_add(obj, key, val, iter.max);
    return true;
}

fred_api_inline bool fred_mut_obj_insert(fred_mut_val *obj,
                                             fred_mut_val *key,
                                             fred_mut_val *val,
                                             size_t idx) {
    if (fred_likely(fred_mut_is_obj(obj) &&
                      fred_mut_is_str(key) && val)) {
        size_t len = unsafe_fred_get_len(obj);
        if (fred_likely(len >= idx)) {
            if (len > idx) {
                void *ptr = obj->uni.ptr;
                unsafe_fred_mut_obj_rotate(obj, idx);
                unsafe_fred_mut_obj_add(obj, key, val, len);
                obj->uni.ptr = ptr;
            } else {
                unsafe_fred_mut_obj_add(obj, key, val, len);
            }
            return true;
        }
    }
    return false;
}

fred_api_inline fred_mut_val *fred_mut_obj_remove(fred_mut_val *obj,
    fred_mut_val *key) {
    if (fred_likely(fred_mut_is_obj(obj) && fred_mut_is_str(key))) {
        return unsafe_fred_mut_obj_remove(obj, key->uni.str,
                                            unsafe_fred_get_len(key));
    }
    return NULL;
}

fred_api_inline fred_mut_val *fred_mut_obj_remove_key(
    fred_mut_val *obj, const char *key) {
    if (fred_likely(fred_mut_is_obj(obj) && key)) {
        size_t key_len = strlen(key);
        return unsafe_fred_mut_obj_remove(obj, key, key_len);
    }
    return NULL;
}

fred_api_inline fred_mut_val *fred_mut_obj_remove_keyn(
    fred_mut_val *obj, const char *key, size_t key_len) {
    if (fred_likely(fred_mut_is_obj(obj) && key)) {
        return unsafe_fred_mut_obj_remove(obj, key, key_len);
    }
    return NULL;
}

fred_api_inline bool fred_mut_obj_clear(fred_mut_val *obj) {
    if (fred_likely(fred_mut_is_obj(obj))) {
        unsafe_fred_set_len(obj, 0);
        return true;
    }
    return false;
}

fred_api_inline bool fred_mut_obj_replace(fred_mut_val *obj,
                                              fred_mut_val *key,
                                              fred_mut_val *val) {
    if (fred_likely(fred_mut_is_obj(obj) &&
                      fred_mut_is_str(key) && val)) {
        return unsafe_fred_mut_obj_replace(obj, key, val);
    }
    return false;
}

fred_api_inline bool fred_mut_obj_rotate(fred_mut_val *obj,
                                             size_t idx) {
    if (fred_likely(fred_mut_is_obj(obj) &&
                      unsafe_fred_get_len(obj) > idx)) {
        unsafe_fred_mut_obj_rotate(obj, idx);
        return true;
    }
    return false;
}



/*==============================================================================
 * MARK: - Mutable JSON Object Modification Convenience API (Implementation)
 *============================================================================*/

#define fred_mut_obj_add_func(func) \
    if (fred_likely(doc && fred_mut_is_obj(obj) && _key)) { \
        fred_mut_val *key = unsafe_fred_mut_val(doc, 2); \
        if (fred_likely(key)) { \
            size_t len = unsafe_fred_get_len(obj); \
            fred_mut_val *val = key + 1; \
            size_t key_len = strlen(_key); \
            bool noesc = unsafe_fred_is_str_noesc(_key, key_len); \
            key->tag = FRED_TYPE_STR; \
            key->tag |= noesc ? FRED_SUBTYPE_NOESC : FRED_SUBTYPE_NONE; \
            key->tag |= (uint64_t)strlen(_key) << FRED_TAG_BIT; \
            key->uni.str = _key; \
            func \
            unsafe_fred_mut_obj_add(obj, key, val, len); \
            return true; \
        } \
    } \
    return false

fred_api_inline bool fred_mut_obj_add_null(fred_mut_doc *doc,
                                               fred_mut_val *obj,
                                               const char *_key) {
    fred_mut_obj_add_func({ unsafe_fred_set_null(val); });
}

fred_api_inline bool fred_mut_obj_add_true(fred_mut_doc *doc,
                                               fred_mut_val *obj,
                                               const char *_key) {
    fred_mut_obj_add_func({ unsafe_fred_set_bool(val, true); });
}

fred_api_inline bool fred_mut_obj_add_false(fred_mut_doc *doc,
                                                fred_mut_val *obj,
                                                const char *_key) {
    fred_mut_obj_add_func({ unsafe_fred_set_bool(val, false); });
}

fred_api_inline bool fred_mut_obj_add_bool(fred_mut_doc *doc,
                                               fred_mut_val *obj,
                                               const char *_key,
                                               bool _val) {
    fred_mut_obj_add_func({ unsafe_fred_set_bool(val, _val); });
}

fred_api_inline bool fred_mut_obj_add_uint(fred_mut_doc *doc,
                                               fred_mut_val *obj,
                                               const char *_key,
                                               uint64_t _val) {
    fred_mut_obj_add_func({ unsafe_fred_set_uint(val, _val); });
}

fred_api_inline bool fred_mut_obj_add_sint(fred_mut_doc *doc,
                                               fred_mut_val *obj,
                                               const char *_key,
                                               int64_t _val) {
    fred_mut_obj_add_func({ unsafe_fred_set_sint(val, _val); });
}

fred_api_inline bool fred_mut_obj_add_int(fred_mut_doc *doc,
                                              fred_mut_val *obj,
                                              const char *_key,
                                              int64_t _val) {
    fred_mut_obj_add_func({ unsafe_fred_set_sint(val, _val); });
}

fred_api_inline bool fred_mut_obj_add_float(fred_mut_doc *doc,
                                                fred_mut_val *obj,
                                                const char *_key,
                                                float _val) {
    fred_mut_obj_add_func({ unsafe_fred_set_float(val, _val); });
}

fred_api_inline bool fred_mut_obj_add_double(fred_mut_doc *doc,
                                                 fred_mut_val *obj,
                                                 const char *_key,
                                                 double _val) {
    fred_mut_obj_add_func({ unsafe_fred_set_double(val, _val); });
}

fred_api_inline bool fred_mut_obj_add_real(fred_mut_doc *doc,
                                               fred_mut_val *obj,
                                               const char *_key,
                                               double _val) {
    fred_mut_obj_add_func({ unsafe_fred_set_real(val, _val); });
}

fred_api_inline bool fred_mut_obj_add_str(fred_mut_doc *doc,
                                              fred_mut_val *obj,
                                              const char *_key,
                                              const char *_val) {
    if (fred_unlikely(!_val)) return false;
    fred_mut_obj_add_func({
        size_t val_len = strlen(_val);
        bool val_noesc = unsafe_fred_is_str_noesc(_val, val_len);
        val->tag = ((uint64_t)strlen(_val) << FRED_TAG_BIT) | FRED_TYPE_STR;
        val->tag |= val_noesc ? FRED_SUBTYPE_NOESC : FRED_SUBTYPE_NONE;
        val->uni.str = _val;
    });
}

fred_api_inline bool fred_mut_obj_add_strn(fred_mut_doc *doc,
                                               fred_mut_val *obj,
                                               const char *_key,
                                               const char *_val,
                                               size_t _len) {
    if (fred_unlikely(!_val)) return false;
    fred_mut_obj_add_func({
        val->tag = ((uint64_t)_len << FRED_TAG_BIT) | FRED_TYPE_STR;
        val->uni.str = _val;
    });
}

fred_api_inline bool fred_mut_obj_add_strcpy(fred_mut_doc *doc,
                                                 fred_mut_val *obj,
                                                 const char *_key,
                                                 const char *_val) {
    if (fred_unlikely(!_val)) return false;
    fred_mut_obj_add_func({
        size_t _len = strlen(_val);
        val->uni.str = unsafe_fred_mut_strncpy(doc, _val, _len);
        if (fred_unlikely(!val->uni.str)) return false;
        val->tag = ((uint64_t)_len << FRED_TAG_BIT) | FRED_TYPE_STR;
    });
}

fred_api_inline bool fred_mut_obj_add_strncpy(fred_mut_doc *doc,
                                                  fred_mut_val *obj,
                                                  const char *_key,
                                                  const char *_val,
                                                  size_t _len) {
    if (fred_unlikely(!_val)) return false;
    fred_mut_obj_add_func({
        val->uni.str = unsafe_fred_mut_strncpy(doc, _val, _len);
        if (fred_unlikely(!val->uni.str)) return false;
        val->tag = ((uint64_t)_len << FRED_TAG_BIT) | FRED_TYPE_STR;
    });
}

fred_api_inline fred_mut_val *fred_mut_obj_add_arr(fred_mut_doc *doc,
                                                         fred_mut_val *obj,
                                                         const char *_key) {
    fred_mut_val *key = fred_mut_str(doc, _key);
    fred_mut_val *val = fred_mut_arr(doc);
    return fred_mut_obj_add(obj, key, val) ? val : NULL;
}

fred_api_inline fred_mut_val *fred_mut_obj_add_obj(fred_mut_doc *doc,
                                                         fred_mut_val *obj,
                                                         const char *_key) {
    fred_mut_val *key = fred_mut_str(doc, _key);
    fred_mut_val *val = fred_mut_obj(doc);
    return fred_mut_obj_add(obj, key, val) ? val : NULL;
}

fred_api_inline bool fred_mut_obj_add_val(fred_mut_doc *doc,
                                              fred_mut_val *obj,
                                              const char *_key,
                                              fred_mut_val *_val) {
    if (fred_unlikely(!_val)) return false;
    fred_mut_obj_add_func({
        val = _val;
    });
}

fred_api_inline fred_mut_val *fred_mut_obj_remove_str(fred_mut_val *obj,
                                                            const char *key) {
    return fred_mut_obj_remove_strn(obj, key, key ? strlen(key) : 0);
}

fred_api_inline fred_mut_val *fred_mut_obj_remove_strn(
    fred_mut_val *obj, const char *_key, size_t _len) {
    if (fred_likely(fred_mut_is_obj(obj) && _key)) {
        fred_mut_val *key;
        fred_mut_obj_iter iter;
        fred_mut_val *val_removed = NULL;
        fred_mut_obj_iter_init(obj, &iter);
        while ((key = fred_mut_obj_iter_next(&iter)) != NULL) {
            if (unsafe_fred_equals_strn(key, _key, _len)) {
                if (!val_removed) val_removed = key->next;
                fred_mut_obj_iter_remove(&iter);
            }
        }
        return val_removed;
    }
    return NULL;
}

fred_api_inline bool fred_mut_obj_rename_key(fred_mut_doc *doc,
                                                 fred_mut_val *obj,
                                                 const char *key,
                                                 const char *new_key) {
    if (!key || !new_key) return false;
    return fred_mut_obj_rename_keyn(doc, obj, key, strlen(key),
                                      new_key, strlen(new_key));
}

fred_api_inline bool fred_mut_obj_rename_keyn(fred_mut_doc *doc,
                                                  fred_mut_val *obj,
                                                  const char *key,
                                                  size_t len,
                                                  const char *new_key,
                                                  size_t new_len) {
    char *cpy_key = NULL;
    fred_mut_val *old_key;
    fred_mut_obj_iter iter;
    if (!doc || !obj || !key || !new_key) return false;
    fred_mut_obj_iter_init(obj, &iter);
    while ((old_key = fred_mut_obj_iter_next(&iter))) {
        if (unsafe_fred_equals_strn((void *)old_key, key, len)) {
            if (!cpy_key) {
                cpy_key = unsafe_fred_mut_strncpy(doc, new_key, new_len);
                if (!cpy_key) return false;
            }
            fred_mut_set_strn(old_key, cpy_key, new_len);
        }
    }
    return cpy_key != NULL;
}



/*==============================================================================
 * MARK: - FRED Value API (Implementation)
 *============================================================================*/

fred_api_inline bool fred_is_bigint(const fred_val *val) {
    return val ? unsafe_fred_is_bigint(val) : false;
}

fred_api_inline bool fred_is_temporal(const fred_val *val) {
    return val ? unsafe_fred_is_temporal(val) : false;
}

fred_api_inline bool fred_is_date(const fred_val *val) {
    return val && unsafe_fred_get_tag(val) ==
           (FRED_TYPE_TEMPORAL | FRED_SUBTYPE_DATE);
}

fred_api_inline bool fred_is_time(const fred_val *val) {
    return val && unsafe_fred_get_tag(val) ==
           (FRED_TYPE_TEMPORAL | FRED_SUBTYPE_TIME);
}

fred_api_inline bool fred_is_local_datetime(const fred_val *val) {
    return val && unsafe_fred_get_tag(val) ==
           (FRED_TYPE_TEMPORAL | FRED_SUBTYPE_LOCAL);
}

fred_api_inline bool fred_is_offset_datetime(const fred_val *val) {
    return val && unsafe_fred_get_tag(val) ==
           (FRED_TYPE_TEMPORAL | FRED_SUBTYPE_OFFSET);
}

fred_api_inline bool fred_is_bytes(const fred_val *val) {
    return val ? unsafe_fred_is_bytes(val) : false;
}

fred_api_inline bool fred_is_tag(const fred_val *val) {
    return val ? unsafe_fred_is_tag(val) : false;
}

fred_api_inline const char *fred_get_bigint(const fred_val *val) {
    return fred_is_bigint(val) ? val->uni.str : NULL;
}

fred_api_inline const char *fred_get_temporal_str(const fred_val *val) {
    return fred_is_temporal(val) ? val->uni.str : NULL;
}

fred_api_inline const uint8_t *fred_get_bytes(const fred_val *val) {
    return fred_is_bytes(val) ?
        (const uint8_t *)(const void *)val->uni.str : NULL;
}

fred_api_inline fred_val *fred_tag_get_name(const fred_val *val) {
    return fred_is_tag(val) ? unsafe_fred_get_first(val) : NULL;
}

fred_api_inline fred_val *fred_tag_get_meta(const fred_val *val) {
    if (!fred_is_tag(val) || unsafe_fred_get_len(val) < 3) return NULL;
    return unsafe_fred_get_first(val) + 1;
}

fred_api_inline fred_val *fred_tag_get_val(const fred_val *val) {
    if (!fred_is_tag(val)) return NULL;
    if (unsafe_fred_get_len(val) < 3) return unsafe_fred_get_first(val) + 1;
    return unsafe_fred_get_next(unsafe_fred_get_first(val) + 1);
}

fred_api_inline bool fred_tag_equals_name(const fred_val *val,
                                                 const char *name) {
    return fred_equals_str(fred_tag_get_name(val), name);
}

fred_api_inline bool fred_mut_is_bigint(const fred_mut_val *val) {
    return val ? unsafe_fred_is_bigint(val) : false;
}

fred_api_inline bool fred_mut_is_temporal(const fred_mut_val *val) {
    return val ? unsafe_fred_is_temporal(val) : false;
}

fred_api_inline bool fred_mut_is_date(const fred_mut_val *val) {
    return val && unsafe_fred_get_tag(val) ==
           (FRED_TYPE_TEMPORAL | FRED_SUBTYPE_DATE);
}

fred_api_inline bool fred_mut_is_time(const fred_mut_val *val) {
    return val && unsafe_fred_get_tag(val) ==
           (FRED_TYPE_TEMPORAL | FRED_SUBTYPE_TIME);
}

fred_api_inline bool fred_mut_is_local_datetime(const fred_mut_val *val) {
    return val && unsafe_fred_get_tag(val) ==
           (FRED_TYPE_TEMPORAL | FRED_SUBTYPE_LOCAL);
}

fred_api_inline bool fred_mut_is_offset_datetime(const fred_mut_val *val) {
    return val && unsafe_fred_get_tag(val) ==
           (FRED_TYPE_TEMPORAL | FRED_SUBTYPE_OFFSET);
}

fred_api_inline bool fred_mut_is_bytes(const fred_mut_val *val) {
    return val ? unsafe_fred_is_bytes(val) : false;
}

fred_api_inline bool fred_mut_is_tag(const fred_mut_val *val) {
    return val ? unsafe_fred_is_tag(val) : false;
}

fred_api_inline const char *fred_mut_get_bigint(const fred_mut_val *val) {
    return fred_mut_is_bigint(val) ? val->uni.str : NULL;
}

fred_api_inline const char *fred_mut_get_temporal_str(const fred_mut_val *val) {
    return fred_mut_is_temporal(val) ? val->uni.str : NULL;
}

fred_api_inline const uint8_t *fred_mut_get_bytes(const fred_mut_val *val) {
    return fred_mut_is_bytes(val) ?
        (const uint8_t *)(const void *)val->uni.str : NULL;
}

fred_api_inline fred_mut_val *fred_mut_tag_get_name(
    const fred_mut_val *val) {
    return fred_mut_is_tag(val) ? ((fred_mut_val *)val->uni.ptr)->next : NULL;
}

fred_api_inline fred_mut_val *fred_mut_tag_get_meta(
    const fred_mut_val *val) {
    if (!fred_mut_is_tag(val) || unsafe_fred_get_len(val) < 3) return NULL;
    return ((fred_mut_val *)val->uni.ptr)->next->next;
}

fred_api_inline fred_mut_val *fred_mut_tag_get_val(const fred_mut_val *val) {
    return fred_mut_is_tag(val) ? (fred_mut_val *)val->uni.ptr : NULL;
}

fred_api_inline bool fred_mut_tag_equals_name(const fred_mut_val *val,
                                                 const char *name) {
    return fred_mut_equals_str(fred_mut_tag_get_name(val), name);
}

fred_api_inline fred_mut_val *fred_mut_bytes(fred_mut_doc *doc,
                                                   const uint8_t *dat,
                                                   size_t len) {
    fred_mut_val *val;
    if (fred_unlikely(!doc || (!dat && len))) return NULL;
    val = unsafe_fred_mut_val(doc, 1);
    if (fred_unlikely(!val)) return NULL;
    unsafe_fred_set_tag(val, FRED_TYPE_BYTES, FRED_SUBTYPE_NONE, len);
    val->uni.str = dat ? (const char *)(const void *)dat : "";
    return val;
}

fred_api_inline fred_mut_val *fred_mut_bytescpy(fred_mut_doc *doc,
                                                      const uint8_t *dat,
                                                      size_t len) {
    fred_mut_val *val = fred_mut_bytes(doc, dat, len);
    if (fred_unlikely(!val)) return NULL;
    val->uni.str = unsafe_fred_mut_strncpy(doc, val->uni.str, len);
    return val->uni.str ? val : NULL;
}

fred_api_inline fred_mut_val *fred_mut_tag(fred_mut_doc *doc,
                                                 const char *name,
                                                 fred_mut_val *val) {
    fred_mut_val *tag;
    if (fred_unlikely(!doc || !name)) return NULL;
    if (!val) val = fred_mut_null(doc);
    if (fred_unlikely(!val)) return NULL;
    tag = unsafe_fred_mut_val(doc, 2);
    if (fred_unlikely(!tag)) return NULL;
    unsafe_fred_set_tag(tag, FRED_TYPE_TAG, FRED_SUBTYPE_NONE, 2);
    unsafe_fred_set_str(tag + 1, name);
    tag->uni.ptr = val;
    tag[1].next = val;
    val->next = tag + 1;
    return tag;
}

fred_api_inline fred_mut_val *fred_mut_tagncpy(fred_mut_doc *doc,
                                                     const char *name,
                                                     size_t len,
                                                     fred_mut_val *val) {
    fred_mut_val *tag;
    const char *cpy;
    if (fred_unlikely(!doc || !name)) return NULL;
    cpy = unsafe_fred_mut_strncpy(doc, name, len);
    if (fred_unlikely(!cpy)) return NULL;
    tag = fred_mut_tag(doc, "", val);
    if (fred_unlikely(!tag)) return NULL;
    unsafe_fred_set_strn(tag + 1, cpy, len);
    return tag;
}

fred_api_inline bool fred_mut_tag_set_meta(fred_mut_val *tag,
                                               fred_mut_val *meta) {
    fred_mut_val *name, *val;
    if (fred_unlikely(!fred_mut_is_tag(tag))) return false;
    if (fred_unlikely(meta && !fred_mut_is_obj(meta))) return false;
    val = (fred_mut_val *)tag->uni.ptr;
    name = val->next;
    name->next = meta ? meta : val;
    if (meta) meta->next = val;
    unsafe_fred_set_len(tag, meta ? 3 : 2);
    return true;
}

fred_api_inline bool fred_mut_tag_set_val(fred_mut_val *tag,
                                              fred_mut_val *val) {
    fred_mut_val *old, *prev;
    if (fred_unlikely(!fred_mut_is_tag(tag) || !val)) return false;
    old = (fred_mut_val *)tag->uni.ptr;
    prev = old->next;
    if (unsafe_fred_get_len(tag) > 2) prev = prev->next;
    val->next = old->next;
    prev->next = val;
    tag->uni.ptr = val;
    return true;
}



#if !defined(FRED_DISABLE_UTILS) || !FRED_DISABLE_UTILS

/*==============================================================================
 * MARK: - JSON Pointer API (Implementation)
 *============================================================================*/

#define fred_ptr_set_err(_code, _msg) do { \
    if (err) { \
        err->code = FRED_PTR_ERR_##_code; \
        err->msg = _msg; \
        err->pos = 0; \
    } \
} while(false)

/* require: val != NULL, *ptr == '/', len > 0 */
fred_api fred_val *unsafe_fred_ptr_getx(const fred_val *val,
                                              const char *ptr, size_t len,
                                              fred_ptr_err *err);

/* require: val != NULL, *ptr == '/', len > 0 */
fred_api fred_mut_val *unsafe_fred_mut_ptr_getx(const fred_mut_val *val,
                                                      const char *ptr,
                                                      size_t len,
                                                      fred_ptr_ctx *ctx,
                                                      fred_ptr_err *err);

/* require: val/new_val/doc != NULL, *ptr == '/', len > 0 */
fred_api bool unsafe_fred_mut_ptr_putx(fred_mut_val *val,
                                           const char *ptr, size_t len,
                                           fred_mut_val *new_val,
                                           fred_mut_doc *doc,
                                           bool create_parent, bool insert_new,
                                           fred_ptr_ctx *ctx,
                                           fred_ptr_err *err);

/* require: val/err != NULL, *ptr == '/', len > 0 */
fred_api fred_mut_val *unsafe_fred_mut_ptr_replacex(
    fred_mut_val *val, const char *ptr, size_t len, fred_mut_val *new_val,
    fred_ptr_ctx *ctx, fred_ptr_err *err);

/* require: val/err != NULL, *ptr == '/', len > 0 */
fred_api fred_mut_val *unsafe_fred_mut_ptr_removex(fred_mut_val *val,
                                                         const char *ptr,
                                                         size_t len,
                                                         fred_ptr_ctx *ctx,
                                                         fred_ptr_err *err);

fred_api_inline fred_val *fred_doc_ptr_get(const fred_doc *doc,
                                                 const char *ptr) {
    if (fred_unlikely(!ptr)) return NULL;
    return fred_doc_ptr_getn(doc, ptr, strlen(ptr));
}

fred_api_inline fred_val *fred_doc_ptr_getn(const fred_doc *doc,
                                                  const char *ptr, size_t len) {
    return fred_doc_ptr_getx(doc, ptr, len, NULL);
}

fred_api_inline fred_val *fred_doc_ptr_getx(const fred_doc *doc,
                                                  const char *ptr, size_t len,
                                                  fred_ptr_err *err) {
    fred_ptr_set_err(NONE, NULL);
    if (fred_unlikely(!doc || !ptr)) {
        fred_ptr_set_err(PARAMETER, "input parameter is NULL");
        return NULL;
    }
    if (fred_unlikely(!doc->root)) {
        fred_ptr_set_err(NULL_ROOT, "document's root is NULL");
        return NULL;
    }
    if (fred_unlikely(len == 0)) {
        return doc->root;
    }
    if (fred_unlikely(*ptr != '/')) {
        fred_ptr_set_err(SYNTAX, "no prefix '/'");
        return NULL;
    }
    return unsafe_fred_ptr_getx(doc->root, ptr, len, err);
}

fred_api_inline fred_val *fred_ptr_get(const fred_val *val,
                                             const char *ptr) {
    if (fred_unlikely(!ptr)) return NULL;
    return fred_ptr_getn(val, ptr, strlen(ptr));
}

fred_api_inline fred_val *fred_ptr_getn(const fred_val *val,
                                              const char *ptr, size_t len) {
    return fred_ptr_getx(val, ptr, len, NULL);
}

fred_api_inline fred_val *fred_ptr_getx(const fred_val *val,
                                              const char *ptr, size_t len,
                                              fred_ptr_err *err) {
    fred_ptr_set_err(NONE, NULL);
    if (fred_unlikely(!val || !ptr)) {
        fred_ptr_set_err(PARAMETER, "input parameter is NULL");
        return NULL;
    }
    if (fred_unlikely(len == 0)) {
        return fred_constcast(fred_val *)val;
    }
    if (fred_unlikely(*ptr != '/')) {
        fred_ptr_set_err(SYNTAX, "no prefix '/'");
        return NULL;
    }
    return unsafe_fred_ptr_getx(val, ptr, len, err);
}

fred_api_inline fred_mut_val *fred_mut_doc_ptr_get(
    const fred_mut_doc *doc, const char *ptr) {
    if (!ptr) return NULL;
    return fred_mut_doc_ptr_getn(doc, ptr, strlen(ptr));
}

fred_api_inline fred_mut_val *fred_mut_doc_ptr_getn(
    const fred_mut_doc *doc, const char *ptr, size_t len) {
    return fred_mut_doc_ptr_getx(doc, ptr, len, NULL, NULL);
}

fred_api_inline fred_mut_val *fred_mut_doc_ptr_getx(
    const fred_mut_doc *doc, const char *ptr, size_t len,
    fred_ptr_ctx *ctx, fred_ptr_err *err) {
    fred_ptr_set_err(NONE, NULL);
    if (ctx) memset(ctx, 0, sizeof(*ctx));

    if (fred_unlikely(!doc || !ptr)) {
        fred_ptr_set_err(PARAMETER, "input parameter is NULL");
        return NULL;
    }
    if (fred_unlikely(!doc->root)) {
        fred_ptr_set_err(NULL_ROOT, "document's root is NULL");
        return NULL;
    }
    if (fred_unlikely(len == 0)) {
        return doc->root;
    }
    if (fred_unlikely(*ptr != '/')) {
        fred_ptr_set_err(SYNTAX, "no prefix '/'");
        return NULL;
    }
    return unsafe_fred_mut_ptr_getx(doc->root, ptr, len, ctx, err);
}

fred_api_inline fred_mut_val *fred_mut_ptr_get(const fred_mut_val *val,
                                                     const char *ptr) {
    if (!ptr) return NULL;
    return fred_mut_ptr_getn(val, ptr, strlen(ptr));
}

fred_api_inline fred_mut_val *fred_mut_ptr_getn(const fred_mut_val *val,
                                                      const char *ptr,
                                                      size_t len) {
    return fred_mut_ptr_getx(val, ptr, len, NULL, NULL);
}

fred_api_inline fred_mut_val *fred_mut_ptr_getx(const fred_mut_val *val,
                                                      const char *ptr,
                                                      size_t len,
                                                      fred_ptr_ctx *ctx,
                                                      fred_ptr_err *err) {
    fred_ptr_set_err(NONE, NULL);
    if (ctx) memset(ctx, 0, sizeof(*ctx));

    if (fred_unlikely(!val || !ptr)) {
        fred_ptr_set_err(PARAMETER, "input parameter is NULL");
        return NULL;
    }
    if (fred_unlikely(len == 0)) {
        return fred_constcast(fred_mut_val *)val;
    }
    if (fred_unlikely(*ptr != '/')) {
        fred_ptr_set_err(SYNTAX, "no prefix '/'");
        return NULL;
    }
    return unsafe_fred_mut_ptr_getx(val, ptr, len, ctx, err);
}

fred_api_inline bool fred_mut_doc_ptr_add(fred_mut_doc *doc,
                                              const char *ptr,
                                              fred_mut_val *new_val) {
    if (fred_unlikely(!ptr)) return false;
    return fred_mut_doc_ptr_addn(doc, ptr, strlen(ptr), new_val);
}

fred_api_inline bool fred_mut_doc_ptr_addn(fred_mut_doc *doc,
                                               const char *ptr,
                                               size_t len,
                                               fred_mut_val *new_val) {
    return fred_mut_doc_ptr_addx(doc, ptr, len, new_val, true, NULL, NULL);
}

fred_api_inline bool fred_mut_doc_ptr_addx(fred_mut_doc *doc,
                                               const char *ptr, size_t len,
                                               fred_mut_val *new_val,
                                               bool create_parent,
                                               fred_ptr_ctx *ctx,
                                               fred_ptr_err *err) {
    fred_ptr_set_err(NONE, NULL);
    if (ctx) memset(ctx, 0, sizeof(*ctx));

    if (fred_unlikely(!doc || !ptr || !new_val)) {
        fred_ptr_set_err(PARAMETER, "input parameter is NULL");
        return false;
    }
    if (fred_unlikely(len == 0)) {
        if (doc->root) {
            fred_ptr_set_err(SET_ROOT, "cannot set document's root");
            return false;
        } else {
            doc->root = new_val;
            return true;
        }
    }
    if (fred_unlikely(*ptr != '/')) {
        fred_ptr_set_err(SYNTAX, "no prefix '/'");
        return false;
    }
    if (fred_unlikely(!doc->root && !create_parent)) {
        fred_ptr_set_err(NULL_ROOT, "document's root is NULL");
        return false;
    }
    if (fred_unlikely(!doc->root)) {
        fred_mut_val *root = fred_mut_obj(doc);
        if (fred_unlikely(!root)) {
            fred_ptr_set_err(MEMORY_ALLOCATION, "failed to create value");
            return false;
        }
        if (unsafe_fred_mut_ptr_putx(root, ptr, len, new_val, doc,
                                       create_parent, true, ctx, err)) {
            doc->root = root;
            return true;
        }
        return false;
    }
    return unsafe_fred_mut_ptr_putx(doc->root, ptr, len, new_val, doc,
                                      create_parent, true, ctx, err);
}

fred_api_inline bool fred_mut_ptr_add(fred_mut_val *val,
                                          const char *ptr,
                                          fred_mut_val *new_val,
                                          fred_mut_doc *doc) {
    if (fred_unlikely(!ptr)) return false;
    return fred_mut_ptr_addn(val, ptr, strlen(ptr), new_val, doc);
}

fred_api_inline bool fred_mut_ptr_addn(fred_mut_val *val,
                                           const char *ptr, size_t len,
                                           fred_mut_val *new_val,
                                           fred_mut_doc *doc) {
    return fred_mut_ptr_addx(val, ptr, len, new_val, doc, true, NULL, NULL);
}

fred_api_inline bool fred_mut_ptr_addx(fred_mut_val *val,
                                           const char *ptr, size_t len,
                                           fred_mut_val *new_val,
                                           fred_mut_doc *doc,
                                           bool create_parent,
                                           fred_ptr_ctx *ctx,
                                           fred_ptr_err *err) {
    fred_ptr_set_err(NONE, NULL);
    if (ctx) memset(ctx, 0, sizeof(*ctx));

    if (fred_unlikely(!val || !ptr || !new_val || !doc)) {
        fred_ptr_set_err(PARAMETER, "input parameter is NULL");
        return false;
    }
    if (fred_unlikely(len == 0)) {
        fred_ptr_set_err(SET_ROOT, "cannot set root");
        return false;
    }
    if (fred_unlikely(*ptr != '/')) {
        fred_ptr_set_err(SYNTAX, "no prefix '/'");
        return false;
    }
    return unsafe_fred_mut_ptr_putx(val, ptr, len, new_val,
                                       doc, create_parent, true, ctx, err);
}

fred_api_inline bool fred_mut_doc_ptr_set(fred_mut_doc *doc,
                                              const char *ptr,
                                              fred_mut_val *new_val) {
    if (fred_unlikely(!ptr)) return false;
    return fred_mut_doc_ptr_setn(doc, ptr, strlen(ptr), new_val);
}

fred_api_inline bool fred_mut_doc_ptr_setn(fred_mut_doc *doc,
                                               const char *ptr, size_t len,
                                               fred_mut_val *new_val) {
    return fred_mut_doc_ptr_setx(doc, ptr, len, new_val, true, NULL, NULL);
}

fred_api_inline bool fred_mut_doc_ptr_setx(fred_mut_doc *doc,
                                               const char *ptr, size_t len,
                                               fred_mut_val *new_val,
                                               bool create_parent,
                                               fred_ptr_ctx *ctx,
                                               fred_ptr_err *err) {
    fred_ptr_set_err(NONE, NULL);
    if (ctx) memset(ctx, 0, sizeof(*ctx));

    if (fred_unlikely(!doc || !ptr)) {
        fred_ptr_set_err(PARAMETER, "input parameter is NULL");
        return false;
    }
    if (fred_unlikely(len == 0)) {
        if (ctx) ctx->old = doc->root;
        doc->root = new_val;
        return true;
    }
    if (fred_unlikely(*ptr != '/')) {
        fred_ptr_set_err(SYNTAX, "no prefix '/'");
        return false;
    }
    if (!new_val) {
        if (!doc->root) {
            fred_ptr_set_err(RESOLVE, "JSON pointer cannot be resolved");
            return false;
        }
        return !!unsafe_fred_mut_ptr_removex(doc->root, ptr, len, ctx, err);
    }
    if (fred_unlikely(!doc->root && !create_parent)) {
        fred_ptr_set_err(NULL_ROOT, "document's root is NULL");
        return false;
    }
    if (fred_unlikely(!doc->root)) {
        fred_mut_val *root = fred_mut_obj(doc);
        if (fred_unlikely(!root)) {
            fred_ptr_set_err(MEMORY_ALLOCATION, "failed to create value");
            return false;
        }
        if (unsafe_fred_mut_ptr_putx(root, ptr, len, new_val, doc,
                                       create_parent, false, ctx, err)) {
            doc->root = root;
            return true;
        }
        return false;
    }
    return unsafe_fred_mut_ptr_putx(doc->root, ptr, len, new_val, doc,
                                      create_parent, false, ctx, err);
}

fred_api_inline bool fred_mut_ptr_set(fred_mut_val *val,
                                          const char *ptr,
                                          fred_mut_val *new_val,
                                          fred_mut_doc *doc) {
    if (fred_unlikely(!ptr)) return false;
    return fred_mut_ptr_setn(val, ptr, strlen(ptr), new_val, doc);
}

fred_api_inline bool fred_mut_ptr_setn(fred_mut_val *val,
                                           const char *ptr, size_t len,
                                           fred_mut_val *new_val,
                                           fred_mut_doc *doc) {
    return fred_mut_ptr_setx(val, ptr, len, new_val, doc, true, NULL, NULL);
}

fred_api_inline bool fred_mut_ptr_setx(fred_mut_val *val,
                                           const char *ptr, size_t len,
                                           fred_mut_val *new_val,
                                           fred_mut_doc *doc,
                                           bool create_parent,
                                           fred_ptr_ctx *ctx,
                                           fred_ptr_err *err) {
    fred_ptr_set_err(NONE, NULL);
    if (ctx) memset(ctx, 0, sizeof(*ctx));

    if (fred_unlikely(!val || !ptr || !doc)) {
        fred_ptr_set_err(PARAMETER, "input parameter is NULL");
        return false;
    }
    if (fred_unlikely(len == 0)) {
        fred_ptr_set_err(SET_ROOT, "cannot set root");
        return false;
    }
    if (fred_unlikely(*ptr != '/')) {
        fred_ptr_set_err(SYNTAX, "no prefix '/'");
        return false;
    }
    if (!new_val) {
        return !!unsafe_fred_mut_ptr_removex(val, ptr, len, ctx, err);
    }
    return unsafe_fred_mut_ptr_putx(val, ptr, len, new_val, doc,
                                      create_parent, false, ctx, err);
}

fred_api_inline fred_mut_val *fred_mut_doc_ptr_replace(
    fred_mut_doc *doc, const char *ptr, fred_mut_val *new_val) {
    if (!ptr) return NULL;
    return fred_mut_doc_ptr_replacen(doc, ptr, strlen(ptr), new_val);
}

fred_api_inline fred_mut_val *fred_mut_doc_ptr_replacen(
    fred_mut_doc *doc, const char *ptr, size_t len, fred_mut_val *new_val) {
    return fred_mut_doc_ptr_replacex(doc, ptr, len, new_val, NULL, NULL);
}

fred_api_inline fred_mut_val *fred_mut_doc_ptr_replacex(
    fred_mut_doc *doc, const char *ptr, size_t len, fred_mut_val *new_val,
    fred_ptr_ctx *ctx, fred_ptr_err *err) {

    fred_ptr_set_err(NONE, NULL);
    if (ctx) memset(ctx, 0, sizeof(*ctx));

    if (fred_unlikely(!doc || !ptr || !new_val)) {
        fred_ptr_set_err(PARAMETER, "input parameter is NULL");
        return NULL;
    }
    if (fred_unlikely(len == 0)) {
        fred_mut_val *root = doc->root;
        if (fred_unlikely(!root)) {
            fred_ptr_set_err(RESOLVE, "JSON pointer cannot be resolved");
            return NULL;
        }
        if (ctx) ctx->old = root;
        doc->root = new_val;
        return root;
    }
    if (fred_unlikely(!doc->root)) {
        fred_ptr_set_err(NULL_ROOT, "document's root is NULL");
        return NULL;
    }
    if (fred_unlikely(*ptr != '/')) {
        fred_ptr_set_err(SYNTAX, "no prefix '/'");
        return NULL;
    }
    return unsafe_fred_mut_ptr_replacex(doc->root, ptr, len, new_val,
                                          ctx, err);
}

fred_api_inline fred_mut_val *fred_mut_ptr_replace(
    fred_mut_val *val, const char *ptr, fred_mut_val *new_val) {
    if (!ptr) return NULL;
    return fred_mut_ptr_replacen(val, ptr, strlen(ptr), new_val);
}

fred_api_inline fred_mut_val *fred_mut_ptr_replacen(
    fred_mut_val *val, const char *ptr, size_t len, fred_mut_val *new_val) {
    return fred_mut_ptr_replacex(val, ptr, len, new_val, NULL, NULL);
}

fred_api_inline fred_mut_val *fred_mut_ptr_replacex(
    fred_mut_val *val, const char *ptr, size_t len, fred_mut_val *new_val,
    fred_ptr_ctx *ctx, fred_ptr_err *err) {

    fred_ptr_set_err(NONE, NULL);
    if (ctx) memset(ctx, 0, sizeof(*ctx));

    if (fred_unlikely(!val || !ptr || !new_val)) {
        fred_ptr_set_err(PARAMETER, "input parameter is NULL");
        return NULL;
    }
    if (fred_unlikely(len == 0)) {
        fred_ptr_set_err(SET_ROOT, "cannot set root");
        return NULL;
    }
    if (fred_unlikely(*ptr != '/')) {
        fred_ptr_set_err(SYNTAX, "no prefix '/'");
        return NULL;
    }
    return unsafe_fred_mut_ptr_replacex(val, ptr, len, new_val, ctx, err);
}

fred_api_inline fred_mut_val *fred_mut_doc_ptr_remove(
    fred_mut_doc *doc, const char *ptr) {
    if (!ptr) return NULL;
    return fred_mut_doc_ptr_removen(doc, ptr, strlen(ptr));
}

fred_api_inline fred_mut_val *fred_mut_doc_ptr_removen(
    fred_mut_doc *doc, const char *ptr, size_t len) {
    return fred_mut_doc_ptr_removex(doc, ptr, len, NULL, NULL);
}

fred_api_inline fred_mut_val *fred_mut_doc_ptr_removex(
    fred_mut_doc *doc, const char *ptr, size_t len,
    fred_ptr_ctx *ctx, fred_ptr_err *err) {

    fred_ptr_set_err(NONE, NULL);
    if (ctx) memset(ctx, 0, sizeof(*ctx));

    if (fred_unlikely(!doc || !ptr)) {
        fred_ptr_set_err(PARAMETER, "input parameter is NULL");
        return NULL;
    }
    if (fred_unlikely(!doc->root)) {
        fred_ptr_set_err(NULL_ROOT, "document's root is NULL");
        return NULL;
    }
    if (fred_unlikely(len == 0)) {
        fred_mut_val *root = doc->root;
        if (ctx) ctx->old = root;
        doc->root = NULL;
        return root;
    }
    if (fred_unlikely(*ptr != '/')) {
        fred_ptr_set_err(SYNTAX, "no prefix '/'");
        return NULL;
    }
    return unsafe_fred_mut_ptr_removex(doc->root, ptr, len, ctx, err);
}

fred_api_inline fred_mut_val *fred_mut_ptr_remove(fred_mut_val *val,
                                                        const char *ptr) {
    if (!ptr) return NULL;
    return fred_mut_ptr_removen(val, ptr, strlen(ptr));
}

fred_api_inline fred_mut_val *fred_mut_ptr_removen(fred_mut_val *val,
                                                         const char *ptr,
                                                         size_t len) {
    return fred_mut_ptr_removex(val, ptr, len, NULL, NULL);
}

fred_api_inline fred_mut_val *fred_mut_ptr_removex(fred_mut_val *val,
                                                         const char *ptr,
                                                         size_t len,
                                                         fred_ptr_ctx *ctx,
                                                         fred_ptr_err *err) {
    fred_ptr_set_err(NONE, NULL);
    if (ctx) memset(ctx, 0, sizeof(*ctx));

    if (fred_unlikely(!val || !ptr)) {
        fred_ptr_set_err(PARAMETER, "input parameter is NULL");
        return NULL;
    }
    if (fred_unlikely(len == 0)) {
        fred_ptr_set_err(SET_ROOT, "cannot set root");
        return NULL;
    }
    if (fred_unlikely(*ptr != '/')) {
        fred_ptr_set_err(SYNTAX, "no prefix '/'");
        return NULL;
    }
    return unsafe_fred_mut_ptr_removex(val, ptr, len, ctx, err);
}

fred_api_inline bool fred_ptr_ctx_append(fred_ptr_ctx *ctx,
                                             fred_mut_val *key,
                                             fred_mut_val *val) {
    fred_mut_val *ctn, *pre_key, *pre_val, *cur_key, *cur_val;
    if (!ctx || !ctx->ctn || !val) return false;
    ctn = ctx->ctn;

    if (fred_mut_is_obj(ctn)) {
        if (!key) return false;
        key->next = val;
        pre_key = ctx->pre;
        if (unsafe_fred_get_len(ctn) == 0) {
            val->next = key;
            ctn->uni.ptr = key;
            ctx->pre = key;
        } else if (!pre_key) {
            pre_key = (fred_mut_val *)ctn->uni.ptr;
            pre_val = pre_key->next;
            val->next = pre_val->next;
            pre_val->next = key;
            ctn->uni.ptr = key;
            ctx->pre = pre_key;
        } else {
            cur_key = pre_key->next->next;
            cur_val = cur_key->next;
            val->next = cur_val->next;
            cur_val->next = key;
            if (ctn->uni.ptr == cur_key) ctn->uni.ptr = key;
            ctx->pre = cur_key;
        }
    } else {
        pre_val = ctx->pre;
        if (unsafe_fred_get_len(ctn) == 0) {
            val->next = val;
            ctn->uni.ptr = val;
            ctx->pre = val;
        } else if (!pre_val) {
            pre_val = (fred_mut_val *)ctn->uni.ptr;
            val->next = pre_val->next;
            pre_val->next = val;
            ctn->uni.ptr = val;
            ctx->pre = pre_val;
        } else {
            cur_val = pre_val->next;
            val->next = cur_val->next;
            cur_val->next = val;
            if (ctn->uni.ptr == cur_val) ctn->uni.ptr = val;
            ctx->pre = cur_val;
        }
    }
    unsafe_fred_inc_len(ctn);
    return true;
}

fred_api_inline bool fred_ptr_ctx_replace(fred_ptr_ctx *ctx,
                                              fred_mut_val *val) {
    fred_mut_val *ctn, *pre_key, *cur_key, *pre_val, *cur_val;
    if (!ctx || !ctx->ctn || !ctx->pre || !val) return false;
    ctn = ctx->ctn;
    if (fred_mut_is_obj(ctn)) {
        pre_key = ctx->pre;
        pre_val = pre_key->next;
        cur_key = pre_val->next;
        cur_val = cur_key->next;
        /* replace current value */
        cur_key->next = val;
        val->next = cur_val->next;
        ctx->old = cur_val;
    } else {
        pre_val = ctx->pre;
        cur_val = pre_val->next;
        /* replace current value */
        if (pre_val != cur_val) {
            val->next = cur_val->next;
            pre_val->next = val;
            if (ctn->uni.ptr == cur_val) ctn->uni.ptr = val;
        } else {
            val->next = val;
            ctn->uni.ptr = val;
            ctx->pre = val;
        }
        ctx->old = cur_val;
    }
    return true;
}

fred_api_inline bool fred_ptr_ctx_remove(fred_ptr_ctx *ctx) {
    fred_mut_val *ctn, *pre_key, *pre_val, *cur_key, *cur_val;
    size_t len;
    if (!ctx || !ctx->ctn || !ctx->pre) return false;
    ctn = ctx->ctn;
    if (fred_mut_is_obj(ctn)) {
        pre_key = ctx->pre;
        pre_val = pre_key->next;
        cur_key = pre_val->next;
        cur_val = cur_key->next;
        /* remove current key-value */
        pre_val->next = cur_val->next;
        if (ctn->uni.ptr == cur_key) ctn->uni.ptr = pre_key;
        ctx->pre = NULL;
        ctx->old = cur_val;
    } else {
        pre_val = ctx->pre;
        cur_val = pre_val->next;
        /* remove current key-value */
        pre_val->next = cur_val->next;
        if (ctn->uni.ptr == cur_val) ctn->uni.ptr = pre_val;
        ctx->pre = NULL;
        ctx->old = cur_val;
    }
    len = unsafe_fred_get_len(ctn) - 1;
    if (len == 0) ctn->uni.ptr = NULL;
    unsafe_fred_set_len(ctn, len);
    return true;
}

#undef fred_ptr_set_err



/*==============================================================================
 * MARK: - JSON Value at Pointer API (Implementation)
 *============================================================================*/

/**
 Set provided `value` if the JSON Pointer (RFC 6901) exists and is type bool.
 Returns true if value at `ptr` exists and is the correct type, otherwise false.
 */
fred_api_inline bool fred_ptr_get_bool(
    const fred_val *root, const char *ptr, bool *value) {
    fred_val *val = fred_ptr_get(root, ptr);
    if (value && fred_is_bool(val)) {
        *value = unsafe_fred_get_bool(val);
        return true;
    } else {
        return false;
    }
}

/**
 Set provided `value` if the JSON Pointer (RFC 6901) exists and is an integer
 that fits in `uint64_t`. Returns true if successful, otherwise false.
 */
fred_api_inline bool fred_ptr_get_uint(
    const fred_val *root, const char *ptr, uint64_t *value) {
    fred_val *val = fred_ptr_get(root, ptr);
    if (value && val) {
        uint64_t ret = val->uni.u64;
        if (unsafe_fred_is_uint(val) ||
            (unsafe_fred_is_sint(val) && !(ret >> 63))) {
            *value = ret;
            return true;
        }
    }
    return false;
}

/**
 Set provided `value` if the JSON Pointer (RFC 6901) exists and is an integer
 that fits in `int64_t`. Returns true if successful, otherwise false.
 */
fred_api_inline bool fred_ptr_get_sint(
    const fred_val *root, const char *ptr, int64_t *value) {
    fred_val *val = fred_ptr_get(root, ptr);
    if (value && val) {
        int64_t ret = val->uni.i64;
        if (unsafe_fred_is_sint(val) ||
            (unsafe_fred_is_uint(val) && ret >= 0)) {
            *value = ret;
            return true;
        }
    }
    return false;
}

/**
 Set provided `value` if the JSON Pointer (RFC 6901) exists and is type real.
 Returns true if value at `ptr` exists and is the correct type, otherwise false.
 */
fred_api_inline bool fred_ptr_get_real(
    const fred_val *root, const char *ptr, double *value) {
    fred_val *val = fred_ptr_get(root, ptr);
    if (value && fred_is_real(val)) {
        *value = unsafe_fred_get_real(val);
        return true;
    } else {
        return false;
    }
}

/**
 Set provided `value` if the JSON Pointer (RFC 6901) exists and is type sint,
 uint or real.
 Returns true if value at `ptr` exists and is the correct type, otherwise false.
 */
fred_api_inline bool fred_ptr_get_num(
    const fred_val *root, const char *ptr, double *value) {
    fred_val *val = fred_ptr_get(root, ptr);
    if (value && fred_is_num(val)) {
        *value = unsafe_fred_get_num(val);
        return true;
    } else {
        return false;
    }
}

/**
 Set provided `value` if the JSON Pointer (RFC 6901) exists and is type string.
 Returns true if value at `ptr` exists and is the correct type, otherwise false.
 */
fred_api_inline bool fred_ptr_get_str(
    const fred_val *root, const char *ptr, const char **value) {
    fred_val *val = fred_ptr_get(root, ptr);
    if (value && fred_is_str(val)) {
        *value = unsafe_fred_get_str(val);
        return true;
    } else {
        return false;
    }
}



#endif /* FRED_DISABLE_UTILS */



/*==============================================================================
 * MARK: - Compiler Hint End
 *============================================================================*/

#if defined(__clang__)
#   pragma clang diagnostic pop
#elif FRED_IS_REAL_GCC
#   if fred_gcc_available(4, 6, 0)
#       pragma GCC diagnostic pop
#   endif
#elif defined(_MSC_VER)
#   pragma warning(pop)
#endif /* warning suppress end */

#ifdef __cplusplus
}
#endif /* extern "C" end */

#endif /* FRED_H */
