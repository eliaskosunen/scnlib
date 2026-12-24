// Copyright 2017 Elias Kosunen
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     https://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.
//
// This file is a part of scnlib:
//     https://github.com/eliaskosunen/scnlib

#pragma once

#ifndef __cplusplus
#error "scnlib is a C++ library"
#endif

#if defined(SCN_IMPORT_STD) && !defined(SCN_MODULE)
#define SCN_MODULE
#endif

// Standard version
#define SCN_STD_17 201703L
#define SCN_STD_20 202002L
#define SCN_STD_23 202302L

#ifdef _MSVC_LANG
#define SCN_STD _MSVC_LANG
#else
#define SCN_STD __cplusplus
#endif

// Including <ciso646> will warn on later versions of libc++,
// even in C++17 mode, when <version> isn't yet available.
#ifdef __GNUC__
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wcpp"
#endif

#if defined(__has_include) && __has_include(<version>) && SCN_STD >= SCN_STD_20
#include <version>
#else
#include <ciso646>
#endif

#ifdef __GNUC__
#pragma GCC diagnostic pop
#endif

#if defined(_MSC_VER) && defined(__has_include) && __has_include(<yvals.h>)
// The above headers don't define _ITERATOR_DEBUG_LEVEL,
// so include <yvals.h> directly
#include <yvals.h>
#endif

#if defined(__APPLE__)
#include <machine/endian.h>
#elif defined(sun) || defined(__sun)
#include <sys/byteorder.h>
#elif defined(__has_include) && __has_include(<endian.h>)
#include <endian.h>
#endif

// Two digits for the minor version, and five for the patch, so that the
// five-digit build number of MSVC fits (e.g., 35229 in 19.44.35229).
// No digit separators: clang-scan-deps (at least Clang 15 to 22) rejects them
// in `#if`, which breaks module builds (llvm/llvm-project#177170).
#define SCN_COMPILER(major, minor, patch) \
    ((major) * 10000000 + (minor) * 100000 + (patch))

#define SCN_VERSION SCN_COMPILER(4, 0, 1)

/////////////////////////////////////////////////////////////////
// Library configuration
/////////////////////////////////////////////////////////////////

// SCN_USE_EXCEPTIONS
// If 0, the library behaves as if exceptions were disabled
// (SCN_HAS_EXCEPTIONS is 0), even if the compiler supports them.
// For example, `scn::expected::value()`, called on an `expected` that
// contains an error, aborts instead of throwing `scn::bad_expected_access`.
#ifndef SCN_USE_EXCEPTIONS
#define SCN_USE_EXCEPTIONS 1
#endif

// SCN_USE_TRIVIAL_ABI
// If 1, uses [[clang::trivial_abi]] in some classes, if available.
#ifndef SCN_USE_TRIVIAL_ABI
#define SCN_USE_TRIVIAL_ABI 1
#endif

// SCN_DISABLE_REGEX
// If 1, disables regular expression support
#ifndef SCN_DISABLE_REGEX
#define SCN_DISABLE_REGEX 0
#endif

// SCN_REGEX_BOOST_USE_ICU
// If 1, use ICU for full Unicode support with the regex backend.
// Only effective when SCN_REGEX_BACKEND is Boost
#ifndef SCN_REGEX_BOOST_USE_ICU
#define SCN_REGEX_BOOST_USE_ICU 0
#endif

// std::regex
#define SCN_REGEX_BACKEND_STD   0
// Boost.Regex
#define SCN_REGEX_BACKEND_BOOST 1
// Google RE2
#define SCN_REGEX_BACKEND_RE2   2

// Default to std::regex
#ifndef SCN_REGEX_BACKEND
#define SCN_REGEX_BACKEND SCN_REGEX_BACKEND_STD
#endif

#if SCN_REGEX_BACKEND < SCN_REGEX_BACKEND_STD || \
    SCN_REGEX_BACKEND > SCN_REGEX_BACKEND_RE2
#error "Invalid regex backend"
#endif

#if SCN_REGEX_BOOST_USE_ICU && SCN_REGEX_BACKEND != SCN_REGEX_BACKEND_BOOST
#error "SCN_REGEX_BOOST_USE_ICU requires the Boost SCN_REGEX_BACKEND"
#endif

#if SCN_REGEX_BACKEND == SCN_REGEX_BACKEND_STD
#define SCN_REGEX_SUPPORTS_NAMED_CAPTURES 0
#else
#define SCN_REGEX_SUPPORTS_NAMED_CAPTURES 1
#endif

#if SCN_REGEX_BACKEND == SCN_REGEX_BACKEND_RE2
#define SCN_REGEX_SUPPORTS_WIDE_STRINGS 0
#else
#define SCN_REGEX_SUPPORTS_WIDE_STRINGS 1
#endif

#if SCN_REGEX_BACKEND == SCN_REGEX_BACKEND_RE2 || SCN_REGEX_BOOST_USE_ICU
#define SCN_REGEX_SUPPORTS_UTF8_CLASSIFICATION 1
#else
#define SCN_REGEX_SUPPORTS_UTF8_CLASSIFICATION 0
#endif

#if SCN_REGEX_BACKEND == SCN_REGEX_BACKEND_RE2
#define SCN_REGEX_SUPPORTS_NON_CONTIGUOUS_SOURCES 0
#else
#define SCN_REGEX_SUPPORTS_NON_CONTIGUOUS_SOURCES 1
#endif

// SCN_DISABLE_IOSTREAM
// If 1, removes all references and functionality related to standard streams.
#ifndef SCN_DISABLE_IOSTREAM
#define SCN_DISABLE_IOSTREAM 0
#endif

// SCN_DISABLE_LOCALE
// If 1, removes all references to std::locale and the C locale
#ifndef SCN_DISABLE_LOCALE
#define SCN_DISABLE_LOCALE 0
#endif

// SCN_DISABLE_FAST_FLOAT
// If 1, doesn't use fast_float for parsing floats.
// Together with SCN_DISABLE_EKNAN, makes the library free of
// external dependencies.
// fast_float is never used if float isn't binary32 or double isn't binary64.
#ifndef SCN_DISABLE_FAST_FLOAT
#define SCN_DISABLE_FAST_FLOAT 0
#endif

// SCN_DISABLE_EKNAN
// If 1, doesn't use eknan for constructing NaNs,
// and ignores the payloads of scanned NaNs, like `nan(0x1234)`.
#ifndef SCN_DISABLE_EKNAN
#define SCN_DISABLE_EKNAN 0
#endif

// SCN_DISABLE_FROM_CHARS
// If 1, disallows the float scanner from falling back on std::from_chars,
// even if it were available
#ifndef SCN_DISABLE_FROM_CHARS
#define SCN_DISABLE_FROM_CHARS 0
#endif

// SCN_DISABLE_STRTOD
// If 1, disallows the float scanner from falling back on strtof, strtod,
// and strtold (and wcstof, wcstod, and wcstold).
// They're only used for a float, double, or long double with a binary format
// that has no custom conversion. Custom conversions exist for binary32 and
// binary64, and for long double also x87 or m68k extended, binary128, and
// double-double.
// With SCN_DISABLE_STRTOD, scanning such a type is a compile-time error.
#ifndef SCN_DISABLE_STRTOD
#define SCN_DISABLE_STRTOD 0
#endif

// SCN_DISABLE_CHRONO
// If 1, disables all <chrono> and <ctime> scanners
#ifndef SCN_DISABLE_CHRONO
#define SCN_DISABLE_CHRONO 0
#endif

// SCN_DISABLE_LITERAL_ENCODING_CHECK
// If 1, doesn't require the ordinary literal encoding to be UTF-8.
// Strings given to scnlib are still assumed to be UTF-8.
#ifndef SCN_DISABLE_LITERAL_ENCODING_CHECK
#define SCN_DISABLE_LITERAL_ENCODING_CHECK 0
#endif

// In UTF-8, U+00A7 is encoded as 0xC2 0xA7, so the second element of the string
// literal is 0xA7. In a single-byte encoding (e.g., Latin-1), it's the null
// terminator. The character is written as a universal-character-name, so that
// the check doesn't depend on the encoding of the source file.
#if !SCN_DISABLE_LITERAL_ENCODING_CHECK
static_assert("\u00A7"[1] == '\xA7',
              "scnlib requires the ordinary literal encoding to be UTF-8: "
              "compile with /utf-8 on MSVC and -fexec-charset=UTF-8 on "
              "GCC and Clang (default on most platforms), or define "
              "SCN_DISABLE_LITERAL_ENCODING_CHECK=1 to disable this check");
#endif

// SCN_DISABLE_TYPE_*
// If 1, removes the ability to scan the type
#ifndef SCN_DISABLE_TYPE_SCHAR
#define SCN_DISABLE_TYPE_SCHAR 0
#endif
#ifndef SCN_DISABLE_TYPE_SHORT
#define SCN_DISABLE_TYPE_SHORT 0
#endif
#ifndef SCN_DISABLE_TYPE_INT
#define SCN_DISABLE_TYPE_INT 0
#endif
#ifndef SCN_DISABLE_TYPE_LONG
#define SCN_DISABLE_TYPE_LONG 0
#endif
#ifndef SCN_DISABLE_TYPE_LONG_LONG
#define SCN_DISABLE_TYPE_LONG_LONG 0
#endif
#ifndef SCN_DISABLE_TYPE_INT128
#define SCN_DISABLE_TYPE_INT128 0
#endif
#ifndef SCN_DISABLE_TYPE_UCHAR
#define SCN_DISABLE_TYPE_UCHAR 0
#endif
#ifndef SCN_DISABLE_TYPE_USHORT
#define SCN_DISABLE_TYPE_USHORT 0
#endif
#ifndef SCN_DISABLE_TYPE_UINT
#define SCN_DISABLE_TYPE_UINT 0
#endif
#ifndef SCN_DISABLE_TYPE_ULONG
#define SCN_DISABLE_TYPE_ULONG 0
#endif
#ifndef SCN_DISABLE_TYPE_ULONG_LONG
#define SCN_DISABLE_TYPE_ULONG_LONG 0
#endif
#ifndef SCN_DISABLE_TYPE_UINT128
#define SCN_DISABLE_TYPE_UINT128 0
#endif
#ifndef SCN_DISABLE_TYPE_POINTER
#define SCN_DISABLE_TYPE_POINTER 0
#endif
#ifndef SCN_DISABLE_TYPE_BOOL
#define SCN_DISABLE_TYPE_BOOL 0
#endif
#ifndef SCN_DISABLE_TYPE_CHAR
#define SCN_DISABLE_TYPE_CHAR 0
#endif
#ifndef SCN_DISABLE_TYPE_CHAR32
#define SCN_DISABLE_TYPE_CHAR32 0
#endif
#ifndef SCN_DISABLE_TYPE_FLOAT
#define SCN_DISABLE_TYPE_FLOAT 0
#endif
#ifndef SCN_DISABLE_TYPE_DOUBLE
#define SCN_DISABLE_TYPE_DOUBLE 0
#endif
#ifndef SCN_DISABLE_TYPE_LONG_DOUBLE
#define SCN_DISABLE_TYPE_LONG_DOUBLE 0
#endif
#ifndef SCN_DISABLE_TYPE_FLOAT16
#define SCN_DISABLE_TYPE_FLOAT16 0
#endif
#ifndef SCN_DISABLE_TYPE_FLOAT32
#define SCN_DISABLE_TYPE_FLOAT32 0
#endif
#ifndef SCN_DISABLE_TYPE_FLOAT64
#define SCN_DISABLE_TYPE_FLOAT64 0
#endif
#ifndef SCN_DISABLE_TYPE_FLOAT128
#define SCN_DISABLE_TYPE_FLOAT128 0
#endif
#ifndef SCN_DISABLE_TYPE_BFLOAT16
#define SCN_DISABLE_TYPE_BFLOAT16 0
#endif
#ifndef SCN_DISABLE_TYPE_STRING
#define SCN_DISABLE_TYPE_STRING 0
#endif
#ifndef SCN_DISABLE_TYPE_STRING_VIEW
#define SCN_DISABLE_TYPE_STRING_VIEW 0
#endif
#ifndef SCN_DISABLE_TYPE_CUSTOM
#define SCN_DISABLE_TYPE_CUSTOM 0
#endif

/////////////////////////////////////////////////////////////////
// Detect the binary formats of float, double, and long double
/////////////////////////////////////////////////////////////////

#include <cfloat>

// SCN_FORCE_STRTOD_FALLBACK
// Internal, for testing: if 1, treats the formats of float, double, and
// long double as unsupported, as on a platform with exotic floating-point
// types. They're then scanned with the strtod fallback, not std::from_chars.
#ifndef SCN_FORCE_STRTOD_FALLBACK
#define SCN_FORCE_STRTOD_FALLBACK 0
#endif

#define SCN_FP_FORMAT_UNSUPPORTED 0
#define SCN_FP_FORMAT_BINARY32    1
#define SCN_FP_FORMAT_BINARY64    2

// The exponent range rules out formats with the same number of digits but no
// infinities or subnormals, like VAX G_FLOAT
#if SCN_FORCE_STRTOD_FALLBACK || FLT_RADIX != 2
#define SCN_FLOAT_FORMAT  SCN_FP_FORMAT_UNSUPPORTED
#define SCN_DOUBLE_FORMAT SCN_FP_FORMAT_UNSUPPORTED
#else

#if FLT_MANT_DIG == 24 && FLT_MAX_EXP == 128 && FLT_MIN_EXP == -125
#define SCN_FLOAT_FORMAT SCN_FP_FORMAT_BINARY32
#elif FLT_MANT_DIG == 53 && FLT_MAX_EXP == 1024 && FLT_MIN_EXP == -1021
#define SCN_FLOAT_FORMAT SCN_FP_FORMAT_BINARY64
#else
#define SCN_FLOAT_FORMAT SCN_FP_FORMAT_UNSUPPORTED
#endif

#if DBL_MANT_DIG == 24 && DBL_MAX_EXP == 128 && DBL_MIN_EXP == -125
#define SCN_DOUBLE_FORMAT SCN_FP_FORMAT_BINARY32
#elif DBL_MANT_DIG == 53 && DBL_MAX_EXP == 1024 && DBL_MIN_EXP == -1021
#define SCN_DOUBLE_FORMAT SCN_FP_FORMAT_BINARY64
#else
#define SCN_DOUBLE_FORMAT SCN_FP_FORMAT_UNSUPPORTED
#endif

#endif  // SCN_FORCE_STRTOD_FALLBACK || FLT_RADIX != 2

// The formats that `float_traits<long double>` (in impl.h) supports:
// binary32, binary64, x87 or m68k extended, binary128, and double-double
#if !SCN_FORCE_STRTOD_FALLBACK && FLT_RADIX == 2 &&     \
    ((LDBL_MANT_DIG == 24 && LDBL_MAX_EXP == 128) ||    \
     (LDBL_MANT_DIG == 53 && LDBL_MAX_EXP == 1024) ||   \
     (LDBL_MANT_DIG == 64 && LDBL_MAX_EXP == 16384) ||  \
     (LDBL_MANT_DIG == 113 && LDBL_MAX_EXP == 16384) || \
     (LDBL_MANT_DIG == 106 && LDBL_MAX_EXP == 1024))
#define SCN_LONG_DOUBLE_FORMAT_SUPPORTED 1
#else
#define SCN_LONG_DOUBLE_FORMAT_SUPPORTED 0
#endif

// fast_float requires a binary32 float and a binary64 double
#if !SCN_DISABLE_FAST_FLOAT && SCN_FLOAT_FORMAT == SCN_FP_FORMAT_BINARY32 && \
    SCN_DOUBLE_FORMAT == SCN_FP_FORMAT_BINARY64
#define SCN_HAS_FAST_FLOAT 1
#else
#define SCN_HAS_FAST_FLOAT 0
#endif

// SCN_IS_FLOAT_SCANNABLE, SCN_IS_DOUBLE_SCANNABLE,
// SCN_IS_LONG_DOUBLE_SCANNABLE
// Internal: 1 if the type isn't disabled with SCN_DISABLE_TYPE_*, and either
// has a supported format or can use the strtod fallback (no SCN_DISABLE_STRTOD)
#if !SCN_DISABLE_TYPE_FLOAT && \
    (SCN_FLOAT_FORMAT != SCN_FP_FORMAT_UNSUPPORTED || !SCN_DISABLE_STRTOD)
#define SCN_IS_FLOAT_SCANNABLE 1
#else
#define SCN_IS_FLOAT_SCANNABLE 0
#endif

#if !SCN_DISABLE_TYPE_DOUBLE && \
    (SCN_DOUBLE_FORMAT != SCN_FP_FORMAT_UNSUPPORTED || !SCN_DISABLE_STRTOD)
#define SCN_IS_DOUBLE_SCANNABLE 1
#else
#define SCN_IS_DOUBLE_SCANNABLE 0
#endif

#if !SCN_DISABLE_TYPE_LONG_DOUBLE && \
    (SCN_LONG_DOUBLE_FORMAT_SUPPORTED || !SCN_DISABLE_STRTOD)
#define SCN_IS_LONG_DOUBLE_SCANNABLE 1
#else
#define SCN_IS_LONG_DOUBLE_SCANNABLE 0
#endif

/////////////////////////////////////////////////////////////////
// Detect compiler
/////////////////////////////////////////////////////////////////

#ifdef __INTEL_COMPILER
// Intel
#define SCN_INTEL                                                      \
    SCN_COMPILER(__INTEL_COMPILER / 100, (__INTEL_COMPILER / 10) % 10, \
                 __INTEL_COMPILER % 10)
#elif defined(__clang__) && defined(__clang_minor__) && \
    defined(__clang_patchlevel__)
// Clang
#define SCN_CLANG \
    SCN_COMPILER(__clang_major__, __clang_minor__, __clang_patchlevel__)
#elif defined(__GNUC__) && defined(__GNUC_MINOR__) && \
    defined(__GNUC_PATCHLEVEL__)
// GCC
#define SCN_GCC SCN_COMPILER(__GNUC__, __GNUC_MINOR__, __GNUC_PATCHLEVEL__)
#endif

#if defined(_MSC_VER) && defined(_MSC_FULL_VER)
// MSVC, and clang-cl.
// The value equals _MSC_FULL_VER (e.g., 194435229 for 19.44.35229).
#define SCN_MSVC \
    SCN_COMPILER(_MSC_VER / 100, _MSC_VER % 100, _MSC_FULL_VER % 100000)
#endif  // _MSC_VER

#ifndef SCN_INTEL
#define SCN_INTEL 0
#endif
#ifndef SCN_MSVC
#define SCN_MSVC 0
#endif
#ifndef SCN_CLANG
#define SCN_CLANG 0
#endif
#ifndef SCN_GCC
#define SCN_GCC 0
#endif

#if SCN_CLANG && SCN_MSVC
#define SCN_MSVC_CLANG 1
#else
#define SCN_MSVC_CLANG 0
#endif

// Pretending to be gcc (clang, icc, etc.)
#ifdef __GNUC__

#ifdef __GNUC_MINOR__
#define SCN_GCC_COMPAT_MINOR __GNUC_MINOR__
#else
#define SCN_GCC_COMPAT_MINOR 0
#endif

#ifdef __GNUC_PATCHLEVEL__
#define SCN_GCC_COMPAT_PATCHLEVEL __GNUC_PATCHLEVEL__
#else
#define SCN_GCC_COMPAT_PATCHLEVEL 0
#endif

#define SCN_GCC_COMPAT \
    SCN_COMPILER(__GNUC__, SCN_GCC_COMPAT_MINOR, SCN_GCC_COMPAT_PATCHLEVEL)
#else
#define SCN_GCC_COMPAT 0
#endif  // #ifdef __GNUC__

/////////////////////////////////////////////////////////////////
// Warning control
/////////////////////////////////////////////////////////////////

#if SCN_GCC
#define SCN_PRAGMA_APPLY(x) _Pragma(#x)

#define SCN_GCC_PUSH        _Pragma("GCC diagnostic push")
#define SCN_GCC_POP         _Pragma("GCC diagnostic pop")

#define SCN_GCC_IGNORE(x)   SCN_PRAGMA_APPLY(GCC diagnostic ignored x)
#else
#define SCN_GCC_PUSH
#define SCN_GCC_POP
#define SCN_GCC_IGNORE(x)
#endif

#if SCN_CLANG
#define SCN_PRAGMA_APPLY(x) _Pragma(#x)

#define SCN_CLANG_PUSH      _Pragma("clang diagnostic push")
#define SCN_CLANG_POP       _Pragma("clang diagnostic pop")

#define SCN_CLANG_IGNORE(x) SCN_PRAGMA_APPLY(clang diagnostic ignored x)

#if SCN_CLANG >= SCN_COMPILER(3, 9, 0)
#define SCN_CLANG_PUSH_IGNORE_UNDEFINED_TEMPLATE \
    SCN_CLANG_PUSH                               \
    SCN_CLANG_IGNORE("-Wundefined-func-template")
#define SCN_CLANG_POP_IGNORE_UNDEFINED_TEMPLATE SCN_CLANG_POP
#else
#define SCN_CLANG_PUSH_IGNORE_UNDEFINED_TEMPLATE
#define SCN_CLANG_POP_IGNORE_UNDEFINED_TEMPLATE
#endif

#if SCN_CLANG >= SCN_COMPILER(16, 0, 0)
#define SCN_CLANG_PUSH_IGNORE_UNSAFE_BUFFER_USAGE \
    SCN_CLANG_PUSH                                \
    SCN_CLANG_IGNORE("-Wunsafe-buffer-usage")
#define SCN_CLANG_POP_IGNORE_UNSAFE_BUFFER_USAGE SCN_CLANG_POP
#else
#define SCN_CLANG_PUSH_IGNORE_UNSAFE_BUFFER_USAGE
#define SCN_CLANG_POP_IGNORE_UNSAFE_BUFFER_USAGE
#endif

#else
#define SCN_CLANG_PUSH
#define SCN_CLANG_POP
#define SCN_CLANG_IGNORE(x)
#define SCN_CLANG_PUSH_IGNORE_UNDEFINED_TEMPLATE
#define SCN_CLANG_POP_IGNORE_UNDEFINED_TEMPLATE
#define SCN_CLANG_PUSH_IGNORE_UNSAFE_BUFFER_USAGE
#define SCN_CLANG_POP_IGNORE_UNSAFE_BUFFER_USAGE
#endif

#ifdef __has_attribute
#define SCN_HAS_ATTRIBUTE(x) __has_attribute(x)
#else
#define SCN_HAS_ATTRIBUTE(x) 0
#endif

#if SCN_CLANG && SCN_HAS_ATTRIBUTE(no_thread_safety_analysis)
#define SCN_THREADSAFETY_NO_ANALYSIS __attribute__((no_thread_safety_analysis))
#else
#define SCN_THREADSAFETY_NO_ANALYSIS
#endif

#if SCN_GCC_COMPAT && defined(SCN_PRAGMA_APPLY)
#define SCN_GCC_COMPAT_PUSH      SCN_PRAGMA_APPLY(GCC diagnostic push)
#define SCN_GCC_COMPAT_POP       SCN_PRAGMA_APPLY(GCC diagnostic pop)
#define SCN_GCC_COMPAT_IGNORE(x) SCN_PRAGMA_APPLY(GCC diagnostic ignored x)
#else
#define SCN_GCC_COMPAT_PUSH
#define SCN_GCC_COMPAT_POP
#define SCN_GCC_COMPAT_IGNORE(x)
#endif

#if SCN_MSVC
#define SCN_MSVC_PUSH      __pragma(warning(push))
#define SCN_MSVC_POP       __pragma(warning(pop))

#define SCN_MSVC_IGNORE(x) __pragma(warning(disable : x))
#else
#define SCN_MSVC_PUSH
#define SCN_MSVC_POP
#define SCN_MSVC_IGNORE(x)
#endif

/////////////////////////////////////////////////////////////////
// Environment detection (preprocessor only)
/////////////////////////////////////////////////////////////////

// Detect architecture
#if defined(__x86_64__) || defined(_M_AMD64)
#define SCN_X86_64 1

#elif defined(__i386__) || defined(_M_IX86)
#define SCN_X86_32 1

#elif defined(__aarch64__) || defined(_M_ARM64)
#define SCN_ARM64 1

#elif defined(__arm__) || defined(_M_ARM)
#define SCN_ARM32 1

#elif defined(__PPC64__) || defined(_M_PPC64)
#define SCN_PPC64 1

#elif defined(__PPC__) || defined(_M_PPC)
#define SCN_PPC32 1

#elif defined(__s390__)
#define SCN_S390 1

#endif  // defined __x86_64__ || defined _M_AMD64

#ifndef SCN_X86_64
#define SCN_X86_64 0
#endif
#ifndef SCN_X86_32
#define SCN_X86_32 0
#endif
#ifndef SCN_ARM64
#define SCN_ARM64 0
#endif
#ifndef SCN_ARM32
#define SCN_ARM32 0
#endif
#ifndef SCN_PPC64
#define SCN_PPC64 0
#endif
#ifndef SCN_PPC32
#define SCN_PPC32 0
#endif
#ifndef SCN_S390
#define SCN_S390 0
#endif

#if SCN_X86_64 || SCN_X86_32
#define SCN_X86 1
#else
#define SCN_X86 0
#endif

#if SCN_ARM64 || SCN_ARM32
#define SCN_ARM 1
#else
#define SCN_ARM 0
#endif

#if SCN_PPC64 || SCN_PPC32
#define SCN_PPC 1
#else
#define SCN_PPC 0
#endif

// Stdlib detect: libstdc++
#ifdef _GLIBCXX_RELEASE
#define SCN_STDLIB_GLIBCXX _GLIBCXX_RELEASE
#elif defined(__GLIBCXX__)
#define SCN_STDLIB_GLIBCXX 1
#else
#define SCN_STDLIB_GLIBCXX 0
#endif

// libc++
#ifdef _LIBCPP_VERSION
#define SCN_STDLIB_LIBCPP _LIBCPP_VERSION
#else
#define SCN_STDLIB_LIBCPP 0
#endif

// MSVC STL
#ifdef _MSVC_STL_VERSION
#define SCN_STDLIB_MS_STL _MSVC_STL_VERSION
#else
#define SCN_STDLIB_MS_STL 0
#endif

// MSVC debug iterators
#if SCN_STDLIB_MS_STL && defined(_ITERATOR_DEBUG_LEVEL) && \
    _ITERATOR_DEBUG_LEVEL != 0
#define SCN_MSVC_DEBUG_ITERATORS 1
#else
#define SCN_MSVC_DEBUG_ITERATORS 0
#endif

// POSIX
#if defined(__unix__) || defined(__APPLE__)
#define SCN_POSIX 1
#else
#define SCN_POSIX 0
#endif

#if defined(__APPLE__)
#define SCN_APPLE 1
#else
#define SCN_APPLE 0
#endif

// Windows
#if (defined(WIN32) || defined(_WIN32) || defined(__WIN32) || \
     defined(_WIN64)) &&                                      \
    !defined(__CYGWIN__)
#define SCN_WINDOWS 1
#else
#define SCN_WINDOWS 0
#endif

#if SCN_WINDOWS && defined(_WIN64)
#define SCN_WINDOWS_64BIT 1
#else
#define SCN_WINDOWS_64BIT 0
#endif

// MinGW
#if defined(__MINGW32__) || defined(__MINGW64__)
#define SCN_MINGW 1
#else
#define SCN_MINGW 0
#endif

#ifdef _MSVC_LANG
#define SCN_MSVC_LANG _MSVC_LANG
#else
#define SCN_MSVC_LANG 0
#endif

#ifdef __has_cpp_attribute
#define SCN_HAS_CPP_ATTRIBUTE(x) __has_cpp_attribute(x)
#else
#define SCN_HAS_CPP_ATTRIBUTE(x) 0
#endif

#ifdef __has_builtin
#define SCN_HAS_BUILTIN(x) __has_builtin(x)
#else
#define SCN_HAS_BUILTIN(x) 0
#endif

#if defined(_SCN_DOXYGEN) && _SCN_DOXYGEN
#define SCN_DOXYGEN 1
#else
#define SCN_DOXYGEN 0
#endif

// Detect exceptions
#if !SCN_USE_EXCEPTIONS
#define SCN_HAS_EXCEPTIONS 0
#endif

#if !defined(SCN_HAS_EXCEPTIONS) && defined(__cpp_exceptions)
#define SCN_HAS_EXCEPTIONS 1
#endif

#if !defined(SCN_HAS_EXCEPTIONS) && defined(__EXCEPTIONS)
#define SCN_HAS_EXCEPTIONS 1
#endif

#if !defined(SCN_HAS_EXCEPTIONS) && defined(_HAS_EXCEPTIONS)
#if _HAS_EXCEPTIONS
#define SCN_HAS_EXCEPTIONS 1
#else
#define SCN_HAS_EXCEPTIONS 0
#endif
#endif

#if !defined(SCN_HAS_EXCEPTIONS) && !defined(_CPPUNWIND)
#define SCN_HAS_EXCEPTIONS 0
#endif

#ifndef SCN_HAS_EXCEPTIONS
#define SCN_HAS_EXCEPTIONS 0
#endif

#if SCN_GCC >= SCN_COMPILER(7, 0, 0)
#define SCN_HAS_CPP17_ATTRIBUTES 1
#elif SCN_CLANG >= SCN_COMPILER(3, 9, 0)
#define SCN_HAS_CPP17_ATTRIBUTES 1
#elif SCN_MSVC >= SCN_COMPILER(19, 11, 0)
#define SCN_HAS_CPP17_ATTRIBUTES 1
#elif SCN_INTEL >= SCN_COMPILER(18, 0, 0)
#define SCN_HAS_CPP17_ATTRIBUTES 1
#else
#define SCN_HAS_CPP17_ATTRIBUTES 0
#endif

// Detect [[nodiscard]]
#if SCN_HAS_CPP_ATTRIBUTE(nodiscard) >= 201603L
#define SCN_HAS_NODISCARD 1
#elif SCN_STD >= SCN_STD_17 && SCN_HAS_CPP17_ATTRIBUTES
#define SCN_HAS_NODISCARD 1
#else
#define SCN_HAS_NODISCARD 0
#endif

// Detect [[maybe_unused]]
#if SCN_HAS_CPP_ATTRIBUTE(maybe_unused) >= 201603L
#define SCN_HAS_MAYBE_UNUSED 1
#elif SCN_STD >= SCN_STD_17 && SCN_HAS_CPP17_ATTRIBUTES
#define SCN_HAS_MAYBE_UNUSED 1
#else
#define SCN_HAS_MAYBE_UNUSED 0
#endif

// Detect [[no_unique_address]]
// MSVC and clang-cl ignore the standard `[[no_unique_address]]`, so their own
// spelling, `[[msvc::no_unique_address]]`, is checked first.
// They accept it in C++17, too.
#if SCN_HAS_CPP_ATTRIBUTE(msvc::no_unique_address)
#define SCN_HAS_NO_UNIQUE_ADDRESS_MSVC 1
#define SCN_HAS_NO_UNIQUE_ADDRESS_STD  0
#elif SCN_HAS_CPP_ATTRIBUTE(no_unique_address) >= 201803L && \
    SCN_STD >= SCN_STD_20
#define SCN_HAS_NO_UNIQUE_ADDRESS_MSVC 0
#define SCN_HAS_NO_UNIQUE_ADDRESS_STD  1
#else
#define SCN_HAS_NO_UNIQUE_ADDRESS_MSVC 0
#define SCN_HAS_NO_UNIQUE_ADDRESS_STD  0
#endif

// Detect [[fallthrough]]
#if SCN_HAS_CPP_ATTRIBUTE(fallthrough) >= 201603L
#define SCN_HAS_FALLTHROUGH_CPPATTRIBUTE 1
#elif SCN_STD >= SCN_STD_17 && \
    (SCN_HAS_CPP17_ATTRIBUTES || SCN_MSVC >= SCN_COMPILER(19, 10, 0))
#define SCN_HAS_FALLTHROUGH_CPPATTRIBUTE 1
#endif

#if SCN_HAS_CPP_ATTRIBUTE(gnu::fallthrough)
#define SCN_HAS_FALLTHROUGH_CPPGNUATTRIBUTE 1
#endif
#if SCN_HAS_CPP_ATTRIBUTE(clang::fallthrough)
#define SCN_HAS_FALLTHROUGH_CPPCLANGATTRIBUTE 1
#endif

#if SCN_GCC >= SCN_COMPILER(7, 0, 0)
#define SCN_HAS_FALLTHROUGH_GCCATTRIBUTE 1
#endif

#ifndef SCN_HAS_FALLTHROUGH_CPPATTRIBUTE
#define SCN_HAS_FALLTHROUGH_CPPATTRIBUTE 0
#endif
#ifndef SCN_HAS_FALLTHROUGH_CPPGNUATTRIBUTE
#define SCN_HAS_FALLTHROUGH_CPPGNUATTRIBUTE 0
#endif
#ifndef SCN_HAS_FALLTHROUGH_CPPCLANGATTRIBUTE
#define SCN_HAS_FALLTHROUGH_CPPCLANGATTRIBUTE 0
#endif
#ifndef SCN_HAS_FALLTHROUGH_GCCATTRIBUTE
#define SCN_HAS_FALLTHROUGH_GCCATTRIBUTE 0
#endif

// Detect [[likely]] and [[unlikely]]
#if SCN_STD >= SCN_STD_20

#if SCN_HAS_CPP_ATTRIBUTE(likely) >= 201803 && \
    SCN_HAS_CPP_ATTRIBUTE(unlikely) >= 201803
#define SCN_HAS_LIKELY_ATTR 1
#elif SCN_GCC >= SCN_COMPILER(9, 0, 0)
#define SCN_HAS_LIKELY_ATTR 1
#elif SCN_CLANG >= SCN_COMPILER(12, 0, 0)
#define SCN_HAS_LIKELY_ATTR 1
#elif SCN_MSVC >= SCN_COMPILER(19, 26, 0)
#define SCN_HAS_LIKELY_ATTR 1
#else
#define SCN_HAS_LIKELY_ATTR 0
#endif  // has_attr(likely && unlikely)

#else
#define SCN_HAS_LIKELY_ATTR 0
#endif  // SCN_STD >= 20

// Detect __attribute__((cold))
#if SCN_GCC || SCN_CLANG
#define SCN_COLD __attribute__((cold, noinline))
#else
#define SCN_COLD /* cold */
#endif

// Detect [[clang::trivial_abi]]
#if SCN_HAS_CPP_ATTRIBUTE(clang::trivial_abi)
#define SCN_HAS_TRIVIAL_ABI 1
#else
#define SCN_HAS_TRIVIAL_ABI 0
#endif

// Detect explicit(bool)
#if defined(__cpp_conditional_explicit) && \
    __cpp_conditional_explicit >= 201806L && SCN_STD >= SCN_STD_20
#define SCN_HAS_CONDITIONAL_EXPLICIT 1
#else
#define SCN_HAS_CONDITIONAL_EXPLICIT 0
#endif

// Detect <charconv>

#if SCN_STD >= SCN_STD_17

// libstdc++
#if SCN_STDLIB_GLIBCXX

#if SCN_STDLIB_GLIBCXX >= 9
#define SCN_HAS_INTEGER_CHARCONV 1
#else
#define SCN_HAS_INTEGER_CHARCONV 0
#endif

#if SCN_STDLIB_GLIBCXX >= 11
#define SCN_HAS_FLOAT_CHARCONV 1
#else
#define SCN_HAS_FLOAT_CHARCONV 0
#endif

// MSVC
#elif SCN_MSVC >= SCN_COMPILER(19, 14, 0)

#define SCN_HAS_INTEGER_CHARCONV 1

#if SCN_MSVC >= SCN_COMPILER(19, 21, 0)
#define SCN_HAS_FLOAT_CHARCONV 1
#else
#define SCN_HAS_FLOAT_CHARCONV 0
#endif

// libc++
#elif SCN_STDLIB_LIBCPP

// libc++ 20 added std::from_chars for float and double, but not long double.
// On Apple platforms, it also requires a new enough deployment target.
#if SCN_STDLIB_LIBCPP >= 200000 &&                                 \
    defined(_LIBCPP_AVAILABILITY_HAS_FROM_CHARS_FLOATING_POINT) && \
    _LIBCPP_AVAILABILITY_HAS_FROM_CHARS_FLOATING_POINT
#define SCN_HAS_FLOAT_CHARCONV 1
#else
#define SCN_HAS_FLOAT_CHARCONV 0
#endif

#if SCN_STDLIB_LIBCPP >= 7000
#define SCN_HAS_INTEGER_CHARCONV 1
#else
#define SCN_HAS_INTEGER_CHARCONV 0
#endif

// other
#elif defined(__cpp_lib_to_chars) && __cpp_lib_to_chars >= 201606L
#define SCN_HAS_INTEGER_CHARCONV 1
#define SCN_HAS_FLOAT_CHARCONV   1
#endif  // _GLIBCXX_RELEASE

#endif  // std >= 17

#ifndef SCN_HAS_INTEGER_CHARCONV
#define SCN_HAS_INTEGER_CHARCONV 0
#define SCN_HAS_FLOAT_CHARCONV   0
#endif

// Detect <bit> operations
#if defined(__cpp_lib_bitops) && __cpp_lib_bitops >= 201907L && \
    SCN_STD >= SCN_STD_20
#define SCN_HAS_BITOPS 1
#else
#define SCN_HAS_BITOPS 0
#endif

// Detect __assume
#if SCN_INTEL || SCN_MSVC
#define SCN_HAS_ASSUME 1
#else
#define SCN_HAS_ASSUME 0
#endif

// Detect __builtin_assume
#if SCN_HAS_BUILTIN(__builtin_assume)
#define SCN_HAS_BUILTIN_ASSUME 1
#else
#define SCN_HAS_BUILTIN_ASSUME 0
#endif

// Detect __builtin_assume_aligned
#if SCN_HAS_BUILTIN(__builtin_assume_aligned) || SCN_GCC
#define SCN_HAS_BUILTIN_ASSUME_ALIGNED 1
#else
#define SCN_HAS_BUILTIN_ASSUME_ALIGNED 0
#endif

// Detect __assume_aligned
#if SCN_HAS_BUILTIN(__assume_aligned) || SCN_INTEL
#define SCN_HAS_ASSUME_ALIGNED 1
#else
#define SCN_HAS_ASSUME_ALIGNED 0
#endif

// Detect __builtin_unreachable
#if SCN_HAS_BUILTIN(__builtin_unreachable) || SCN_GCC
#define SCN_HAS_BUILTIN_UNREACHABLE 1
#else
#define SCN_HAS_BUILTIN_UNREACHABLE 0
#endif

// Detect __builtin_expect
#if SCN_HAS_BUILTIN(__builtin_expect) || SCN_GCC
#define SCN_HAS_BUILTIN_EXPECT 1
#else
#define SCN_HAS_BUILTIN_EXPECT 0
#endif

// Detect __builtin_add_overflow etc.
#if SCN_HAS_BUILTIN(__builtin_add_overflow) || SCN_GCC
#define SCN_HAS_BUILTIN_OVERFLOW 1
#else
#define SCN_HAS_BUILTIN_OVERFLOW 0
#endif

// Detect char8_t
#if defined(__cpp_char8_t) && __cpp_char8_t >= 201811L
#define SCN_HAS_CHAR8 1
#else
#define SCN_HAS_CHAR8 0
#endif

// Detect consteval
#if defined(__cpp_consteval) && __cpp_consteval >= 201811L && \
    SCN_STD >= SCN_STD_20
#define SCN_HAS_CONSTEVAL 1
#else
#define SCN_HAS_CONSTEVAL 0
#endif

// Detect std::span
#if defined(__cpp_lib_span) && __cpp_lib_span >= 202002L && \
    SCN_STD >= SCN_STD_20
#define SCN_HAS_STD_SPAN 1
#else
#define SCN_HAS_STD_SPAN 0
#endif

// Detect std::regex_constants::multiline:
// libc++ 15 and later, libstdc++ 11.4 or later, or MSVC STL 202506 or later
// (2023-05-28 is the date of the commit introducing `multiline`,
//  libstdc++ doesn't support checking for minor versions)
#if SCN_STDLIB_LIBCPP >= 15000 || SCN_STDLIB_GLIBCXX >= 12 || \
    (SCN_STDLIB_GLIBCXX == 11 && __GLIBCXX__ >= 20230528L) || \
    (SCN_STDLIB_MS_STL && _MSVC_STL_UPDATE >= 202506L)
#define SCN_HAS_STD_REGEX_MULTILINE 1
#else
#define SCN_HAS_STD_REGEX_MULTILINE 0
#endif

// Detect endianness
#if defined(__BYTE_ORDER__) && defined(__ORDER_BIG_ENDIAN__)

#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
#define SCN_IS_BIG_ENDIAN 1
#else
#define SCN_IS_BIG_ENDIAN 0
#endif

#elif SCN_WINDOWS
#define SCN_IS_BIG_ENDIAN 0
#else

#if !defined(__BYTE_ORDER__) || !defined(__ORDER_LITTLE_ENDIAN__)
#define SCN_IS_BIG_ENDIAN 0
#elif __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
#define SCN_IS_BIG_ENDIAN 0
#else
#define SCN_IS_BIG_ENDIAN 1
#endif

#endif  // defined __BYTE_ORDER__ && defined __ORDER_BIG_ENDIAN__

#if defined(__FLOAT_WORD_ORDER__) && defined(__ORDER_BIG_ENDIAN__)

#if __FLOAT_WORD_ORDER__ == __ORDER_BIG_ENDIAN__
#define SCN_IS_FLOAT_BIG_ENDIAN 1
#else
#define SCN_IS_FLOAT_BIG_ENDIAN 0
#endif

#elif SCN_IS_BIG_ENDIAN
#define SCN_IS_FLOAT_BIG_ENDIAN 1
#else
#define SCN_IS_FLOAT_BIG_ENDIAN 0

#endif

// Detect standard extended float types
#if defined(__STDCPP_FLOAT16_T__) && __STDCPP_FLOAT16_T__
#define SCN_HAS_STD_F16 1
#else
#define SCN_HAS_STD_F16 0
#endif

#if defined(__STDCPP_FLOAT32_T__) && __STDCPP_FLOAT32_T__
#define SCN_HAS_STD_F32 1
#else
#define SCN_HAS_STD_F32 0
#endif

#if defined(__STDCPP_FLOAT64_T__) && __STDCPP_FLOAT64_T__
#define SCN_HAS_STD_F64 1
#else
#define SCN_HAS_STD_F64 0
#endif

#if defined(__STDCPP_FLOAT128_T__) && __STDCPP_FLOAT128_T__
#define SCN_HAS_STD_F128 1
#else
#define SCN_HAS_STD_F128 0
#endif

#if defined(__STDCPP_BFLOAT16_T__) && __STDCPP_BFLOAT16_T__
#define SCN_HAS_STD_BF16 1
#else
#define SCN_HAS_STD_BF16 0
#endif

// TODO: _FloatX are C standard and provided as extensions in gcc and clang

// Detect int128
#if !SCN_DISABLE_TYPE_INT128 || !SCN_DISABLE_TYPE_UINT128

#if (SCN_GCC || SCN_CLANG) && defined(__SIZEOF_INT128__) && \
    !SCN_STDLIB_MS_STL  // opts out of clang-cl
#define SCN_HAS_INT128 1
#endif

#endif

#ifndef SCN_HAS_INT128
#define SCN_HAS_INT128 0
#endif

/////////////////////////////////////////////////////////////////
// Helper macros
/////////////////////////////////////////////////////////////////

#define SCN_STRINGIFY_APPLY(x) #x
#define SCN_STRINGIFY(x)       SCN_STRINGIFY_APPLY(x)
// SCN_CONSTEVAL
#if SCN_HAS_CONSTEVAL
#define SCN_CONSTEVAL consteval
#else
#define SCN_CONSTEVAL /*consteval*/ constexpr
#endif

// SCN_NODISCARD
#if SCN_HAS_NODISCARD
#define SCN_NODISCARD [[nodiscard]]
#else
#define SCN_NODISCARD /*nodiscard*/
#endif

// SCN_MAYBE_UNUSED
#if SCN_HAS_MAYBE_UNUSED
#define SCN_MAYBE_UNUSED [[maybe_unused]]
#else
#define SCN_MAYBE_UNUSED /*maybe_unused*/
#endif

// SCN_DELETE(reason): `= delete("reason")`, if supported.
// Clang defines __cpp_deleted_function in older modes too,
// but warns about using it there with -Wpedantic.
#if defined(__cpp_deleted_function) && __cpp_deleted_function >= 202403L && \
    SCN_STD > SCN_STD_23
#define SCN_DELETE(reason) delete (reason)
#else
#define SCN_DELETE(reason) delete
#endif

// SCN_NO_UNIQUE_ADDRESS
#if SCN_HAS_NO_UNIQUE_ADDRESS_STD
#define SCN_NO_UNIQUE_ADDRESS [[no_unique_address]]
#elif SCN_HAS_NO_UNIQUE_ADDRESS_MSVC
#define SCN_NO_UNIQUE_ADDRESS [[msvc::no_unique_address]]
#else
#define SCN_NO_UNIQUE_ADDRESS /*no_unique_address*/
#endif

// SCN_FALLTHROUGH
#if SCN_HAS_FALLTHROUGH_CPPATTRIBUTE
#define SCN_FALLTHROUGH [[fallthrough]]
#elif SCN_HAS_FALLTHROUGH_CPPGNUATTRIBUTE
#define SCN_FALLTHROUGH [[gnu::fallthrough]]
#elif SCN_HAS_FALLTHROUGH_CPPCLANGATTRIBUTE
#define SCN_FALLTHROUGH [[clang::fallthrough]]
#elif SCN_HAS_FALLTHROUGH_GCCATTRIBUTE
#define SCN_FALLTHROUGH __attribute__((fallthrough))
#else
#define SCN_FALLTHROUGH    \
    do { /* fallthrough */ \
    } while (false)
#endif

// SCN_TRIVIAL_ABI
#if SCN_HAS_TRIVIAL_ABI && SCN_USE_TRIVIAL_ABI
#define SCN_TRIVIAL_ABI [[clang::trivial_abi]]
#else
#define SCN_TRIVIAL_ABI /*trivial_abi*/
#endif

// SCN_IMPLICIT
#if SCN_HAS_CONDITIONAL_EXPLICIT
#define SCN_IMPLICIT explicit(false)
#else
#define SCN_IMPLICIT /*implicit*/
#endif

#if SCN_GCC || SCN_CLANG
#define SCN_FORCE_INLINE __attribute__((always_inline))
#elif SCN_MSVC
#define SCN_FORCE_INLINE __forceinline
#else
#define SCN_FORCE_INLINE inline
#endif

// SCN_LIKELY & SCN_UNLIKELY
#if SCN_HAS_BUILTIN_EXPECT
#define SCN_LIKELY(x)   __builtin_expect(!!(x), 1)
#define SCN_UNLIKELY(x) __builtin_expect(!!(x), 0)
#else
#define SCN_LIKELY(x)   (x)
#define SCN_UNLIKELY(x) (x)
#endif

// SCN_LIKELY_ATTR & SCN_UNLIKELY_ATTR
#if SCN_HAS_LIKELY_ATTR
#define SCN_LIKELY_ATTR   [[likely]]
#define SCN_UNLIKELY_ATTR [[unlikely]]
#else
#define SCN_LIKELY_ATTR   /* likely */
#define SCN_UNLIKELY_ATTR /* unlikely */
#endif

// SCN_ASSUME
// Never evaluates `x`. Without a builtin that leaves `x` unevaluated, it's a
// no-op. Use it only for simple conditions on scalar variables. With GCC, an
// assumption that calls a member function (like `has_value()`) keeps the
// object in memory, which can slow down the surrounding code.
#if SCN_HAS_ASSUME
#define SCN_ASSUME(x) __assume(x)
#elif SCN_HAS_BUILTIN_ASSUME
#define SCN_ASSUME(x) __builtin_assume(x)
#elif SCN_GCC >= SCN_COMPILER(13, 0, 0)
#define SCN_ASSUME(x) __attribute__((assume(x)))
#else
#define SCN_ASSUME(x) SCN_UNUSED(x)
#endif

// SCN_UNREACHABLE
// Asserts in debug builds, except on GCC 7 and 8, which reject an assert in a
// constexpr function even when it's not reached:
// https://gcc.gnu.org/bugzilla/show_bug.cgi?id=86678
#if SCN_HAS_BUILTIN_UNREACHABLE
#define SCN_UNREACHABLE_IMPL __builtin_unreachable()
#else
#define SCN_UNREACHABLE_IMPL SCN_ASSUME(0)
#endif
#if SCN_GCC && SCN_GCC < SCN_COMPILER(9, 0, 0)
#define SCN_UNREACHABLE SCN_UNREACHABLE_IMPL
#else
#define SCN_UNREACHABLE \
    (SCN_ASSERT_IMPL(false, "Unreachable"), SCN_UNREACHABLE_IMPL)
#endif

// SCN_ASSUME_ALIGNED
#if SCN_HAS_BUILTIN_ASSUME_ALIGNED
#define SCN_ASSUME_ALIGNED(x, n) __builtin_assume_aligned(x, n)
#elif SCN_HAS_ASSUME_ALIGNED
#define SCN_ASSUME_ALIGNED(x, n) __assume_aligned(x, n)
#else
#define SCN_ASSUME_ALIGNED(x, n)                                      \
    ([&](auto* p) noexcept -> decltype(p) {                           \
        if ((reinterpret_cast<std::uintptr_t>(p) & ((n) - 1)) == 0) { \
            return p;                                                 \
        }                                                             \
        else {                                                        \
            SCN_UNREACHABLE;                                          \
        }                                                             \
    }(x))
#endif

#define SCN_UNUSED(x) (void)sizeof(x)

#include <cassert>

// SCN_ASSERT
// Not an assumption in release builds. Making it an assumption showed no
// measurable speedup, and a violated condition would be undefined behavior.
// `!!` makes `sizeof` accept bit-fields.
#ifdef NDEBUG
#define SCN_ASSERT_IMPL(cond, msg) SCN_UNUSED(!!(cond))
#else
#define SCN_ASSERT_IMPL(cond, msg) assert((cond) && msg)
#endif

#define SCN_ASSERT(cond) SCN_ASSERT_IMPL(cond, "Invariant violation")
#define SCN_EXPECT(cond) SCN_ASSERT_IMPL(cond, "Precondition violation")
#define SCN_ENSURE(cond) SCN_ASSERT_IMPL(cond, "Postcondition violation")

// `decltype((x))` and not `decltype(x)`, to keep the constness of `x`,
// when it's a member accessed in a const member function
#define SCN_MOVE(x) \
    static_cast<    \
        typename ::scn::detail::remove_reference<decltype((x))>::type&&>(x)
#define SCN_FWD(x)          static_cast<decltype(x)&&>(x)
#define SCN_DECLVAL(...)    static_cast<__VA_ARGS__ (*)()>(nullptr)()

#define SCN_BEGIN_NAMESPACE inline namespace v4 {
#define SCN_END_NAMESPACE   }

// Header generated by CMake.
// Without CMake, only static builds are supported.
#if __has_include(<scn/export.h>)
#include <scn/export.h>
#elif !defined(SCN_EXPORT_HEADER_EXPORT)
#define SCN_EXPORT_HEADER_EXPORT
#endif

// __attribute__((visibility("default"))) or equivalent
#define SCN_PUBLIC SCN_EXPORT_HEADER_EXPORT
