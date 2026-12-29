/*
 * Copyright (c) 2026 Vladislav Semykin <vladislav.semykin@gmail.com>
 *
 *
 * SPDX-License-Identifier: MIT
 *
 * Permission is hereby granted, free of
 * charge, to any person obtaining a copy
 * of this software and associated
 * documentation files (the "Software"), to deal
 * in the Software without
 * restriction, including without limitation the rights
 * to use, copy,
 * modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the
 * Software, and to permit persons to whom the Software is
 * furnished to do
 * so, subject to the following conditions:
 *
 * The above copyright notice
 * and this permission notice shall be included in
 * all copies or substantial
 * portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT
 * WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO
 * THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND
 * NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE
 * LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF
 * CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH
 * THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

/**
 * @file LumexExport.hpp
 * @brief Export and linkage macros of LumexLib: `LUMEX_API`,
 * `LUMEX_PUBLIC_API`, `LUMEX_PUBLIC_C_API`, `LUMEX_UTILITY_API`,
 * `LUMEX_HAZARD_POINTER_API`, `LUMEX_CONTRACTS_API`, `LUMEX_FRAMING_API`,
 * `LUMEX_INTERPROCESS_API`, `LUMEX_PROTOCOL_API`,
 * `LUMEX_EXTERN_C_BEGIN` and `LUMEX_EXTERN_C_END`.
 * @details On Windows, configure with `LUMEX_BUILD_SHARED_LIBS=OFF` for a
 * static package. The CMake targets set `LUMEX_STATIC` for the libraries and
 * their consumers. When linking the archives manually, define this macro
 * before the first Lumex header in every translation unit. It removes the
 * DLL attributes and preserves C linkage. Link process-wide state such as
 * the hazard pointer engine into one binary only.
 *
 * `LUMEX_API` marks a class or function of a shared library: on
 * Windows it is `dllexport` while `LUMEX_EXPORTS` is defined and `dllimport`
 * otherwise, elsewhere it gives default visibility while `LUMEX_EXPORTS` is
 * defined and is empty otherwise. `LUMEX_PUBLIC_API` and `LUMEX_PUBLIC_C_API`
 * (the latter with C linkage) export unconditionally in a source file that
 * defines `LUMEX_IMPLEMENTATION` before its includes, and equal `LUMEX_API`
 * everywhere else. `LUMEX_UTILITY_API` exports only from the utility library
 * itself (`LumexCore_utility_EXPORTS` defined), so classes with out-of-line
 * static data members are not exported again by every library that includes
 * their header. `LUMEX_HAZARD_POINTER_API` marks the free functions of the
 * hazard pointer library (`LumexCore_hazard_pointer_EXPORTS`) the same way,
 * `LUMEX_CONTRACTS_API` the free functions of the contracts library
 * (`LumexCore_contracts_EXPORTS`), `LUMEX_FRAMING_API` the error category
 * of the framing library (`LumexCore_framing_EXPORTS`),
 * `LUMEX_INTERPROCESS_API` the inter-process lock of the interprocess library
 * (`LumexCore_interprocess_EXPORTS`), and `LUMEX_PROTOCOL_API` the error
 * category of the protocol library (`LumexCore_protocol_EXPORTS`). The string
 * views are header-only and have no export macro.
 * `LUMEX_EXTERN_C_BEGIN` and `LUMEX_EXTERN_C_END` open and close an `extern
 * "C"` block when compiled as C++.
 */
#ifndef LUMEX_EXPORT_HPP
#define LUMEX_EXPORT_HPP

#ifdef __cplusplus
#define LUMEX_EXTERN_C_BEGIN                                                  \
  extern "C"                                                                  \
  {
#define LUMEX_EXTERN_C_END }
#else
#define LUMEX_EXTERN_C_BEGIN
#define LUMEX_EXTERN_C_END
#endif

#if defined(LUMEX_STATIC)
#define LUMEX_API
#define LUMEX_UTILITY_API
#define LUMEX_HAZARD_POINTER_API
#define LUMEX_CONTRACTS_API
#define LUMEX_INTERPROCESS_API
#define LUMEX_FRAMING_API
#define LUMEX_PROTOCOL_API
#define LUMEX_SERIAL_API
#else
#if defined(WIN32) || defined(_WIN32) || defined(__WIN32__) || defined(__NT__)
#ifdef _MSC_VER // MSVC compiler
#ifdef LUMEX_EXPORTS
#define LUMEX_API __declspec (dllexport)
#else
#define LUMEX_API __declspec (dllimport)
#endif
#else
// MinGW or other Windows compilers
#ifdef LUMEX_EXPORTS
#define LUMEX_API __attribute__ ((dllexport))
#else
#define LUMEX_API __attribute__ ((dllimport))
#endif
#endif
#else
// UNIX
#ifdef LUMEX_EXPORTS
#define LUMEX_API __attribute__ ((visibility ("default")))
#else
#define LUMEX_API
#endif
#endif

// Per-module export for LumexCore_utility. CMake defines <target>_EXPORTS when
// building a shared library, so the utility DLL exports these symbols while
// every other DLL/executable imports them. Unlike the generic LUMEX_API (which
// keys off LUMEX_EXPORTS, defined for ALL shared targets), this pins symbols
// to exactly one module so header-only classes with out-of-line static data
// members are not re-exported from every DLL that happens to include the
// header. __declspec exists only for Windows targets; ELF builds of the
// utility library give the same symbols default visibility instead.
#if defined(_WIN32) || defined(__CYGWIN__)
#if defined(LumexCore_utility_EXPORTS)
#define LUMEX_UTILITY_API __declspec (dllexport)
#else
#define LUMEX_UTILITY_API __declspec (dllimport)
#endif
#elif defined(LumexCore_utility_EXPORTS)
#define LUMEX_UTILITY_API __attribute__ ((visibility ("default")))
#else
#define LUMEX_UTILITY_API
#endif

// Per-module export for LumexCore_hazard_pointer, like LUMEX_UTILITY_API:
// the library exports its engine functions (free functions only), every other
// DLL that includes the headers imports them. One engine per process is a
// safety property of hazard pointers: a reader in one DLL and a reclaimer in
// another must see the same slots, so the engine state lives in this library
// only.
#if defined(_WIN32) || defined(__CYGWIN__)
#if defined(LumexCore_hazard_pointer_EXPORTS)
#define LUMEX_HAZARD_POINTER_API __declspec (dllexport)
#else
#define LUMEX_HAZARD_POINTER_API __declspec (dllimport)
#endif
#elif defined(LumexCore_hazard_pointer_EXPORTS)
#define LUMEX_HAZARD_POINTER_API __attribute__ ((visibility ("default")))
#else
#define LUMEX_HAZARD_POINTER_API
#endif

// Per-module export for LumexCore_contracts, like LUMEX_HAZARD_POINTER_API:
// the library exports the free functions of the violation handler (the handler
// slot and the default handler), every other DLL that includes the headers
// imports them. The handler is one per process, so its state lives in this
// library only.
#if defined(_WIN32) || defined(__CYGWIN__)
#if defined(LumexCore_contracts_EXPORTS)
#define LUMEX_CONTRACTS_API __declspec (dllexport)
#else
#define LUMEX_CONTRACTS_API __declspec (dllimport)
#endif
#elif defined(LumexCore_contracts_EXPORTS)
#define LUMEX_CONTRACTS_API __attribute__ ((visibility ("default")))
#else
#define LUMEX_CONTRACTS_API
#endif

// Per-module export for LumexCore_interprocess, like LUMEX_CONTRACTS_API: the
// library exports the class interprocess_lock, every other DLL that includes
// the header imports it. The lock owns an operating-system handle, so it is
// compiled into one library only.
#if defined(_WIN32) || defined(__CYGWIN__)
#if defined(LumexCore_interprocess_EXPORTS)
#define LUMEX_INTERPROCESS_API __declspec (dllexport)
#else
#define LUMEX_INTERPROCESS_API __declspec (dllimport)
#endif
#elif defined(LumexCore_interprocess_EXPORTS)
#define LUMEX_INTERPROCESS_API __attribute__ ((visibility ("default")))
#else
#define LUMEX_INTERPROCESS_API
#endif

// Per-module export for LumexCore_framing, like LUMEX_CONTRACTS_API: the
// library exports the error category of the frame codecs, every other DLL that
// includes the headers imports it. A std::error_category is compared by
// address, so an error code made in one DLL equals the enumerator in another
// only while the category object lives in this library alone.
#if defined(_WIN32) || defined(__CYGWIN__)
#if defined(LumexCore_framing_EXPORTS)
#define LUMEX_FRAMING_API __declspec (dllexport)
#else
#define LUMEX_FRAMING_API __declspec (dllimport)
#endif
#elif defined(LumexCore_framing_EXPORTS)
#define LUMEX_FRAMING_API __attribute__ ((visibility ("default")))
#else
#define LUMEX_FRAMING_API
#endif

// Per-module export for LumexCore_protocol, like LUMEX_FRAMING_API: the
// library exports the error category of the protocol layer, every other DLL
// that includes the headers imports it (one category object per process).
#if defined(_WIN32) || defined(__CYGWIN__)
#if defined(LumexCore_protocol_EXPORTS)
#define LUMEX_PROTOCOL_API __declspec (dllexport)
#else
#define LUMEX_PROTOCOL_API __declspec (dllimport)
#endif
#elif defined(LumexCore_protocol_EXPORTS)
#define LUMEX_PROTOCOL_API __attribute__ ((visibility ("default")))
#else
#define LUMEX_PROTOCOL_API
#endif

// Per-module export for LumexApplied_serial, like LUMEX_FRAMING_API: the
// internal API that the transport library (a different, static library)
// calls, the bounded open of a port and the close of its handle.
#if defined(_WIN32) || defined(__CYGWIN__)
#if defined(LumexApplied_serial_EXPORTS)
#define LUMEX_SERIAL_API __declspec (dllexport)
#else
#define LUMEX_SERIAL_API __declspec (dllimport)
#endif
#elif defined(LumexApplied_serial_EXPORTS)
#define LUMEX_SERIAL_API __attribute__ ((visibility ("default")))
#else
#define LUMEX_SERIAL_API
#endif

#endif // !LUMEX_STATIC

#if defined(LUMEX_IMPLEMENTATION) && !defined(LUMEX_STATIC)
#if defined(WIN32) || defined(_WIN32) || defined(__WIN32__)                   \
    || defined(__NT__) && defined(_MSC_VER)
// Force C linkage for compatibility with legacy applications
#define LUMEX_PUBLIC_C_API extern "C" __declspec (dllexport)
#define LUMEX_PUBLIC_API __declspec (dllexport)
#elif defined(_WIN32)
#define LUMEX_PUBLIC_C_API extern "C" __attribute__ ((dllexport))
#define LUMEX_PUBLIC_API __attribute__ ((dllexport))
#else
#define LUMEX_PUBLIC_C_API extern "C" __attribute__ ((visibility ("default")))
#define LUMEX_PUBLIC_API __attribute__ ((visibility ("default")))
#endif
#else
/// Macros for marking functions that should be available from outside.
#define LUMEX_PUBLIC_C_API extern "C" LUMEX_API
#define LUMEX_PUBLIC_API LUMEX_API
#endif

#endif // !LUMEX_EXPORT_HPP
