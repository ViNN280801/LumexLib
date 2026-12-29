/*
 * Copyright (c) 2026 Vladislav Semykin <vladislav.semykin@gmail.com>
 *
 * SPDX-License-Identifier: MIT
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to
 * deal in the Software without restriction, including without limitation the
 * rights to use, copy, modify, merge, publish, distribute, sublicense, and/or
 * sell copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
 * FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS
 * IN THE SOFTWARE.
 */

/**
 * @file LumexLogger.hpp
 * @brief The file logger of the `lumex::logger` module: the `LumexLogger`
 * singleton, its level and configuration types, and the `LOGGER_LOG_*` and
 * `LUMEX_LOG_*` macros.
 * @details The logger writes to a log file next to the executable and is
 * enabled only while its trigger file (`enable_logs` by default) exists; the
 * contents of the trigger file set the level and the other options, in the
 * format chosen by `LumexLoggerConfigFormat.hpp`. Besides the class, the
 * header declares `LogLevel`, `FunctionNameMode`, `logger_config_t`,
 * `log_entry_t`, `logger_stringify()` and `logger_stringify_checked()`.
 *
 * A logging macro does nothing when its level is disabled; otherwise it
 * prefixes the message with the calling function (as `FunctionNameMode`
 * selects) and the thread id. `LOGGER_LOG_*` is the generic layer and
 * `LUMEX_LOG_*` forwards to it under the library's prefix. The header also
 * defines its own `LOGGER_OS_*`, `LOGGER_ARCH_*` and `LOGGER_FUNCTION_NAME`
 * macros, and `MAX_PATH` or `PATH_MAX` when the platform headers have not. The
 * module is independent of `lumex::logging` (`LumexLogging`).
 */
#ifndef LUMEX_APPLIED_LOGGER_LOGGER_HPP
#define LUMEX_APPLIED_LOGGER_LOGGER_HPP

#include "lumex/LumexExport.hpp"

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <ctime>
#include <deque>
#include <fstream>
#include <initializer_list>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <type_traits>
#include <unordered_set>
#include <utility>
#include <vector>

#include "lumex/core/utility/assert/LumexAssert.hpp"
#include "lumex/core/utility/attr/LumexAttributes.hpp"
#include "lumex/core/utility/compiler/LumexCheckFeatures.hpp"
#include "lumex/core/utility/macros/LumexConstantMacros.hpp"
#include "lumex/core/utility/macros/LumexKeywords.hpp"
#include "lumex/core/utility/macros/LumexMacros.hpp"
#include "lumex/core/utility/traits/LumexTypeTraits.hpp"
// ============= OS Detection Macros =============
// Cross-platform OS macros for detecting operating systems
// Compatible with MSVC, GCC, and Clang compilers

// Reset all OS macros first
#undef LOGGER_OS_WINDOWS
#undef LOGGER_OS_LINUX
#undef LOGGER_OS_MAC
#undef LOGGER_OS_UNIX
#undef LOGGER_OS_UNKNOWN

// Windows (32-bit and 64-bit)
#if defined(WIN32) || defined(_WIN32) || defined(__WIN32__) || defined(__NT__)
#define LOGGER_OS_WINDOWS 1
#if defined(_WIN64) || defined(__WIN64__)
#define LOGGER_OS_WINDOWS_64 1
#else
#define LOGGER_OS_WINDOWS_32 1
#endif
// Apple Platforms
#elif defined(__APPLE__)
#include <TargetConditionals.h>
#if TARGET_OS_MAC
#define LOGGER_OS_MAC 1
#define LOGGER_OS_MACOS 1
#endif
#define LOGGER_OS_APPLE 1
// Linux
#elif defined(__linux__) || defined(linux) || defined(__linux)
#define LOGGER_OS_LINUX 1
// Generic Unix
#elif defined(__unix__) || defined(__unix) || defined(unix)
#define LOGGER_OS_UNIX 1
// Unknown OS
#else
#define LOGGER_OS_UNKNOWN 1
#endif

// Architecture Helpers
#if defined(_M_X64) || defined(__x86_64__) || defined(__x86_64)               \
    || defined(__amd64__) || defined(__amd64)
#define LOGGER_ARCH_X64 1
#define LOGGER_ARCH_64BIT 1
#elif defined(_M_IX86) || defined(__i386__) || defined(__i386) || defined(i386)
#define LOGGER_ARCH_X86 1
#define LOGGER_ARCH_32BIT 1
#elif defined(_M_ARM64) || defined(__aarch64__)
#define LOGGER_ARCH_ARM64 1
#define LOGGER_ARCH_64BIT 1
#elif defined(_M_ARM) || defined(__arm__) || defined(__arm)
#define LOGGER_ARCH_ARM 1
#define LOGGER_ARCH_32BIT 1
#endif

// Convenience macros for common checks: constants 1 or 0, usable in `#if`
// and in code (see LUMEX_OS_IS_*() in LumexCheckOS.hpp).
#if defined(LOGGER_OS_WINDOWS)
#define LOGGER_OS_IS_WINDOWS() 1
#else
#define LOGGER_OS_IS_WINDOWS() 0
#endif
#if defined(LOGGER_OS_LINUX)
#define LOGGER_OS_IS_LINUX() 1
#else
#define LOGGER_OS_IS_LINUX() 0
#endif
#if defined(LOGGER_OS_MAC) || defined(LOGGER_OS_MACOS)
#define LOGGER_OS_IS_MACOS() 1
#else
#define LOGGER_OS_IS_MACOS() 0
#endif
#if defined(LOGGER_OS_APPLE)
#define LOGGER_OS_IS_APPLE() 1
#else
#define LOGGER_OS_IS_APPLE() 0
#endif
#if defined(LOGGER_OS_UNIX) || defined(LOGGER_OS_LINUX)                       \
    || defined(LOGGER_OS_APPLE)
#define LOGGER_OS_IS_UNIX() 1
#else
#define LOGGER_OS_IS_UNIX() 0
#endif

// File separator and path constants
#ifdef LOGGER_OS_WINDOWS
#define LOGGER_FILE_SEPARATOR '\\'
#ifndef MAX_PATH
#define MAX_PATH 260
#endif
#define LOGGER_MAX_PATH MAX_PATH
#else
#define LOGGER_FILE_SEPARATOR '/'
#ifndef PATH_MAX
#define PATH_MAX 4096
#endif
#define LOGGER_MAX_PATH PATH_MAX
#endif

// ============= Function Name Macros =============

// Chosen by compiler, not by target: __FUNCSIG__ exists only in MSVC and
// clang-cl, so MinGW (GCC on Windows) takes __PRETTY_FUNCTION__.
#define LOGGER_FUNCTION_NAME LUMEX_FUNCTION_NAME

// Short function name (just function name without signature) - standard
// __func__ (C99/C++11)
#define LOGGER_FUNCTION_NAME_SHORT __func__

#define LOGGER_ALIGNMENT_LOGGER_CONFIG 128
#define LOGGER_ALIGNMENT_LOG_ENTRY 64

namespace lumex // NOLINT(modernize-concat-nested-namespaces)
{
namespace applied
{
/**
 * @brief Universal file logger.
 * @details All symbols below live in this namespace instead of the global
 * namespace specifically to avoid name collisions in a shared library consumed
 * by many projects (see e.g. `logger_stringify`, which would otherwise be a
 * dangerously generic global name).
 */
namespace logger
{
namespace logger
{
// ============= Stringify Function =============

// Streamability checks: lumex::core::utility::traits::stream (plain
// `os << value`, no stringify extras).

// Stringify implementation variants
#if LUMEX_HAS_CONCEPTS

// C++20+ concepts version
template <lumex::core::utility::traits::stream::AllStreamable... Args>
inline std::string
logger_stringify (Args &&...args)
{
  LUMEX_CONSTEXPR_IF (sizeof...(args) == 0) { return ""; }
  else
  {
    std::ostringstream oss;
    ((oss << std::forward<Args> (args)), ...);
    return oss.str ();
  }
}

#elif __cplusplus >= 201703L

// C++17 version with fold expressions and if constexpr
template <typename... Args>
inline std::string
logger_stringify (Args &&...args)
{
  LUMEX_STATIC_ASSERT_MSG (
      lumex::core::utility::traits::stream::all_ostreamable_v<Args...>,
      "All arguments must be streamable");

  LUMEX_CONSTEXPR_IF (sizeof...(args) == 0) { return ""; }
  else
  {
    std::ostringstream oss;
    ((oss << std::forward<Args> (args)), ...);
    return oss.str ();
  }
}

#elif __cplusplus >= 201402L

// C++14 version with variable templates
template <typename... Args>
inline std::string
logger_stringify (Args &&...args)
{
  LUMEX_STATIC_ASSERT_MSG (
      lumex::core::utility::traits::stream::all_ostreamable_v<Args...>,
      "All arguments must be streamable");

  if ((sizeof...(args) == 0) ? true : false)
    return "";

  std::ostringstream oss;
  (void)std::initializer_list<int>{ (oss << std::forward<Args> (args), 0)... };
  return oss.str ();
}

#else

// C++11 version
template <typename... Args>
inline std::string
logger_stringify (Args &&...args)
{
  LUMEX_STATIC_ASSERT_MSG (
      lumex::core::utility::traits::stream::all_ostreamable<Args...>::value,
      "All arguments must be streamable");

  if ((sizeof...(args) == 0) ? true : false)
    return "";

  std::ostringstream oss;
  (void)std::initializer_list<int>{ (oss << std::forward<Args> (args), 0)... };
  return oss.str ();
}

#endif

// Helper function for empty case optimization
inline std::string
logger_stringify () LUMEX_NOEXCEPT
{
  return {};
}

namespace detail
{
// Check both the forwarded arguments and the decayed types required by
// logger_stringify. An inserter can accept an rvalue and reject an lvalue.
template <typename, typename... Args> struct can_insert_t : std::false_type
{
};

template <typename... Args>
struct can_insert_t<lumex::core::utility::traits::meta::void_t<
                        decltype (std::declval<std::ostringstream &> ()
                                  << std::declval<Args> ())...>,
                    Args...>
    : lumex::core::utility::traits::stream::all_ostreamable<Args...>
{
};
} // namespace detail

/**
 * @brief Calls `logger_stringify` for streamable arguments.
 * @details Participates in overload resolution when every decayed type
 * supports ordinary stream insertion and the forwarded arguments can be
 * inserted into the string stream. Call `logger_stringify` directly for
 * specializations that handle otherwise unstreamable arguments.
 */
template <typename... Args>
inline typename std::enable_if<detail::can_insert_t<void, Args...>::value,
                               std::string>::type
logger_stringify_checked (Args &&...args)
{
  return ::lumex::applied::logger::logger::logger_stringify<Args...> (
      std::forward<Args> (args)...);
}

/**
 * @brief Log levels that classify messages by severity.
 *
 * Log levels filter messages by severity.
 * From LEVEL_TRACE (most verbose) to LEVEL_FATAL (critical error).
 */
enum class LogLevel : uint8_t
{
  LEVEL_TRACE = 0,   ///< Detailed debug information
  LEVEL_DEBUG = 1,   ///< Debug information
  LEVEL_INFO = 2,    ///< General information
  LEVEL_SUCCESS = 3, ///< Successful completion
  LEVEL_WARNING = 4, ///< Warnings
  LEVEL_ERROR = 5,   ///< Errors
  LEVEL_FATAL = 6    ///< Critical errors
};

/**
 * @brief Formats a function name from __FUNCSIG__/__PRETTY_FUNCTION__,
 * stripping the return type and arguments.
 * @param prettyFunc String from LOGGER_FUNCTION_NAME (__FUNCSIG__ or
 * __PRETTY_FUNCTION__).
 * @return String of the form ClassName::methodName() or functionName().
 *
 * Examples:
 * IN:  "class nlohmann::json __cdecl SomeNamespace::SomeClass::getState()"
 * OUT: "SomeNamespace::SomeClass::getState()"
 * IN:  "bool __cdecl lumex::applied::Something::WriteData(class ... &)"
 * OUT: "lumex::applied::Something::WriteData()"
 */
inline std::string
logger_format_function_name_clean (char const *prettyFunc) LUMEX_NOEXCEPT
{
  if (prettyFunc == nullptr)
    return "";

  std::string func (prettyFunc);
  if (func.empty ())
    return "";

  // Drop arguments (everything after the first '(')
  std::size_t openParen = func.find ('(');
  if (openParen != std::string::npos)
    func = func.substr (0, openParen);

  // Last space ends the return type (and, on MSVC, the calling convention):
  // MSVC "bool __cdecl Class::method" / "int __cdecl compute", GCC "void
  // Class::method" / "void compute". Searching the whole string (not just up
  // to the last "::") also fixes free functions (no "::" at all), which
  // previously short-circuited and returned the return type too.
  std::size_t lastSpace = func.rfind (' ');
  if (lastSpace != std::string::npos)
    func = func.substr (lastSpace + 1);

  return func + "()";
}

/**
 * @brief How the function name is shown in logs.
 */
enum class FunctionNameMode : uint8_t
{
  NONE = 0,  ///< Do not show the function name
  SHORT = 1, ///< Show the short name (__func__)
  FULL = 2,  ///< Full signature (__FUNCSIG__/__PRETTY_FUNCTION__)
  NORMAL = 3 ///< ClassName::methodName() without return type or arguments
};

#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable : 4324) // structure was padded due to alignment
                                // specifier (intentional)
#endif
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wpadded"
#endif
// Only the logger DLL owns the storage for the two configuration constants.
// Other DLLs also define LUMEX_EXPORTS, but must import these members.
#if defined(_WIN32) && !defined(LUMEX_STATIC)
#if defined(LumexApplied_logger_EXPORTS)
#define LUMEX_LOGGER_DATA_API __declspec (dllexport)
#else
#define LUMEX_LOGGER_DATA_API __declspec (dllimport)
#endif
#else
#define LUMEX_LOGGER_DATA_API
#endif

/**
 * @brief Logger configuration read from the enable_logs file.
 *
 * Holds every logger setting that can be specified
 * in the config file. Type-safe and extensible.
 */
struct alignas (LOGGER_ALIGNMENT_LOGGER_CONFIG) logger_config_t
{
  // NOLINTBEGIN(misc-non-private-member-variables-in-classes)
  /// Larger types first (8+ bytes)
  /// ~40 bytes
  std::unordered_set<std::string>
      preset_components; ///< Preset component set (empty = preset
                         ///< disabled)
  // The two constants are plain `static const` members defined in
  // LumexLogger.cpp, not LUMEX_CONST_NUM: from C++17 that makes them inline
  // variables, which Clang does not emit from a library built at C++17, so a
  // C++11 / C++14 consumer that binds them to a reference (EXPECT_EQ does)
  // would not link. An ordinary definition exists in every standard.
  /// 8 bytes
  LUMEX_LOGGER_DATA_API static std::size_t const kBufferSize
      = 100; ///< Log buffer size (default 100 entries)
  std::size_t buffer_size
      = kBufferSize; ///< Log buffer size (default 100 entries)

  /// Then medium types (2-4 bytes)
  LUMEX_LOGGER_DATA_API static short const kMaxStackTraceFrames
      = 16; ///< Maximum stack-trace frames (default 16)
  short stack_trace_max_frames = kMaxStackTraceFrames; ///< Maximum stack-trace
                                                       ///< frames (default 16)

  /// Then small types (1 byte), grouped together
  LogLevel log_level = LogLevel::LEVEL_INFO; ///< Minimum log level
  FunctionNameMode func_name_mode
      = FunctionNameMode::FULL;      ///< Function-name display mode
  bool use_timestamped_logs = false; ///< Whether to use timestamped logs
  bool show_stack_trace = false; ///< Whether to show a stack trace (default
                                 ///< false, but true for WARNING/ERROR)
  bool create_hint_file = true;  ///< Whether to create the developer hint
                                 ///< file (default true)
  bool buffering_enabled
      = false; ///< Whether log buffering is enabled (default false)
  bool buffering_trigger_configured
      = false; ///< Whether BUFFERING_TRIGGER is set (if true, flush only on
               ///< level, not on exit)
  LogLevel buffering_trigger_level
      = LogLevel::LEVEL_WARNING; ///< Minimum level that
                                 ///< flushes the buffer (TRACE..FATAL)
  bool describe_frame = false;   ///< Enable tree-shaped frame decoding in
                                 ///< logs (DESCRIBE_FRAME=true|1|yes)
  /// + 2 bytes padding to align to 8 bytes
  // NOLINTEND(misc-non-private-member-variables-in-classes)

  /**
   * @brief Default constructor with default settings.
   */
  logger_config_t () = default;

  /**
   * @brief Constructor with explicit parameters.
   * @param level Log level.
   * @param funcMode Function-name display mode.
   * @param timestamped Whether to use timestamped logs.
   * @param stackTrace Whether to show a stack trace.
   * @param maxFrames Maximum number of stack-trace frames.
   * @param hintFile Whether to create the hint helper file.
   * @param preset Preset component set.
   */
  logger_config_t (LogLevel level, FunctionNameMode funcMode, bool timestamped,
                   bool stackTrace = false,
                   short maxFrames = kMaxStackTraceFrames,
                   bool hintFile = true,
                   std::unordered_set<std::string> const &preset
                   = std::unordered_set<std::string>{}) LUMEX_NOEXCEPT
      : preset_components (preset),
        stack_trace_max_frames (maxFrames),
        log_level (level),
        func_name_mode (funcMode),
        use_timestamped_logs (timestamped),
        show_stack_trace (stackTrace),
        create_hint_file (hintFile)
  {
  }
};

#undef LUMEX_LOGGER_DATA_API

/**
 * @brief Buffered log-record structure.
 *
 * Holds log records in a buffer before they are written to the file.
 * Holds everything needed for a later write.
 */
struct alignas (LOGGER_ALIGNMENT_LOG_ENTRY) log_entry_t
{
  // NOLINTBEGIN(misc-non-private-member-variables-in-classes)
  /// Large types (8+ bytes)
  std::string message;                             ///< Log message
  std::chrono::system_clock::time_point timestamp; ///< Record timestamp

  /// Small types (1 byte)
  LogLevel level; ///< Log level
  /// Padding: 7 bytes to align to 8 bytes
  // NOLINTEND(misc-non-private-member-variables-in-classes)

  /**
   * @brief Constructor with parameters.
   * @param level_ Log level.
   * @param message_ Log message.
   * @param timestamp_ Timestamp (defaults to now).
   */
#if LUMEX_FEATURE_STD_CONSTEXPR_STRING >= 201907L
  LUMEX_CONSTEXPR_CTOR
#endif
  log_entry_t (LogLevel level_, std::string message_,
               std::chrono::system_clock::time_point timestamp_
               = std::chrono::system_clock::now ()) LUMEX_NOEXCEPT
#if LUMEX_FEATURE_STD_CONSTEXPR_STRING >= 201907L                             \
    && LUMEX_HAS_STD_IS_CONSTANT_EVALUATED
      // GCC 13 rejects destruction of the moved-from parameter during
      // constant evaluation. Keep the ordinary move for runtime logging.
      : message (std::is_constant_evaluated () ? std::string (message_)
                                               : std::move (message_)),
#else
      : message (std::move (message_)),
#endif
        timestamp (timestamp_),
        level (level_)
  {
  }
};
#if defined(__clang__)
#pragma clang diagnostic pop
#endif
#if defined(_MSC_VER)
#pragma warning(pop)
#endif

static inline std::string
log_level_to_string (LogLevel level) LUMEX_NOEXCEPT
{
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wcovered-switch-default"
#endif
  switch (level)
    {
    case LogLevel::LEVEL_TRACE:
      return "LEVEL_TRACE";
    case LogLevel::LEVEL_DEBUG:
      return "LEVEL_DEBUG";
    case LogLevel::LEVEL_INFO:
      return "LEVEL_INFO";
    case LogLevel::LEVEL_SUCCESS:
      return "LEVEL_SUCCESS";
    case LogLevel::LEVEL_WARNING:
      return "LEVEL_WARNING";
    case LogLevel::LEVEL_ERROR:
      return "LEVEL_ERROR";
    case LogLevel::LEVEL_FATAL:
      return "LEVEL_FATAL";
    default:
      return "UNKNOWN";
    }
#if defined(__clang__)
#pragma clang diagnostic pop
#endif
}

/**
 * @brief Snapshot of configuration applied at start (flags without
 * public getters).
 * @note For diagnostics and trigger-file matrix tests.
 */
struct logger_applied_config_view_t
{
  bool use_timestamped_logs;         ///< TIMESTAMPED=...
  bool show_stack_trace_in_messages; ///< STACKTRACE=...
  short stack_trace_max_frames;      ///< STACKTRACE_FRAMES=...
  bool
      log_buffer_flush_level_configured; ///< whether BUFFERING_TRIGGER= is set
  LogLevel log_buffer_flush_trigger_level; ///< buffer-flush level on
                                           ///< BUFFERING_TRIGGER=
};

/**
 * @brief Singleton logger that writes messages to a file next to the
 * executable file.
 *
 * This class provides centralized file logging. The log file
 * is placed next to the executable (.exe, .dll, .so, .AppImage) or
 * library. The logger detects the executable path
 * and creates a log file next to it, overwriting it on every start
 * of the program.
 *
 * Features:
 * - Automatic detection of the executable path
 * - Support for Windows, Linux, and macOS
 * - Thread safety via mutexes
 * - Automatic formatting of time and log level
 * - Filtering by log level
 * - Conditional enable via a trigger file
 * - Log-level configuration from the trigger-file contents
 * - Timestamped logs in the Logger_logs/ directory
 *
 * Invariants:
 * - The log file is created only when the trigger file exists
 * (`kDefaultTriggerFileName`, "enable_logs", see `set_trigger_file_name`)
 * - Every write is protected by a mutex
 * - Log level cannot be below LEVEL_TRACE or above
 * LEVEL_FATAL
 * - Logging is disabled by default if the trigger file is missing
 * - Default log level: LEVEL_INFO
 * - Supported levels in the file: trace, debug, info, success, warning,
 * error, fatal (case-insensitive)
 * - Timestamped logs are created in Logger_logs/ with names
 * logger_DD.MM.YYYY-hh-mm-ss.log
 *
 * Run-time re-read of the trigger file:
 * - `log()` and `is_level_enabled()` check the trigger file at most once per
 * 2 s, before the level filter (one atomic load and a clock read on every
 * call; one thread checks, the others go on); `force_reread()` checks at once,
 * and a `trigger_file_watcher` checks from its own thread.
 * - A check compares the presence, modification time and size of the file
 * with the last check; when nothing changed, nothing changes in the logger.
 * - The file appeared: the logger reads it, opens the log as at start
 * (header included) and is enabled. The file changed: of the level, function
 * name mode, preset, buffering, stack trace and DESCRIBE_FRAME settings, the
 * ones whose value in the file changed since the last read are applied
 * (TIMESTAMPED and HINT take effect at the next open). The file disappeared:
 * the buffer is written as at exit, a closing block is written, the log is
 * closed (not deleted) and the logger is disabled.
 * - A file that cannot be opened (held by an editor or a virus scanner) or
 * a log that cannot be opened changes nothing; the next check tries again.
 * A file that cannot be parsed (half written, malformed) changes nothing
 * while logging is enabled and is read again at the next check; while
 * logging is disabled it enables logging with the defaults, as at start. A
 * file of size zero is the defaults in every format when it enables logging
 * (at start or when it appears); while logging is enabled it is taken for an
 * editor between truncating and rewriting the file, and changes nothing.
 * - An editor that saves through a temporary file (write it, delete the
 * trigger file, rename) can be caught in the gap: the check then sees the
 * file disappear and closes the log, and the next check opens a new one
 * (in plain mode the same name, truncated).
 * - A value set through the API (`set_log_level`, `enable_preset`, ...) stays
 * until the same setting changes in the trigger file: re-saving the value the
 * file had at the last read does not override it.
 * - Timestamped logs get a `_2`, `_3`, ... suffix when a log of the same
 * second exists.
 * - The singleton starts no thread of its own.
 *
 * Thread safety:
 * - Every operation is protected by an internal mutex; the flags read on the
 * fast path (`is_level_enabled`, `get_log_level`, ...) are atomic
 * - Concurrent calls are safe
 *
 * Exceptions:
 * - Constructor: may throw std::runtime_error if file creation fails
 * - Logging methods: may throw std::ios_base::failure on
 * write failure
 * - Observers: do not throw
 */
class LUMEX_API LumexLogger final
{
public:
  // Copy and assignment are forbidden for the singleton
  LumexLogger (LumexLogger const &) = delete;
  LumexLogger &operator= (LumexLogger const &) = delete;
  LumexLogger (LumexLogger &&) = delete;
  LumexLogger &operator= (LumexLogger &&) = delete;

  /**
   * @brief Returns the single logger instance (singleton).
   * @return Reference to the logger instance.
   * @note Thread-safe; creates the instance on first call.
   * @throws std::runtime_error if creating the log file fails.
   */
  static LumexLogger &get_instance ();

  /**
   * @brief Sets the minimum log level.
   * @param level New minimum log level.
   * @note Messages below this level are not written.
   * @note The level change callbacks are called with the new state (see
   * `add_level_change_callback`) before the function returns. Called from a
   * callback in the last of the 4 rounds of one change, it is ignored.
   */
  void set_log_level (LogLevel level) LUMEX_NOEXCEPT;

  /**
   * @brief Returns the current minimum log level.
   * @return Current minimum log level.
   * @note Does not throw.
   */
  LogLevel get_log_level () const LUMEX_NOEXCEPT;

  /**
   * @brief Writes a LEVEL_TRACE message.
   * @param args Message parts to write to the log.
   * @throws std::ios_base::failure if writing to the file fails.
   * @note Written only if the current log level is <= LEVEL_TRACE.
   */
  template <typename... Args>
  void
  trace (Args &&...args)
  {
    log (LogLevel::LEVEL_TRACE,
         logger_stringify (std::forward<Args> (args)...));
  }

  /**
   * @brief Writes a LEVEL_DEBUG message.
   * @param args Message parts to write to the log.
   * @throws std::ios_base::failure if writing to the file fails.
   * @note Written only if the current log level is <= LEVEL_DEBUG.
   */
  template <typename... Args>
  void
  debug (Args &&...args)
  {
    log (LogLevel::LEVEL_DEBUG,
         logger_stringify (std::forward<Args> (args)...));
  }

  /**
   * @brief Writes a LEVEL_INFO message.
   * @param args Message parts to write to the log.
   * @throws std::ios_base::failure if writing to the file fails.
   * @note Written only if the current log level is <= LEVEL_INFO.
   */
  template <typename... Args>
  void
  info (Args &&...args)
  {
    log (LogLevel::LEVEL_INFO,
         logger_stringify (std::forward<Args> (args)...));
  }

  /**
   * @brief Writes a LEVEL_SUCCESS message.
   * @param args Message parts to write to the log.
   * @throws std::ios_base::failure if writing to the file fails.
   * @note Written only if the current log level is <=
   * LEVEL_SUCCESS.
   */
  template <typename... Args>
  void
  success (Args &&...args)
  {
    log (LogLevel::LEVEL_SUCCESS,
         logger_stringify (std::forward<Args> (args)...));
  }

  /**
   * @brief Writes a LEVEL_WARNING message.
   * @param args Message parts to write to the log.
   * @throws std::ios_base::failure if writing to the file fails.
   * @note Written only if the current log level is <=
   * LEVEL_WARNING.
   */
  template <typename... Args>
  void
  warning (Args &&...args)
  {
    log (LogLevel::LEVEL_WARNING,
         logger_stringify (std::forward<Args> (args)...));
  }

  /**
   * @brief Writes a LEVEL_ERROR message.
   * @param args Message parts to write to the log.
   * @throws std::ios_base::failure if writing to the file fails.
   * @note Written only if the current log level is <= LEVEL_ERROR.
   */
  template <typename... Args>
  void
  error (Args &&...args)
  {
    log (LogLevel::LEVEL_ERROR,
         logger_stringify (std::forward<Args> (args)...));
  }

  /**
   * @brief Writes a LEVEL_FATAL message.
   * @param args Message parts to write to the log.
   * @throws std::ios_base::failure if writing to the file fails.
   * @note Written only if the current log level is <= LEVEL_FATAL.
   */
  template <typename... Args>
  void
  fatal (Args &&...args)
  {
    log (LogLevel::LEVEL_FATAL,
         logger_stringify (std::forward<Args> (args)...));
  }

  /**
   * @brief Writes a message at the given log level.
   * @param level Message log level.
   * @param message Message to write to the log.
   * @throws std::ios_base::failure if writing to the file fails.
   * @note Critical levels (WARNING/ERROR/FATAL, or BUFFERING_TRIGGER and
   * above) are written and flush the buffer unconditionally, from any
   * component, regardless of the preset. The preset filters only non-critical
   * levels.
   */
  void log (LogLevel level, std::string const &message);

  /**
   * @brief Checks whether the given log level is enabled.
   * @param level Log level to check.
   * @return true if the log level is enabled, false otherwise.
   * @note Does not throw.
   */
  bool is_level_enabled (LogLevel level) const LUMEX_NOEXCEPT;

  /**
   * @brief Checks whether tree-style frame parsing is enabled in logs
   * (DESCRIBE_FRAME).
   * @return true if DESCRIBE_FRAME=true|1|yes in the config, otherwise false.
   * @note Does not throw. Case-insensitive parsing of the value.
   */
  bool is_describe_frame_enabled () const LUMEX_NOEXCEPT;

  /**
   * @brief Checks whether logging is enabled at all.
   * @details If the trigger file (default `enable_logs`) exists next to
   * the executable (or library), logging is enabled. If
   * the file specifies a log level (trace, debug, info, success, warning,
   * error, fatal), that level is used; otherwise the default is info.
   * Case-insensitive parsing is supported.
   * @return true if logging is enabled, false otherwise.
   * @note Does not throw.
   */
  bool is_logging_enabled () const LUMEX_NOEXCEPT;

  /**
   * @brief Returns the function-name display mode used in logs.
   * @return Function-name display mode.
   * @note Does not throw.
   */
  FunctionNameMode get_function_name_mode () const LUMEX_NOEXCEPT;

  /**
   * @brief Checks whether the function name should be shown in logs.
   * @return true if the function name should be shown, false otherwise.
   * @note Does not throw.
   * @deprecated Use get_function_name_mode() instead.
   */
  LUMEX_ATTRIBUTE_DEPRECATED_MSG ("Use get_function_name_mode() instead, this "
                                  "method kept for backward compatibility")
  bool should_show_function_name () const LUMEX_NOEXCEPT;

  /**
   * @brief Returns the log-file path.
   * @return Log-file path as a string.
   * @note Does not throw.
   */
  std::string get_log_file_path () const LUMEX_NOEXCEPT;

  /**
   * @brief Prints a developer hint on how to use the logger.
   * @details Writes to stdout how to create the trigger file and example
   * configuration. Bilingual output: Russian and English. Useful when
   * logging does not work because the trigger file is missing or
   * the configuration is invalid.
   * @note Does not throw.
   */
  void print_logger_hint () const LUMEX_NOEXCEPT;

  /**
   * @brief Forces buffers to be flushed to the file.
   * @details When buffering is on, first writes the accumulated records
   * from `log_buffer` (same as a trigger-level flush), then flushes
   * the system buffer of `log_file`.
   * @throws std::ios_base::failure if flushing buffers fails.
   * @note Useful for critical messages that must be written
   * immediately.
   */
  void flush ();

  /**
   * @brief Enables log buffering.
   * @param bufferSize Buffer size (number of records to keep).
   * Default is logger_config_t::kBufferSize (100).
   * @note When buffering is on, logs are not written immediately; they are
   * kept in the buffer. On WARNING/ERROR/FATAL (or BUFFERING_TRIGGER and
   * above) or on flush(), buffered records are written to the file.
   * @note Thread-safe.
   */
  void enable_buffering (std::size_t bufferSize
                         = logger_config_t::kBufferSize) LUMEX_NOEXCEPT;

  /**
   * @brief Disables log buffering.
   * @note After buffering is disabled, every log is written immediately.
   *       If the buffer holds records, they are written before disable.
   * @throws std::ios_base::failure if writing the buffer fails.
   * @note Thread-safe.
   */
  void disable_buffering ();

  /**
   * @brief Sets the log-buffer size.
   * @param bufferSize New buffer size (record count).
   * @note If the new size is smaller than the current buffer, older records
   * are dropped.
   * @note Thread-safe.
   */
  void set_buffer_size (std::size_t bufferSize) LUMEX_NOEXCEPT;

  /**
   * @brief Checks whether buffering is enabled.
   * @return true if buffering is enabled, false otherwise.
   * @note Does not throw.
   */
  bool is_buffering_enabled () const LUMEX_NOEXCEPT;

  /**
   * @brief Returns the current buffer size.
   * @return Current buffer size (record count).
   * @note Does not throw.
   */
  std::size_t get_buffer_size () const LUMEX_NOEXCEPT;

  /**
   * @brief Enables filtering by component presets.
   * @param components Component set used for filtering (only these
   * components are logged).
   * @note If the preset is enabled, only messages from the listed
   * components are logged. Component format in the message: "[ComponentName]:
   * message" or
   * "[ComponentName] message"
   * @note Thread-safe.
   */
  void enable_preset (std::unordered_set<std::string> const &components)
      LUMEX_NOEXCEPT;

  /**
   * @brief Disables preset filtering.
   * @note After disable, every message is logged regardless of component.
   * @note Thread-safe.
   */
  void disable_preset () LUMEX_NOEXCEPT;

  /**
   * @brief Sets the component set for the preset.
   * @param components Component set used for filtering.
   * @note Automatically enables the preset if it was disabled.
   * @note Thread-safe.
   */
  void set_preset_components (
      std::unordered_set<std::string> const &components) LUMEX_NOEXCEPT;

  /**
   * @brief Checks whether preset filtering is enabled.
   * @return true if the preset is enabled, false otherwise.
   * @note Does not throw.
   */
  bool is_preset_enabled () const LUMEX_NOEXCEPT;

  /**
   * @brief Returns the current preset component set.
   * @return Preset component set (copy).
   * @note Does not throw.
   */
  std::unordered_set<std::string>
  get_preset_components () const LUMEX_NOEXCEPT;

  /**
   * @brief Sets the trigger-file name used to enable logging.
   * @param fileName Trigger-file name (for example, "enable_logs").
   * @note The trigger file must sit next to the executable.
   * @note The name takes effect at the next check of the trigger file (the
   * lazy check, `force_reread()` or a `trigger_file_watcher`): the file of
   * the new name is compared with the state seen at the last check and
   * applied when it differs.
   * @note Thread-safe.
   */
  void set_trigger_file_name (std::string const &fileName) LUMEX_NOEXCEPT;

  /**
   * @brief Reads logger configuration from an absolute enable/config path.
   * @param[in] enableFilePath Full path of the enable/config file.
   * @return Parsed logger_config_t, or defaults on most failures.
   * @throws std::runtime_error when LUMEX_LOGGER_CONFIG_FORMAT=YAML
   *         (LumexSettingsYAML is not implemented yet).
   * @note Exactly one reader is compiled in via LUMEX_LOGGER_CONFIG_FORMAT.
   *       The path extension is not inspected.
   * @note XML uses LumexXml and expects KEY elements below one `logger`
   *       document element.
   */
  static logger_config_t
  read_config_from_path (std::string const &enableFilePath);

  /**
   * @brief Returns the current trigger-file name.
   * @return Trigger-file name.
   * @note Does not throw.
   */
  std::string get_trigger_file_name () const LUMEX_NOEXCEPT;

  /**
   * @brief Returns the directory the trigger file is read from (and the log
   * is written to).
   * @details The directory of the executable, or of the library that holds
   * the singleton on Windows: `get_trigger_file_directory ()` plus a path
   * separator plus `get_trigger_file_name ()` is the path of the file that
   * switches logging on. Fixed when the singleton is created.
   * @return Directory path as the logger uses it (UTF-8, no trailing
   * separator unless it is a root), or "." when the logger could not tell.
   * @note Does not throw.
   */
  std::string get_trigger_file_directory () const LUMEX_NOEXCEPT;

  /**
   * @brief Returns a snapshot of extended configuration flags (read from
   * the trigger file).
   * @note Thread-safety: uses the internal mutex.
   */
  logger_applied_config_view_t get_applied_config_view () const LUMEX_NOEXCEPT;

  /**
   * @brief A function told the logger's state after it changed.
   * @param enabled Whether logging is enabled.
   * @param level The minimum log level.
   */
  using level_change_callback_t = void (*) (bool enabled, LogLevel level);

  /**
   * @brief Checks the trigger file now and applies a change.
   * @details Waits for a check that runs in another thread, then compares
   * the presence, modification time and size of the trigger file with the
   * last check and, when they differ, applies the file as described for the
   * class (appeared, changed, disappeared) and calls the level change
   * callbacks. When nothing changed, nothing happens. A file that cannot be
   * opened, or a log that cannot be opened, changes nothing and is tried
   * again at the next check (the first failure goes to `std::cerr`); for a
   * file that cannot be parsed see the class.
   * @note Thread-safe. Called from a level change callback, it does nothing.
   */
  void force_reread () LUMEX_NOEXCEPT;

  /**
   * @brief Adds a level change callback (at most 8; adding one that is
   * there already keeps one entry).
   * @details The callback is called once with the current state before the
   * function returns. After that, every change of the enabled state or of
   * the level calls every callback with the new state: a check of the
   * trigger file that applied a change (from the thread that checked) and
   * `set_log_level()` (from its caller). Calls never overlap and come in the
   * order of the changes. Each binary that links the static transport
   * library adds its own callback (spec G6). A callback that changes the
   * level with `set_log_level()` makes all callbacks hear the new state in
   * another round; after 4 rounds of one change (callbacks that disagree)
   * such a call is ignored, so every callback last heard the final state.
   * @param callback The callback.
   * @return True when the callback is registered (now or before); false for
   * `nullptr`, when all 8 entries are taken, or when called from a
   * callback.
   * @note Thread-safe. A callback may log and may call `set_log_level()`;
   * from a callback, `force_reread()`, `add_level_change_callback()` and
   * `remove_level_change_callback()` do nothing. A callback in a module
   * that is unloaded must be removed first.
   */
  bool
  add_level_change_callback (level_change_callback_t callback) LUMEX_NOEXCEPT;

  /**
   * @brief Removes a level change callback.
   * @details Waits for a call of the callbacks that runs in another thread:
   * after the function returns, `callback` is not called again.
   * @param callback The callback to remove.
   * @return True when `callback` was registered and is removed now; false
   * otherwise, and when called from a callback.
   * @note Thread-safe.
   */
  bool remove_level_change_callback (level_change_callback_t callback)
      LUMEX_NOEXCEPT;

private:
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wpadded"
#endif
  /**
   * @brief What a check of the trigger file compares.
   */
  struct trigger_state_t
  {
    std::int64_t mtime; ///< Modification time, in units of the platform
    std::int64_t size;  ///< Size in bytes
    bool present;       ///< The file exists (and is not a directory)
  };

  /**
   * @brief The settings of a trigger file that apply while the log is open,
   * as last read (a configuration without its alignment).
   */
  struct file_settings_t
  {
    std::unordered_set<std::string> preset_components; ///< PRESET
    std::size_t buffer_size;                           ///< BUFFER_SIZE
    short stack_trace_max_frames;                      ///< STACKTRACE_FRAMES
    LogLevel log_level;                                ///< LEVEL
    FunctionNameMode func_name_mode;                   ///< FUNCNAME
    LogLevel buffering_trigger_level;                  ///< BUFFERING_TRIGGER
    bool show_stack_trace;                             ///< STACKTRACE
    bool buffering_enabled;                            ///< BUFFERING
    bool buffering_trigger_configured; ///< BUFFERING_TRIGGER is set
    bool describe_frame;               ///< DESCRIBE_FRAME
  };
#if defined(__clang__)
#pragma clang diagnostic pop
#endif
  /**
   * @brief Private constructor for the singleton.
   * @throws std::runtime_error if creating the log file fails.
   */
  LumexLogger ();

  /**
   * @brief Destructor; closes the log file.
   */
  ~LumexLogger ();

  /**
   * @brief Resolves the executable path.
   * @return Path of the directory that contains the executable.
   * @throws std::runtime_error if path resolution fails.
   */
  std::string _get_executable_directory () const;

  /**
   * @brief Builds the full log-file path.
   * @param timestamped True for a timestamped log in Logger_logs/.
   * @return Full log-file path.
   */
  std::string _create_log_file_path (bool timestamped) const;

  /**
   * @brief Builds the path of the ordinary (overwrite) log file.
   * @return Full path of the ordinary log file.
   */
  std::string _create_single_log_file_path () const;

  /**
   * @brief Builds the path of a timestamped log file in Logger_logs/.
   * @details A log of the same second that exists already keeps its name:
   * the new one gets the first free suffix `_2`, `_3`, ...
   * @return Full path of the timestamped log file.
   */
  std::string _create_timestamped_log_file_path () const;

  /**
   * @brief Formats the current time for a file name as
   * DD.MM.YYYY-hh:mm:ss.
   * @return Formatted time string for a file name.
   */
  static std::string _format_timestamp_for_filename ();

  /**
   * @brief Formats the current time for a log record.
   * @return Formatted time string.
   */
  static std::string _format_timestamp ();

  /**
   * @brief Converts a log level to a string.
   * @param level Log level.
   * @return String representation of the log level.
   */
  static std::string _level_to_string (LogLevel level);

  /**
   * @brief Writes a message after checking the log level.
   * @param level Message log level.
   * @param message Message to write.
   * @throws std::ios_base::failure if writing to the file fails.
   */
  void _write_log (LogLevel level, std::string const &message);

  /**
   * @brief Extracts the directory from a full file path.
   * @param fullPath Full file path.
   * @return Path of the directory that contains the file.
   * @note Cross-platform implementation without std::filesystem.
   */
  static std::string
  _extract_directory_from_path (std::string const &fullPath);

  /**
   * @brief The outcome of `_try_read_config_from_path`.
   */
  enum class config_read_t : std::uint8_t
  {
    ok,          ///< Read; an empty file (any format) is the defaults
    cannot_open, ///< The file cannot be opened (missing, locked)
    unparsable   ///< Opened, but not read or parsed (half written, malformed)
  };

  /**
   * @brief Reads a configuration file and reports a failure (the reader of
   * `read_config_from_path`).
   * @param[in] enableFilePath Full path of the enable/config file.
   * @param[out] config The configuration read; defaults on failure.
   * @return The outcome. A file of size zero is a valid configuration with
   * the defaults in every format.
   * @throws std::runtime_error when LUMEX_LOGGER_CONFIG_FORMAT=YAML
   *         (LumexSettingsYAML is not implemented yet).
   */
  static config_read_t
  _try_read_config_from_path (std::string const &enableFilePath,
                              logger_config_t &config);

  /**
   * @brief Applies one KEY/value pair onto a logger_config_t.
   * @param[in,out] config Configuration being filled.
   * @param[in] key Config key (case-insensitive), without a PREFIX= wrapper.
   * @param[in] value Raw value string.
   * @note Used by the compiled reader (plain text, INI, JSON, XML).
   *       Does not throw. YAML throws before this helper is reached.
   */
  static void
  _apply_logger_config_key (logger_config_t &config, std::string const &key,
                            std::string const &value) LUMEX_NOEXCEPT;

  /**
   * @brief Converts a string to a log level.
   * @param levelStr Log-level string (case-insensitive).
   * @return Matching LogLevel, or LEVEL_INFO by default.
   * @note Does not throw.
   */
  static LogLevel
  _string_to_log_level (std::string const &levelStr) LUMEX_NOEXCEPT;

  /**
   * @brief Parses a string into a function-name display mode.
   * @param funcNameStr Setting string (case-insensitive):
   * "none"/"NO_FUNCNAME", "short", "normal", "full"/"signature".
   * @return Function-name display mode.
   * @note Does not throw.
   */
  static FunctionNameMode
  _parse_function_name_mode (std::string const &funcNameStr) LUMEX_NOEXCEPT;

  /**
   * @brief Checks whether the function name should be shown.
   * @param funcNameStr Setting string (case-insensitive).
   * @return true if the function name should be shown, false if NO_FUNCNAME.
   * @note Does not throw.
   * @deprecated Use _parse_function_name_mode() instead.
   */
  LUMEX_ATTRIBUTE_DEPRECATED_MSG (
      "Use _parseFunctionNameMode() instead, this method kept for backward "
      "compatibility")
  static bool
  _should_show_function_name (std::string const &funcNameStr) LUMEX_NOEXCEPT;

  /**
   * @brief Parses a string into a stacktrace-enable value.
   * @param stackTraceStr Setting string (case-insensitive):
   * "true"/"yes"/"1" or "false"/"no"/"0".
   * @return true if stacktrace should be shown, false otherwise.
   * @note Does not throw.
   */
  static bool
  _should_show_stack_trace (std::string const &stackTraceStr) LUMEX_NOEXCEPT;

  /**
   * @brief Parses a string into the stacktrace frame count.
   * @param framesStr String with a frame count.
   * @param defaultFrames Default value if parsing fails.
   * @return Number of stacktrace frames.
   * @note Does not throw.
   */
  static short _parse_stack_trace_frames (std::string const &framesStr,
                                          short defaultFrames) LUMEX_NOEXCEPT;

  /**
   * @brief Checks whether timestamped logs should be used.
   * @param timestampedStr Setting string (case-insensitive).
   * @return true if timestamped logs should be used, false
   * otherwise.
   * @note Does not throw.
   */
  static bool _should_use_timestamped_logs (std::string const &timestampedStr)
      LUMEX_NOEXCEPT;

  /**
   * @brief Checks whether log size stays within allowed limits.
   * @details Checks the log file or folder size against free
   * disk space. Uses dynamic limits based on available space.
   * @return true if the size is within limits, false if the limit is exceeded.
   * @note Does not throw.
   */
  bool _check_log_size_limits () const LUMEX_NOEXCEPT;

  /**
   * @brief Computes the maximum allowed log size from free
   * space.
   * @details Takes both absolute limits and a percentage of free
   * space.
   * @param freeSpace Free disk space in bytes.
   * @param isDirectory true for the log folder, false for a log file.
   * @return Maximum allowed size in bytes.
   * @note Does not throw.
   */
  static int64_t _calculate_max_allowed_size (int64_t freeSpace,
                                              bool isDirectory) LUMEX_NOEXCEPT;

  /**
   * @brief Removes old logs when limits are exceeded.
   * @details Deletes the oldest log files to free space.
   * @param logPath Path to the log file or folder.
   * @param targetSize Target size after cleanup, in bytes.
   * @return true if cleanup succeeded, false otherwise.
   * @note Does not throw.
   */
  static bool _cleanup_old_logs (std::string const &logPath,
                                 int64_t targetSize) LUMEX_NOEXCEPT;

  /**
   * @brief Returns log files sorted by creation time.
   * @param directoryPath Path to the log directory.
   * @return Vector of (file_path, creation_time) pairs, sorted by
   * time (oldest first).
   * @note Does not throw.
   */
  static std::vector<std::pair<std::string, std::time_t>>
  _get_log_files_sorted_by_time (std::string const &directoryPath)
      LUMEX_NOEXCEPT;

  /**
   * @brief Checks whether a log can be written without exceeding limits.
   * @details Performs a full size check before writing.
   * @param messageSize Size of the message about to be written.
   * @return true if the write is allowed, false if the limit is exceeded.
   * @note Does not throw.
   */
  bool _can_write_log (std::size_t messageSize) const LUMEX_NOEXCEPT;

  /**
   * @brief Formats a byte size into a readable string.
   * @param sizeInBytes Size in bytes.
   * @return String with the formatted size (for example, "1.5 GB").
   * @note Does not throw.
   */
  static std::string _format_size (int64_t sizeInBytes) LUMEX_NOEXCEPT;

  /**
   * @brief Writes every buffered record to the file.
   * @details Used on WARNING/ERROR/FATAL to write
   * log history.
   * @throws std::ios_base::failure if writing to the file fails.
   * @note Called only while the mutex is locked.
   */
  void _flush_buffer ();

  /**
   * @brief Extracts the component name from a message.
   * @param message Log message in the form "[ComponentName]: message" or
   * "[ComponentName] message".
   * @return Component name if found, otherwise an empty string.
   * @note Does not throw.
   */
  static std::string
  _extract_component_name (std::string const &message) LUMEX_NOEXCEPT;

  /**
   * @brief Returns the short name form (method name only, without class or
   * signature).
   * @param component Extracted component name (short, normal, or full
   * signature).
   */
  static std::string
  _get_short_form_from_component (std::string const &component) LUMEX_NOEXCEPT;

  /**
   * @brief Returns the normal name form (ClassName::methodName()).
   * @param component Extracted component name.
   */
  static std::string _get_normal_form_from_component (
      std::string const &component) LUMEX_NOEXCEPT;

  /**
   * @brief Checks whether one preset string matches the component name from
   * the message. Supports exact match, short name (WriteData),
   * normal (Class::method), and the full signature.
   */
  static bool
  _preset_matches_component (std::string const &preset,
                             std::string const &component) LUMEX_NOEXCEPT;

  /**
   * @brief Checks whether the log should be written according to the preset.
   * @param message Log message.
   * @return true if the log should be written, false otherwise.
   * @note If the preset is disabled, always returns true.
   * @note Does not throw.
   */
  bool _should_log_by_preset (std::string const &message) const LUMEX_NOEXCEPT;

  /**
   * @brief Parses a comma-separated component list for the preset.
   * @param componentsStr Comma-separated component string
   * (for example, "A,B,E").
   * @return Preset component set.
   * @note Does not throw.
   */
  static std::unordered_set<std::string>
  _parse_preset_components (std::string const &componentsStr) LUMEX_NOEXCEPT;

  /**
   * @brief Full path of the trigger file (executable directory and
   * `trigger_file_name`).
   * @note The caller holds `log_mutex`, or the object is not shared yet.
   */
  std::string _trigger_file_path () const;

  /**
   * @brief Reads the presence, modification time and size of a file.
   * @param path Full path of the file.
   * @return The state; `present` is false when the file is missing or is a
   * directory.
   */
  static trigger_state_t
  _stat_trigger_file (std::string const &path) LUMEX_NOEXCEPT;

  /**
   * @brief Applies the settings of a configuration that can change while the
   * log is open: level, function-name mode, stack trace, preset, buffering
   * (with BUFFERING_TRIGGER) and DESCRIBE_FRAME.
   * @param config The configuration read from the trigger file.
   * @param previous The settings read from the file before, or `nullptr`:
   * only the settings whose value differs from `previous` are applied (a
   * value set through the API stays until the file changes it); `nullptr`
   * applies all.
   * @return True when a setting was applied.
   * @throws std::ios_base::failure if writing the buffer that buffering off
   * flushes fails.
   * @note The caller holds `log_mutex`, or the object is not shared yet.
   */
  bool _apply_config (logger_config_t const &config,
                      file_settings_t const *previous);

  /**
   * @brief The settings of `config` that `_apply_config` compares.
   */
  static file_settings_t _file_settings_of (logger_config_t const &config);

  /**
   * @brief Opens the log as at start: the file (truncated), then every
   * setting of `config` (`_apply_config`), TIMESTAMPED, the hint file and
   * the header.
   * @param config The configuration read from the trigger file.
   * @throws std::runtime_error if the log file cannot be opened; nothing is
   * changed then.
   * @note The caller holds `log_mutex`, or the object is not shared yet.
   */
  void _open_log_file (logger_config_t const &config);

  /**
   * @brief Calls the level change callbacks with the current state; calls
   * them again (at most 4 rounds) when a callback changed the state.
   * @param only Call only this callback, or every one for `nullptr`.
   * @note The caller holds `reread_mutex` and marks its thread as checking.
   */
  void _call_level_change_callbacks (level_change_callback_t only);

  /**
   * @brief Calls the level change callbacks after an API call changed the
   * state (takes `reread_mutex`; nothing when called from a callback, whose
   * caller calls them again).
   */
  void _push_level_change () LUMEX_NOEXCEPT;

  /**
   * @brief Writes the buffer (as at exit), a closing block with `title`, the
   * end time and the active time, and closes the log.
   * @param title First line of the closing block.
   * @note The caller holds `log_mutex`. Errors go to `std::cerr`.
   */
  void _close_log_file (char const *title) LUMEX_NOEXCEPT;

  /**
   * @brief The lazy check: runs `_check_trigger_file` when the 2 s period
   * passed and this thread won the compare-exchange of the next check time.
   * @note No lock is taken unless the period passed.
   */
  void _check_trigger_file_if_due () const LUMEX_NOEXCEPT;

  /**
   * @brief Compares the trigger file with the last check and applies a
   * change (see `force_reread`).
   * @param wait True to wait for a check of another thread, false to skip
   * when one runs.
   */
  void _check_trigger_file (bool wait) LUMEX_NOEXCEPT;

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wpadded"
#endif
  std::ofstream log_file;    ///< Stream used to write the log file
  std::string log_file_path; ///< Log-file path
  std::atomic<LogLevel> current_log_level; ///< Current minimum log level
  mutable std::mutex log_mutex;      ///< Mutex that protects write operations
  std::string executable_directory;  ///< Executable directory
  std::atomic<bool> logging_enabled; ///< Logging-enabled flag
  std::atomic<FunctionNameMode>
      function_name_mode;       ///< Function-name display mode in logs
  bool use_timestamped_logs;    ///< Timestamped-log flag
  bool show_stack_trace;        ///< Show-stacktrace flag
  short stack_trace_max_frames; ///< Maximum stack-trace frames
  mutable std::atomic<bool>
      hint_shown;                ///< Flag that the hint has already been shown
  std::string trigger_file_name; ///< Trigger-file name used to enable logging

  // Log buffering
  bool buffering_enabled;             ///< Buffering-enabled flag
  std::size_t buffer_size;            ///< Buffer size (record count)
  std::deque<log_entry_t> log_buffer; ///< Buffer that stores log records
  bool buffering_trigger_configured;  ///< Whether BUFFERING_TRIGGER is set
                                      ///< (flush only by level, not on exit)
  LogLevel buffering_trigger_level; ///< Minimum level that flushes the buffer

  // Presets for component filtering
  bool preset_enabled; ///< Preset-enabled flag
  std::unordered_set<std::string>
      preset_components; ///< Component set used for filtering

  std::atomic<bool> describe_frame_enabled{
    false
  }; ///< Tree-style frame parsing (DESCRIBE_FRAME=true|1|yes)

  std::chrono::system_clock::time_point
      log_file_start_time;                                 ///< Log start time
  std::chrono::system_clock::time_point log_file_end_time; ///< Log end time

  // Run-time re-read of the trigger file
  mutable std::atomic<std::int64_t>
      next_trigger_check_ns; ///< Steady-clock time (ns) of the next lazy
                             ///< check
  std::mutex reread_mutex;   ///< One check or callback round at a time;
                             ///< guards the members below
  trigger_state_t
      last_trigger_state; ///< The trigger file at the last check applied
  file_settings_t last_file_settings; ///< The settings last read from the file
  bool reread_failure_reported; ///< The current failure went to std::cerr
  static std::size_t const kMaxLevelChangeCallbacks = 8; ///< Table size
  level_change_callback_t level_change_callbacks
      [kMaxLevelChangeCallbacks]; ///< Registered callbacks; null = free
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

  LUMEX_CONSTEXPR LUMEX_CONST_STR kDefaultLogFileName = "logger.log";
  LUMEX_CONSTEXPR LUMEX_CONST_STR kDefaultLogFilePrefix = "logger";
  LUMEX_CONSTEXPR LUMEX_CONST_STR kLogDirectoryName = "Logger_logs";
  LUMEX_CONSTEXPR LUMEX_CONST_STR kDefaultTriggerFileName = "enable_logs";
  LUMEX_CONSTEXPR LUMEX_CONST_STR kHintFileName = "LOGGER_README.txt";

  // Constants that control log size
  LUMEX_CONST_NUM int64_t kMaxLogFileSizeBytes
      = static_cast<int64_t> (1024) * static_cast<int64_t> (1024)
        * static_cast<int64_t> (1024); ///< Maximum log-file size (1 GB)
  LUMEX_CONST_NUM int64_t kMaxLogDirectorySizeBytes
      = static_cast<int64_t> (2) * static_cast<int64_t> (1024)
        * static_cast<int64_t> (1024)
        * static_cast<int64_t> (1024); ///< Maximum log-folder size (2 GB)
  LUMEX_CONST_NUM double kMinFreeSpaceRatio
      = 0.1; ///< Minimum free-space fraction (10%)
  LUMEX_CONST_NUM int64_t kMinFreeSpaceBytes
      = static_cast<int64_t> (100) * static_cast<int64_t> (1024)
        * static_cast<int64_t> (1024); ///< Minimum free space (100 MB)
};

/**
 * @brief String form of the current std::thread id for
 * the log prefix.
 */
inline std::string
logger_format_current_thread_id ()
{
  std::ostringstream oss;
  oss << std::this_thread::get_id ();
  return oss.str ();
}

// MSVC: reinterpret_cast<uintptr_t>(x) is ill-formed when x is already
// uintptr_t (use identity/static_cast).
namespace LoggerInternals
{
inline std::string
address_to_hex_log_string (std::nullptr_t)
{
  return "<0x0>";
}

inline std::string
address_to_hex_log_string (std::uintptr_t uintValue)
{
  return "<0x" + std::to_string (uintValue) + ">";
}

inline std::string
address_to_hex_log_string (std::intptr_t intValue)
{
  return "<0x" + std::to_string (static_cast<std::uintptr_t> (intValue)) + ">";
}

template <typename T>
inline typename std::enable_if<std::is_pointer<T>::value, std::string>::type
address_to_hex_log_string (T pointerValue)
{
  return "<0x"
         + std::to_string (reinterpret_cast<std::uintptr_t> (pointerValue))
         + ">";
}

template <typename T>
inline typename std::enable_if<std::is_integral<T>::value
                                   && !std::is_same<T, std::uintptr_t>::value
                                   && !std::is_same<T, std::intptr_t>::value,
                               std::string>::type
address_to_hex_log_string (T integralValue)
{
  return "<0x" + std::to_string (static_cast<std::uintptr_t> (integralValue))
         + ">";
}
} // namespace LoggerInternals
} // namespace logger
} // namespace logger
} // namespace applied
} // namespace lumex

/**
 * @brief Alias for lumex::applied::logger::logger::LumexLogger.
 * @details Simplifies usage of the LumexLogger singleton by allowing it to be
 * referred to without its full namespace qualification, matching the
 * convention used by lumex_environment and LumexLogging.
 */
using LumexLogger = lumex::applied::logger::logger::LumexLogger;

// NOLINTBEGIN(cppcoreguidelines-macro-usage)

/**
 * @brief Convenience logging macros with automatic
 * function.
 *
 * @details These macros provide convenient logging with
 * automatic function-name prefixing and message formatting.
 * The macros check the log level at compile time and do nothing
 * if that level is disabled.
 *
 *          The macros use LOGGER_FUNCTION_NAME to obtain the current
 * function name for the compiler and platform.
 *
 *          The macros accept variadic arguments and automatically
 * convert them to a string via logger_stringify().
 *
 * @note Each record is prefixed with the thread id: `[TID=...]`
 * (or after the function name in SHORT/NORMAL/FULL). NONE mode: only
 * `[TID=...]` and the message text.
 *
 * @note `LOGGER_LOG_*` is a generic macro layer suitable for
 * reuse in another project. `LUMEX_LOG_*` is the project-specific layer for
 * this project (LumexLib); use it in LumexLib and dependent
 * projects.
 *
 * @par Usage examples:
 * @code
 * void myFunction() {
 *   LUMEX_LOG_TRACE("Entering function");
 *   LUMEX_LOG_DEBUG("Processing data:", value, "bytes");
 *   LUMEX_LOG_INFO("Operation completed successfully");
 *   LUMEX_LOG_SUCCESS("Operation completed successfully");
 *   LUMEX_LOG_WARNING("Deprecated API used, consider using:", newApiName);
 *   LUMEX_LOG_ERROR("Failed to open file:", filename, "error code:",
 * errorCode); LUMEX_LOG_FATAL("Critical system error, shutting down");
 * }
 * @endcode
 */

#define LOGGER_LOG_IF(level, ...)                                             \
  if (::LumexLogger::get_instance ().is_level_enabled (level))                \
    {                                                                         \
      ::lumex::applied::logger::logger::FunctionNameMode const funcMode       \
          = ::LumexLogger::get_instance ().get_function_name_mode ();         \
      if (funcMode                                                            \
          == ::lumex::applied::logger::logger::FunctionNameMode::NONE)        \
        ::LumexLogger::get_instance ().log (                                  \
            level, std::string ("[TID=")                                      \
                       + ::lumex::applied::logger::logger::                   \
                           logger_format_current_thread_id ()                 \
                       + "] "                                                 \
                       + ::lumex::applied::logger::logger::logger_stringify ( \
                           __VA_ARGS__));                                     \
      else if (funcMode                                                       \
               == ::lumex::applied::logger::logger::FunctionNameMode::SHORT)  \
        ::LumexLogger::get_instance ().log (                                  \
            level, std::string ("[") + LOGGER_FUNCTION_NAME_SHORT + "] [TID=" \
                       + ::lumex::applied::logger::logger::                   \
                           logger_format_current_thread_id ()                 \
                       + "] "                                                 \
                       + ::lumex::applied::logger::logger::logger_stringify ( \
                           __VA_ARGS__));                                     \
      else if (funcMode                                                       \
               == ::lumex::applied::logger::logger::FunctionNameMode::NORMAL) \
        ::LumexLogger::get_instance ().log (                                  \
            level,                                                            \
            std::string ("[")                                                 \
                + ::lumex::applied::logger::logger::                          \
                    logger_format_function_name_clean (LOGGER_FUNCTION_NAME)  \
                + "] [TID="                                                   \
                + ::lumex::applied::logger::logger::                          \
                    logger_format_current_thread_id ()                        \
                + "] "                                                        \
                + ::lumex::applied::logger::logger::logger_stringify (        \
                    __VA_ARGS__));                                            \
      else                                                                    \
        ::LumexLogger::get_instance ().log (                                  \
            level, std::string ("[") + LOGGER_FUNCTION_NAME + "] [TID="       \
                       + ::lumex::applied::logger::logger::                   \
                           logger_format_current_thread_id ()                 \
                       + "] "                                                 \
                       + ::lumex::applied::logger::logger::logger_stringify ( \
                           __VA_ARGS__));                                     \
    }                                                                         \
  else                                                                        \
    (void)0

#define LOGGER_LOG_TRACE(...)                                                 \
  LOGGER_LOG_IF (::lumex::applied::logger::logger::LogLevel::LEVEL_TRACE,     \
                 __VA_ARGS__)
#define LOGGER_LOG_DEBUG(...)                                                 \
  LOGGER_LOG_IF (::lumex::applied::logger::logger::LogLevel::LEVEL_DEBUG,     \
                 __VA_ARGS__)
#define LOGGER_LOG_INFO(...)                                                  \
  LOGGER_LOG_IF (::lumex::applied::logger::logger::LogLevel::LEVEL_INFO,      \
                 __VA_ARGS__)
#define LOGGER_LOG_SUCCESS(...)                                               \
  LOGGER_LOG_IF (::lumex::applied::logger::logger::LogLevel::LEVEL_SUCCESS,   \
                 __VA_ARGS__)
#define LOGGER_LOG_WARNING(...)                                               \
  LOGGER_LOG_IF (::lumex::applied::logger::logger::LogLevel::LEVEL_WARNING,   \
                 __VA_ARGS__)
#define LOGGER_LOG_ERROR(...)                                                 \
  LOGGER_LOG_IF (::lumex::applied::logger::logger::LogLevel::LEVEL_ERROR,     \
                 __VA_ARGS__)
#define LOGGER_LOG_FATAL(...)                                                 \
  LOGGER_LOG_IF (::lumex::applied::logger::logger::LogLevel::LEVEL_FATAL,     \
                 __VA_ARGS__)

#define LOGGER_ADDRESS_TO_STRING(address)                                     \
  (::lumex::applied::logger::logger::LoggerInternals::                        \
       address_to_hex_log_string ((address)))

#define LOGGER_LOG_ADDRESS_TRACE(message, address)                            \
  LOGGER_LOG_IF (::lumex::applied::logger::logger::LogLevel::LEVEL_TRACE,     \
                 (message) + LOGGER_ADDRESS_TO_STRING (address))
#define LOGGER_LOG_ADDRESS_DEBUG(message, address)                            \
  LOGGER_LOG_IF (::lumex::applied::logger::logger::LogLevel::LEVEL_DEBUG,     \
                 (message) + LOGGER_ADDRESS_TO_STRING (address))
#define LOGGER_LOG_ADDRESS_INFO(message, address)                             \
  LOGGER_LOG_IF (::lumex::applied::logger::logger::LogLevel::LEVEL_INFO,      \
                 (message) + LOGGER_ADDRESS_TO_STRING (address))
#define LOGGER_LOG_ADDRESS_SUCCESS(message, address)                          \
  LOGGER_LOG_IF (::lumex::applied::logger::logger::LogLevel::LEVEL_SUCCESS,   \
                 (message) + LOGGER_ADDRESS_TO_STRING (address))
#define LOGGER_LOG_ADDRESS_WARNING(message, address)                          \
  LOGGER_LOG_IF (::lumex::applied::logger::logger::LogLevel::LEVEL_WARNING,   \
                 (message) + LOGGER_ADDRESS_TO_STRING (address))
#define LOGGER_LOG_ADDRESS_ERROR(message, address)                            \
  LOGGER_LOG_IF (::lumex::applied::logger::logger::LogLevel::LEVEL_ERROR,     \
                 (message) + LOGGER_ADDRESS_TO_STRING (address))
#define LOGGER_LOG_ADDRESS_FATAL(message, address)                            \
  LOGGER_LOG_IF (::lumex::applied::logger::logger::LogLevel::LEVEL_FATAL,     \
                 (message) + LOGGER_ADDRESS_TO_STRING (address))

#define LOGGER_LOG_OBJECT_TRACE(object, ...)                                  \
  LOGGER_LOG_IF (::lumex::applied::logger::logger::LogLevel::LEVEL_TRACE,     \
                 "Object " + LOGGER_ADDRESS_TO_STRING (object) + ": "         \
                     + __VA_ARGS__)
#define LOGGER_LOG_OBJECT_DEBUG(object, ...)                                  \
  LOGGER_LOG_IF (::lumex::applied::logger::logger::LogLevel::LEVEL_DEBUG,     \
                 "Object " + LOGGER_ADDRESS_TO_STRING (object) + ": "         \
                     + __VA_ARGS__)
#define LOGGER_LOG_OBJECT_INFO(object, ...)                                   \
  LOGGER_LOG_IF (::lumex::applied::logger::logger::LogLevel::LEVEL_INFO,      \
                 "Object " + LOGGER_ADDRESS_TO_STRING (object) + ": "         \
                     + __VA_ARGS__)
#define LOGGER_LOG_OBJECT_SUCCESS(object, ...)                                \
  LOGGER_LOG_IF (::lumex::applied::logger::logger::LogLevel::LEVEL_SUCCESS,   \
                 "Object " + LOGGER_ADDRESS_TO_STRING (object) + ": "         \
                     + __VA_ARGS__)
#define LOGGER_LOG_OBJECT_WARNING(object, ...)                                \
  LOGGER_LOG_IF (::lumex::applied::logger::logger::LogLevel::LEVEL_WARNING,   \
                 "Object " + LOGGER_ADDRESS_TO_STRING (object) + ": "         \
                     + __VA_ARGS__)
#define LOGGER_LOG_OBJECT_ERROR(object, ...)                                  \
  LOGGER_LOG_IF (::lumex::applied::logger::logger::LogLevel::LEVEL_ERROR,     \
                 "Object " + LOGGER_ADDRESS_TO_STRING (object) + ": "         \
                     + __VA_ARGS__)
#define LOGGER_LOG_OBJECT_FATAL(object, ...)                                  \
  LOGGER_LOG_IF (::lumex::applied::logger::logger::LogLevel::LEVEL_FATAL,     \
                 "Object " + LOGGER_ADDRESS_TO_STRING (object) + ": "         \
                     + __VA_ARGS__)

/** @brief Logging with tree-style frame parsing. Writes only when LEVEL
 * is enabled AND DESCRIBE_FRAME=true|1|yes. */
#define LOGGER_LOG_IF_DESCRIBE_FRAME(level, ...)                              \
  if (::LumexLogger::get_instance ().is_level_enabled (level)                 \
      && ::LumexLogger::get_instance ().is_describe_frame_enabled ())         \
    {                                                                         \
      ::lumex::applied::logger::logger::FunctionNameMode const funcMode       \
          = ::LumexLogger::get_instance ().get_function_name_mode ();         \
      if (funcMode                                                            \
          == ::lumex::applied::logger::logger::FunctionNameMode::NONE)        \
        ::LumexLogger::get_instance ().log (                                  \
            level, std::string ("[TID=")                                      \
                       + ::lumex::applied::logger::logger::                   \
                           logger_format_current_thread_id ()                 \
                       + "] "                                                 \
                       + ::lumex::applied::logger::logger::logger_stringify ( \
                           __VA_ARGS__));                                     \
      else if (funcMode                                                       \
               == ::lumex::applied::logger::logger::FunctionNameMode::SHORT)  \
        ::LumexLogger::get_instance ().log (                                  \
            level, std::string ("[") + LOGGER_FUNCTION_NAME_SHORT + "] [TID=" \
                       + ::lumex::applied::logger::logger::                   \
                           logger_format_current_thread_id ()                 \
                       + "] "                                                 \
                       + ::lumex::applied::logger::logger::logger_stringify ( \
                           __VA_ARGS__));                                     \
      else if (funcMode                                                       \
               == ::lumex::applied::logger::logger::FunctionNameMode::NORMAL) \
        ::LumexLogger::get_instance ().log (                                  \
            level,                                                            \
            std::string ("[")                                                 \
                + ::lumex::applied::logger::logger::                          \
                    logger_format_function_name_clean (LOGGER_FUNCTION_NAME)  \
                + "] [TID="                                                   \
                + ::lumex::applied::logger::logger::                          \
                    logger_format_current_thread_id ()                        \
                + "] "                                                        \
                + ::lumex::applied::logger::logger::logger_stringify (        \
                    __VA_ARGS__));                                            \
      else                                                                    \
        ::LumexLogger::get_instance ().log (                                  \
            level, std::string ("[") + LOGGER_FUNCTION_NAME + "] [TID="       \
                       + ::lumex::applied::logger::logger::                   \
                           logger_format_current_thread_id ()                 \
                       + "] "                                                 \
                       + ::lumex::applied::logger::logger::logger_stringify ( \
                           __VA_ARGS__));                                     \
    }                                                                         \
  else                                                                        \
    (void)0

#define LOGGER_LOG_TRACE_DESCRIBE_FRAME(...)                                  \
  LOGGER_LOG_IF_DESCRIBE_FRAME (                                              \
      ::lumex::applied::logger::logger::LogLevel::LEVEL_TRACE, __VA_ARGS__)
#define LOGGER_LOG_DEBUG_DESCRIBE_FRAME(...)                                  \
  LOGGER_LOG_IF_DESCRIBE_FRAME (                                              \
      ::lumex::applied::logger::logger::LogLevel::LEVEL_DEBUG, __VA_ARGS__)
#define LOGGER_LOG_INFO_DESCRIBE_FRAME(...)                                   \
  LOGGER_LOG_IF_DESCRIBE_FRAME (                                              \
      ::lumex::applied::logger::logger::LogLevel::LEVEL_INFO, __VA_ARGS__)
#define LOGGER_LOG_SUCCESS_DESCRIBE_FRAME(...)                                \
  LOGGER_LOG_IF_DESCRIBE_FRAME (                                              \
      ::lumex::applied::logger::logger::LogLevel::LEVEL_SUCCESS, __VA_ARGS__)
#define LOGGER_LOG_WARNING_DESCRIBE_FRAME(...)                                \
  LOGGER_LOG_IF_DESCRIBE_FRAME (                                              \
      ::lumex::applied::logger::logger::LogLevel::LEVEL_WARNING, __VA_ARGS__)
#define LOGGER_LOG_ERROR_DESCRIBE_FRAME(...)                                  \
  LOGGER_LOG_IF_DESCRIBE_FRAME (                                              \
      ::lumex::applied::logger::logger::LogLevel::LEVEL_ERROR, __VA_ARGS__)
#define LOGGER_LOG_FATAL_DESCRIBE_FRAME(...)                                  \
  LOGGER_LOG_IF_DESCRIBE_FRAME (                                              \
      ::lumex::applied::logger::logger::LogLevel::LEVEL_FATAL, __VA_ARGS__)

// ---------------------------------------------------------------------------------------
// // Macro layer adapted for LumexLib.   //
// ---------------------------------------------------------------------------------------
// //
#define LUMEX_ADDRESS_TO_STRING(address) LOGGER_ADDRESS_TO_STRING (address)

#define LUMEX_LOG_TRACE(...) LOGGER_LOG_TRACE (__VA_ARGS__)
#define LUMEX_LOG_DEBUG(...) LOGGER_LOG_DEBUG (__VA_ARGS__)
#define LUMEX_LOG_INFO(...) LOGGER_LOG_INFO (__VA_ARGS__)
#define LUMEX_LOG_SUCCESS(...) LOGGER_LOG_SUCCESS (__VA_ARGS__)
#define LUMEX_LOG_WARNING(...) LOGGER_LOG_WARNING (__VA_ARGS__)
#define LUMEX_LOG_ERROR(...) LOGGER_LOG_ERROR (__VA_ARGS__)
#define LUMEX_LOG_FATAL(...) LOGGER_LOG_FATAL (__VA_ARGS__)

#define LUMEX_LOG_ADDRESS_TRACE(message, address)                             \
  LOGGER_LOG_ADDRESS_TRACE (message, address)
#define LUMEX_LOG_ADDRESS_DEBUG(message, address)                             \
  LOGGER_LOG_ADDRESS_DEBUG (message, address)
#define LUMEX_LOG_ADDRESS_INFO(message, address)                              \
  LOGGER_LOG_ADDRESS_INFO (message, address)
#define LUMEX_LOG_ADDRESS_SUCCESS(message, address)                           \
  LOGGER_LOG_ADDRESS_SUCCESS (message, address)
#define LUMEX_LOG_ADDRESS_WARNING(message, address)                           \
  LOGGER_LOG_ADDRESS_WARNING (message, address)
#define LUMEX_LOG_ADDRESS_ERROR(message, address)                             \
  LOGGER_LOG_ADDRESS_ERROR (message, address)
#define LUMEX_LOG_ADDRESS_FATAL(message, address)                             \
  LOGGER_LOG_ADDRESS_FATAL (message, address)

#define LUMEX_LOG_OBJECT_TRACE(object, ...)                                   \
  LOGGER_LOG_OBJECT_TRACE (object, __VA_ARGS__)
#define LUMEX_LOG_OBJECT_DEBUG(object, ...)                                   \
  LOGGER_LOG_OBJECT_DEBUG (object, __VA_ARGS__)
#define LUMEX_LOG_OBJECT_INFO(object, ...)                                    \
  LOGGER_LOG_OBJECT_INFO (object, __VA_ARGS__)
#define LUMEX_LOG_OBJECT_SUCCESS(object, ...)                                 \
  LOGGER_LOG_OBJECT_SUCCESS (object, __VA_ARGS__)
#define LUMEX_LOG_OBJECT_WARNING(object, ...)                                 \
  LOGGER_LOG_OBJECT_WARNING (object, __VA_ARGS__)
#define LUMEX_LOG_OBJECT_ERROR(object, ...)                                   \
  LOGGER_LOG_OBJECT_ERROR (object, __VA_ARGS__)
#define LUMEX_LOG_OBJECT_FATAL(object, ...)                                   \
  LOGGER_LOG_OBJECT_FATAL (object, __VA_ARGS__)

#define LUMEX_LOG_TRACE_DESCRIBE_FRAME(...)                                   \
  LOGGER_LOG_TRACE_DESCRIBE_FRAME (__VA_ARGS__)
#define LUMEX_LOG_DEBUG_DESCRIBE_FRAME(...)                                   \
  LOGGER_LOG_DEBUG_DESCRIBE_FRAME (__VA_ARGS__)
#define LUMEX_LOG_INFO_DESCRIBE_FRAME(...)                                    \
  LOGGER_LOG_INFO_DESCRIBE_FRAME (__VA_ARGS__)
#define LUMEX_LOG_SUCCESS_DESCRIBE_FRAME(...)                                 \
  LOGGER_LOG_SUCCESS_DESCRIBE_FRAME (__VA_ARGS__)
#define LUMEX_LOG_WARNING_DESCRIBE_FRAME(...)                                 \
  LOGGER_LOG_WARNING_DESCRIBE_FRAME (__VA_ARGS__)
#define LUMEX_LOG_ERROR_DESCRIBE_FRAME(...)                                   \
  LOGGER_LOG_ERROR_DESCRIBE_FRAME (__VA_ARGS__)
#define LUMEX_LOG_FATAL_DESCRIBE_FRAME(...)                                   \
  LOGGER_LOG_FATAL_DESCRIBE_FRAME (__VA_ARGS__)
// ---------------------------------------------------------------------------------------

// NOLINTEND(cppcoreguidelines-macro-usage)

#endif // !LUMEX_APPLIED_LOGGER_LOGGER_HPP
