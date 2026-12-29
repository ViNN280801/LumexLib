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
 * @file LumexFilesystem.hpp
 * @brief Cross-platform replacement for `<filesystem>` (C++17) written in
 * pure C++11, compiled into the `lumex::filesystem` library
 * (`LumexFilesystem.cpp`).
 *
 * The design goals are:
 *   1. 100 % C++11-conformance – no compiler extensions or RTTI required.
 *   2. No dynamic memory allocation inside core operations unless unavoidable.
 *   3. Most operations return `filesystem_result<T>` instead of throwing;
 * `check_name` throws `std::invalid_argument` for an invalid file name.
 *   4. SOLID-compliant implementation with clean separation of concerns.
 *   5. Thread-safety for read-only operations (stat, exists, etc.).
 *
 *     @code
 *     using lumex::path;
 *     using lumex::filesystem;
 *
 *     // create tree recursively
 *     filesystem::create_directories(path("sandbox/dir/sub"));
 *
 *     // iterate
 *     for (lumex::directory_entry const& e :
 * filesystem::directory_contents(path("sandbox"))) { std::cout <<
 * e.path().string() << std::endl;
 *     }
 *     @endcode
 *
 * From C++17, where `<filesystem>` exists, `path` converts implicitly to and
 * from `std::filesystem::path` and `LUMEX_HAS_STD_PATH_CONVERSION` is 1 (0
 * otherwise). The conversions are inline member templates that accept exactly
 * the standard path, so they are not part of the exported interface and the
 * library built at C++11 serves a C++17 consumer. `==`, `!=`, `<`, `<=`, `>`,
 * `>=` and `/` between the two classes are constrained templates (a
 * comparison uses the rules of `path`, `/` yields the type of the left
 * operand). `std_path = lumex_path;`, `std::filesystem::path p (lumex_path);`
 * and copy initialization work on every platform and with every supported
 * compiler, libstdc++ 8 included, because `path` converts to `std::string`
 * only explicitly (`p.string ()`, `std::string (p)`).
 *
 * A path is UTF-8. On Windows every operation converts it to UTF-16 for the
 * wide functions and refuses a path that is not valid UTF-8 (a stray byte, a
 * truncated or overlong sequence, a surrogate): it reports
 * `ERROR_INVALID_NAME` the way it reports any other `GetLastError ()` code,
 * and a function that answers `bool` (`exists`, `is_directory`,
 * `is_regular_file`, `is_readable`,
 * ...) answers `false`. Skipping the bad bytes instead would name another
 * file (`"aÿ" "b"` would become `"ab"`) and `remove` or `rename` would act
 * on it. POSIX takes the bytes as they are and checks nothing: a name there
 * is any sequence of bytes. The conversions `path::wstring ()` and
 * `lumex_filesystem::to_wide_string ()` are not operations on a file: they
 * skip what cannot be decoded, on every system.
 */
#ifndef LUMEX_CORE_FILESYSTEM_FS_HPP
#define LUMEX_CORE_FILESYSTEM_FS_HPP

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wpadded"
#pragma clang diagnostic ignored "-Wunsafe-buffer-usage"
#if __has_warning("-Wunsafe-buffer-usage-in-libc-call")
#pragma clang diagnostic ignored "-Wunsafe-buffer-usage-in-libc-call"
#endif
#pragma clang diagnostic ignored "-Wcovered-switch-default"
#pragma clang diagnostic ignored "-Wswitch-enum"
#if __has_warning("-Wnrvo")
#pragma clang diagnostic ignored "-Wnrvo"
#endif
#pragma clang diagnostic ignored "-Wheader-hygiene"
#pragma clang diagnostic ignored "-Wused-but-marked-unused"
#pragma clang diagnostic ignored "-Wundefined-var-template"
#pragma clang diagnostic ignored "-Wdeprecated-redundant-constexpr-static-def"
#if __has_warning("-Wvariadic-macro-arguments-omitted")
#pragma clang diagnostic ignored "-Wvariadic-macro-arguments-omitted"
#endif
#pragma clang diagnostic ignored "-Wunused-result"
#pragma clang diagnostic ignored "-Wextra-semi-stmt"
#pragma clang diagnostic ignored "-Wexpansion-to-defined"
#pragma clang diagnostic ignored "-Wexit-time-destructors"
#pragma clang diagnostic ignored "-Wundefined-func-template"
#pragma clang diagnostic ignored "-Wfloat-equal"
#endif

#include "lumex/LumexExport.hpp"

#include <cstdint> // std::uintmax_t, std::int8_t, std::uint16_t
#include <ctime>   // std::time_t
#include <ios>     // std::ios_base::openmode
#include <iosfwd>  // std::ifstream, std::ofstream, std::fstream
#include <memory>  // std::shared_ptr
#include <ostream> // std::ostream
#include <string>  // std::string, std::wstring
#include <vector>  // std::vector
#if __cplusplus >= 201703L
#include <type_traits> // std::enable_if, std::is_same
#endif

#include "lumex/core/utility/LumexUtility"
#include "lumex/core/utility/compiler/LumexCheckFeatures.hpp"
#include "lumex/core/utility/macros/LumexConstantMacros.hpp"
#include "lumex/core/utility/macros/LumexKeywords.hpp"

// The conversions to and from std::filesystem::path exist where the standard
// library has <filesystem> (C++17); the header itself stays C++11.
#if __cplusplus >= 201703L && LUMEX_HAS_STD_FILESYSTEM
#define LUMEX_HAS_STD_PATH_CONVERSION 1
#include <filesystem>
#else
#define LUMEX_HAS_STD_PATH_CONVERSION 0
#endif

// C++11 compatible nested namespaces
namespace lumex // NOLINT(modernize-concat-nested-namespaces)
{
namespace core
{
/**
 * @brief Contains classes and utilities for cross-platform filesystem
 * operations.
 * @details This namespace provides a comprehensive set of tools for managing
 *          files and directories, designed to be a C++11 compatible
 * alternative to `std::filesystem`. It emphasizes exception-safety and clear
 *          error reporting through `filesystem_result`.
 */
namespace filesystem
{
namespace fs
{

// 116444736000000000ULL - count of intervals between 1601 and 1970
// If subtract this number from ulInt.QuadPart (which contains the number of
// 100-nanosecond intervals since 1601) we get the number of 100-nanosecond
// intervals since 1970.

// 10000000ULL - count of 100-nanosecond interval in 1 second
// Since std::time_t is measured in seconds, and ulInt.QuadPart (after
// subtraction) contains the number of 100-nanosecond intervals, dividing by
// 10000000ULL converts these 100-nanosecond intervals into seconds.
/// @brief Constant representing the number of 100-nanosecond intervals between
/// January 1, 1601 (Windows FILETIME epoch) and January 1, 1970 (Unix epoch).
LUMEX_CONSTEXPR unsigned long long
    KDEFAULT_WINDOWS_FILETIME_TO_UNIX_EPOCH_INTERVALS
    = 116444736000000000ULL;
/// @brief Constant representing the number of 100-nanosecond intervals in one
/// second.
LUMEX_CONSTEXPR unsigned long long KDEFAULT_HUNDRED_NANOSECONDS_PER_SECOND
    = 10000000ULL;
/// @brief Suffix appended to the target path to name the temporary file that
/// `lumex_filesystem::replace_file_content` writes first.
LUMEX_CONST_STR KTEMPORARY_FILE_SUFFIX = ".tmp";

// Forward declarations
class path;
#if LUMEX_HAS_STD_PATH_CONVERSION
namespace detail
{
// Defined after lumex_filesystem, which the Windows conversion needs. The
// calls are qualified names with dependent arguments, so they are resolved
// when a conversion is instantiated.
template <class StdPath> path path_from_standard (StdPath const &source);
template <class StdPath> StdPath path_to_standard (path const &source);
} // namespace detail
#endif
class directory_entry;
class directory_iterator;
class file_status;
class space_info;

/**
 * @brief Enumeration of common file types, compatible with `std::filesystem`.
 * @details This enum provides a portable way to categorize file system
 * entities, including regular files, directories, symbolic links, and various
 *          device or special files.
 */
enum class file_type : std::int8_t
{
  not_found = -1, ///< The file system entry does not exist.
  none = 0,       ///< No file type is specified (default constructed state).
  regular = 1,    ///< A regular file.
  directory = 2,  ///< A directory.
  symlink = 3,    ///< A symbolic link.
  block = 4,      ///< A block device file.
  character = 5,  ///< A character device file.
  fifo = 6,       ///< A FIFO (named pipe) file.
  socket = 7,     ///< A socket file.
  unknown = 8     ///< The file type is unknown or could not be determined.
};

/**
 * @brief How `lumex_filesystem::replace_file_content` opens the file it
 * writes.
 */
enum class write_mode : std::uint8_t
{
  text,  ///< Text mode: on Windows every `\n` becomes `\r\n`.
  binary ///< Binary mode: the bytes are written unchanged.
};

/**
 * @brief Enumeration of file permissions, compatible with POSIX `chmod` masks.
 * @details These flags can be combined using bitwise operators to represent
 *          various access rights for the owner, group, and others. Special
 *          bits like Set-UID, Set-GID, and Sticky are also included.
 */
enum class perms : std::uint16_t
{
  none = 0,           ///< No permissions.
  owner_read = 0400,  ///< Read permission for the file owner.
  owner_write = 0200, ///< Write permission for the file owner.
  owner_exec = 0100,  ///< Execute permission for the file owner.
  owner_all
  = 0700, ///< All permissions for the file owner (read, write, execute).
  group_read = 040,   ///< Read permission for the file's group.
  group_write = 020,  ///< Write permission for the file's group.
  group_exec = 010,   ///< Execute permission for the file's group.
  group_all = 070,    ///< All permissions for the file's group.
  others_read = 04,   ///< Read permission for others.
  others_write = 02,  ///< Write permission for others.
  others_exec = 01,   ///< Execute permission for others.
  others_all = 07,    ///< All permissions for others.
  all = 0777,         ///< All standard permissions (owner, group, others).
  set_uid = 04000,    ///< Set-User-ID bit.
  set_gid = 02000,    ///< Set-Group-ID bit.
  sticky_bit = 01000, ///< Sticky bit.
  mask = 07777,       ///< Mask for all standard permission bits.
  unknown = 0xFFFF    ///< Permissions are unknown or could not be determined.
};

/**
 * @brief Bitwise OR operator for `perms` enum.
 * @param lhs The left-hand side `perms` operand.
 * @param rhs The right-hand side `perms` operand.
 * @return A `perms` value with bits set from both operands.
 */
inline perms
operator| (perms lhs, perms rhs)
{
  return static_cast<perms> (static_cast<int> (lhs) | static_cast<int> (rhs));
}

/**
 * @brief Bitwise AND operator for `perms` enum.
 * @param lhs The left-hand side `perms` operand.
 * @param rhs The right-hand side `perms` operand.
 * @return A `perms` value with only common bits set from both operands.
 */
inline perms
operator& (perms lhs, perms rhs)
{
  return static_cast<perms> (static_cast<int> (lhs) & static_cast<int> (rhs));
}

/**
 * @brief Bitwise XOR operator for `perms` enum.
 * @param lhs The left-hand side `perms` operand.
 * @param rhs The right-hand side `perms` operand.
 * @return A `perms` value with bits set if they are set in one, but not both,
 * operands.
 */
inline perms
operator^ (perms lhs, perms rhs)
{
  return static_cast<perms> (static_cast<int> (lhs) ^ static_cast<int> (rhs));
}

/**
 * @brief Bitwise NOT operator for `perms` enum.
 * @param rhs The `perms` operand.
 * @return A `perms` value with all bits inverted.
 */
inline perms
operator~(perms rhs)
{
  return static_cast<perms> (~static_cast<int> (rhs));
}

/**
 * @brief Bitwise OR assignment operator for `perms` enum.
 * @param lhs The left-hand side `perms` operand (modified in place).
 * @param rhs The right-hand side `perms` operand.
 * @return A reference to `lhs` after the operation.
 */
inline perms &
operator|= (perms &lhs, perms rhs)
{
  return lhs = lhs | rhs;
}

/**
 * @brief Bitwise AND assignment operator for `perms` enum.
 * @param lhs The left-hand side `perms` operand (modified in place).
 * @param rhs The right-hand side `perms` operand.
 * @return A reference to `lhs` after the operation.
 */
inline perms &
operator&= (perms &lhs, perms rhs)
{
  return lhs = lhs & rhs;
}

/**
 * @brief Bitwise XOR assignment operator for `perms` enum.
 * @param lhs The left-hand side `perms` operand (modified in place).
 * @param rhs The right-hand side `perms` operand.
 * @return A reference to `lhs` after the operation.
 */
inline perms &
operator^= (perms &lhs, perms rhs)
{
  return lhs = lhs ^ rhs;
}

/**
 * @brief A generic result type for filesystem operations that encapsulates a
 * value or an error.
 * @details This class is designed to provide exception-safe error handling for
 *          filesystem operations. Instead of throwing exceptions on failure,
 *          functions return `filesystem_result<T>` which explicitly indicates
 *          success or failure and holds either the successful value or an
 * error code.
 * @tparam T The type of the value returned on success.
 */
template <typename T> class filesystem_result
{
public:
  /**
   * @brief Default constructor. Creates a successful result with a
   * default-constructed value and no error.
   */
  LUMEX_CONSTEXPR_CTOR
  filesystem_result () : m_value (), m_success (true), m_error_code (0) {}

  /**
   * @brief Factory method for creating a successful `filesystem_result`.
   * @param value The value to encapsulate in the successful result.
   * @return A `filesystem_result<T>` object indicating success.
   * @note The value is moved to prevent unnecessary copies.
   */
  static filesystem_result<T>
  ok (T value)
  {
    return filesystem_result<T> (std::move (value), /*success=*/true,
                                 /*err=*/0);
  }

  /**
   * @brief Factory method for creating an unsuccessful `filesystem_result`.
   * @param error_code The system-specific error code indicating the reason for
   * failure.
   * @param default_value An optional default-constructed value to hold in case
   * of error.
   * @return A `filesystem_result<T>` object indicating failure.
   * @note The default value is moved if provided.
   */
  static filesystem_result<T>
  err (int error_code, T default_value = T{})
  {
    return filesystem_result<T> (std::move (default_value),
                                 /*success=*/false,
                                 /*err=*/error_code);
  }

  /**
   * @brief Retrieves the encapsulated value (const version).
   * @return A constant reference to the encapsulated value.
   * @warning Accessing the value of an unsuccessful result leads to undefined
   * behavior.
   */
  T const &
  value () const
  {
    return m_value;
  }
  /**
   * @brief Retrieves the encapsulated value (non-const version).
   * @return A non-constant reference to the encapsulated value.
   * @warning Accessing the value of an unsuccessful result leads to undefined
   * behavior.
   */
  T &
  value ()
  {
    return m_value;
  }
  /**
   * @brief Checks if the operation was successful.
   * @return True if the result represents success, false otherwise.
   */
  bool
  success () const
  {
    return m_success;
  }
  /**
   * @brief Retrieves the error code if the operation was unsuccessful.
   * @return The system-specific error code. Returns 0 if the operation was
   * successful.
   */
  int
  error_code () const
  {
    return m_error_code;
  }

  /**
   * @brief Implicit conversion to `bool` to easily check success status.
   * @return True if the operation was successful, false otherwise.
   * @note Enables usage like `if (result) { ... }`.
   */
  operator bool () const { return m_success; }

  /**
   * @brief Retrieves the encapsulated value if successful, or a provided
   * default value if unsuccessful.
   * @param default_value The value to return if the operation failed.
   * @details Returns the actual value if `success()` is true, otherwise
   * `default_value`.
   */
  T
  value_or (T default_value) const
  {
    return m_success ? m_value : default_value;
  }

private:
  /**
   * @brief Private constructor used by the `ok()` and `err()` factory methods.
   * @param value The value to store.
   * @param success The success status.
   * @param error_code The error code.
   */
  filesystem_result (T value, bool success, int error_code)
      : m_value (std::move (value)), m_success (success),
        m_error_code (error_code)
  {
  }

  T m_value; ///< The encapsulated value. Valid only if `m_success` is true.
  bool m_success;   ///< Flag indicating whether the operation was successful.
  int m_error_code; ///< System-specific error code. 0 for success.
};

/**
 * @brief Specialization of `filesystem_result` for `void` return types.
 * @details This specialization is used for filesystem operations that do not
 *          return a specific value on success, but only indicate success or
 * failure.
 */
template <> class filesystem_result<void>
{
public:
  /**
   * @brief Default constructor. Creates a successful result with no error.
   */
  LUMEX_CONSTEXPR_CTOR
  filesystem_result () : m_success (true), m_error_code (0) {}

  /**
   * @brief Factory method for creating a successful `filesystem_result<void>`.
   * @return A `filesystem_result<void>` object indicating success.
   */
  static filesystem_result<void>
  ok ()
  {
    return filesystem_result<void> (/*success=*/true, /*error_code=*/0);
  }

  /**
   * @brief Factory method for creating an unsuccessful
   * `filesystem_result<void>`.
   * @param error_code The system-specific error code indicating the reason for
   * failure.
   * @return A `filesystem_result<void>` object indicating failure.
   */
  static filesystem_result<void>
  err (int error_code)
  {
    return filesystem_result<void> (/*success=*/false,
                                    /*error_code=*/error_code);
  }

  /**
   * @brief Checks if the operation was successful.
   * @return True if the result represents success, false otherwise.
   */
  bool
  success () const
  {
    return m_success;
  }
  /**
   * @brief Retrieves the error code if the operation was unsuccessful.
   * @return The system-specific error code. Returns 0 if the operation was
   * successful.
   */
  int
  error_code () const
  {
    return m_error_code;
  }
  /**
   * @brief Implicit conversion to `bool` to easily check success status.
   * @return True if the operation was successful, false otherwise.
   * @note Enables usage like `if (result) { ... }`.
   */
  operator bool () const { return m_success; }

private:
  /**
   * @brief Private constructor used by the `ok()` and `err()` factory methods.
   * @param success The success status.
   * @param error_code The error code.
   */
  filesystem_result (bool success, int error_code)
      : m_success (success), m_error_code (error_code)
  {
  }

  bool m_success;   ///< Flag indicating whether the operation was successful.
  int m_error_code; ///< System-specific error code. 0 for success.
};

/**
 * @brief Cross-platform path representation and manipulation.
 * @details This class provides a robust and portable way to represent and
 * manipulate file system paths. It handles platform-specific path formats and
 *          character encodings internally while presenting a unified API
 *          inspired by C++17 `std::filesystem::path`.
 */
class LUMEX_API path
{
public:
  /// @brief Type alias for the internal string representation of the path,
  /// typically `std::string`.
  using string_type = std::string;

  /// @brief Type alias for a single character in the path string, typically
  /// `char`.
  using value_type = char;

  /// @brief The preferred directory separator character for the current
  /// operating system.
  static value_type const preferred_separator =
#if defined(LUMEX_OS_WINDOWS)
      '\\';
#else
      '/';
#endif

  /**
   * @brief Default constructor. Constructs an empty path.
   */
  path () = default;

  /**
   * @brief Constructs a path object from a `std::string`.
   * @param source The `std::string` containing the path.
   * @note The string is moved into the path object for efficiency.
   */
  path (string_type source);

  /**
   * @brief Constructs a path object from a C-style string.
   * @param source The null-terminated C-style string containing the path.
   * @note Handles `nullptr` input by initializing with an empty string.
   */
  path (char const *source)
      : m_path (source != nullptr ? source : "") {
  } // FIX(Test:
    // LumexSettingsINITest.GivenNullFilePath_WhenIsIniValid_ThenReturnsFalse):
    // Handle nullptr input

  /**
   * @brief Copy constructor. Performs a deep copy of the path string.
   * @param other The `path` object to copy from.
   */
  path (path const &other) = default;

  /**
   * @brief Copy assignment operator. Assigns the contents of another path
   * object via deep copy.
   * @param other The `path` object to assign from.
   * @return A reference to `*this` after assignment.
   */
  path &operator= (path const &other) = default;

  /**
   * @brief Default destructor. Cleans up the internal path string.
   */
  ~path () = default;

  // =================== C++11 move semantics ===================
  /**
   * @brief Move constructor. Efficiently moves the resources from another
   * `path` object.
   * @param other The `path` object to move from.
   * @note The moved-from object (`other`) is left in a valid, but unspecified,
   * state, typically set to `"."` if it was empty, to ensure validity.
   */
  path (path &&other) LUMEX_NOEXCEPT : m_path (std::move (other.m_path))
  {
    if (other.m_path.empty ())
      other.m_path = "."; // Ensure moved-from object is valid
  }
  /**
   * @brief Move assignment operator. Efficiently moves the resources from
   * another `path` object.
   * @param other The `path` object to move from.
   * @return A reference to `*this` after assignment.
   * @note The moved-from object (`other`) is left in a valid, but unspecified,
   * state, typically set to `"."` if it was empty, to ensure validity.
   */
  path &
  operator= (path &&other) LUMEX_NOEXCEPT
  {
    if (this != std::addressof (other))
      {
        m_path = std::move (other.m_path);
        if (other.m_path.empty ())
          other.m_path = "."; // Ensure moved-from object is valid
      }
    return *this;
  }

  // =================== Concatenation ===================
  /**
   * @brief Appends another `path` object as a sub-path using the path
   * concatenation operator (`/=`).
   * @param path_arg The path to append.
   * @return A reference to the modified `*this` object.
   */
  path &operator/= (path const &path_arg);
  /**
   * @brief Appends a `std::string` as a sub-path_arg using the path_arg
   * concatenation operator (`/=`).
   * @param path_arg The `std::string` representing the path_arg component to
   * append.
   * @return A reference to the modified `*this` object.
   */
  path &operator/= (string_type const &path_arg);
  /**
   * @brief Appends a C-style string as a sub-path_arg using the path_arg
   * concatenation operator (`/=`).
   * @param path_arg The null-terminated C-string representing the path_arg
   * component to append.
   * @return A reference to the modified `*this` object.
   */
  path &operator/= (char const *path_arg);
#if LUMEX_HAS_STD_PATH_CONVERSION
  /**
   * @brief Appends a `std::filesystem::path` as a sub-path (C++17).
   * @details Exact for the standard path, so the call is not ambiguous
   * between the overloads for `path` and for `std::string` that the standard
   * path converts to.
   * @tparam StdPath Only `std::filesystem::path` is accepted.
   * @param path_arg The path to append.
   * @return A reference to the modified `*this` object.
   */
  template <class StdPath,
            typename std::enable_if<
                std::is_same<StdPath, std::filesystem::path>::value, int>::type
            = 0>
  path &
  operator/= (StdPath const &path_arg)
  {
    return *this /= path (path_arg);
  }
#endif

  /**
   * @brief Concatenates another `path_arg` object directly to the end of the
   * current path_arg string.
   * @param path_arg The `path_arg` object whose string representation will be
   * appended.
   * @return A reference to the modified `*this` object.
   */
  path &operator+= (path const &path_arg);
  /**
   * @brief Concatenates a `std::string` directly to the end of the current
   * path_arg string.
   * @param path_arg The `std::string` to append.
   * @return A reference to the modified `*this` object.
   */
  path &operator+= (string_type const &path_arg);
  /**
   * @brief Concatenates a C-style string directly to the end of the current
   * path_arg string.
   * @param path_arg The null-terminated C-string to append.
   * @return A reference to the modified `*this` object.
   */
  path &operator+= (char const *path_arg);
  /**
   * @brief Concatenates a single character directly to the end of the current
   * path_arg string.
   * @param chr The character to append.
   * @return A reference to the modified `*this` object.
   */
  path &operator+= (value_type chr);
#if LUMEX_HAS_STD_PATH_CONVERSION
  /**
   * @brief Concatenates a `std::filesystem::path` directly (C++17).
   * @tparam StdPath Only `std::filesystem::path` is accepted.
   * @param path_arg The path to append.
   * @return A reference to the modified `*this` object.
   */
  template <class StdPath,
            typename std::enable_if<
                std::is_same<StdPath, std::filesystem::path>::value, int>::type
            = 0>
  path &
  operator+= (StdPath const &path_arg)
  {
    return *this += path (path_arg);
  }
#endif

  // =================== Modifiers ===================
  /**
   * @brief Clears the path_arg, making it empty.
   */
  void
  clear ()
  {
    m_path.clear ();
  }

  /**
   * @brief Converts all directory separators to the preferred separator for
   * the current OS.
   * @return A reference to the modified `*this` object.
   */
  path &make_preferred ();

  /**
   * @brief Removes the filename component from the path_arg, leaving only the
   * parent path_arg.
   * @return A reference to the modified `*this` object.
   */
  path &remove_filename ();

  /**
   * @brief Replaces the filename component of the path_arg with a new C-style
   * string filename.
   * @param filename The null-terminated C-string representing the new
   * filename.
   * @return A reference to the modified `*this` object.
   */
  path &replace_filename (char const *filename);

  /**
   * @brief Replaces the filename component of the path_arg with a new
   * `std::string` filename.
   * @param filename The `std::string` representing the new filename.
   * @return A reference to the modified `*this` object.
   */
  path &replace_filename (std::string const &filename);

  /**
   * @brief Replaces the filename component of the path with a new `path`
   * filename.
   * @param replacement The `path` object representing the new filename.
   * @return A reference to the modified `*this` object.
   */
  path &replace_filename (path const &replacement);

  /**
   * @brief Replaces the extension of the path with a new C-style string
   * extension.
   * @param ext The null-terminated C-string representing the new extension.
   * @return A reference to the modified `*this` object.
   */
  path &replace_extension (char const *ext);

  /**
   * @brief Replaces the extension of the path with a new `std::string`
   * extension.
   * @param ext The `std::string` representing the new extension.
   * @return A reference to the modified `*this` object.
   */
  path &replace_extension (std::string const &ext);
  /**
   * @brief Replaces the extension of the path with a new `path` extension.
   * @param ext The `path` object representing the new extension. Defaults to
   * an empty `path` to remove the existing extension.
   * @return A reference to the modified `*this` object.
   */
  path &replace_extension (path const &ext = path ());
  /**
   * @brief Swaps the contents of this path object with another path object.
   * @param other The other `path` object to swap with.
   * @note This operation is `noexcept` because `std::string::swap` is
   * `noexcept`.
   */
  void
  swap (path &other) LUMEX_NOEXCEPT
  {
    m_path.swap (other.m_path);
  }

  // Native format observers
  /**
   * @brief Returns the native string representation of the path.
   * @return A constant reference to the internal `std::string` representing
   * the path.
   */
  string_type const &
  native () const
  {
    return m_path;
  }
  /**
   * @brief Returns a pointer to the null-terminated C-style string
   * representation of the path.
   * @return A `const char*` pointer to the internal path string.
   */
  value_type const *
  c_str () const
  {
    return m_path.c_str ();
  }
  /**
   * @brief Explicit conversion to `std::string`.
   * @details Explicit since 2.0.0.0: an implicit conversion to a string made
   * `std_path = lumex_path;` ambiguous on POSIX and, with libstdc++ 8, every
   * direct initialization of a `std::filesystem::path` from a `path`. Write
   * `p.string ()`, `std::string (p)` or `static_cast<std::string> (p)`; a
   * `std::string` still converts to a `path` implicitly.
   * @return A copy of the internal path string.
   */
  explicit
  operator string_type () const
  {
    return m_path;
  }

#if LUMEX_HAS_STD_PATH_CONVERSION
  // =================== std::filesystem::path (C++17) ===================
  /**
   * @brief Implicit conversion to `std::filesystem::path` (C++17).
   * @details A member template that accepts exactly `std::filesystem::path`.
   * A template is instantiated by its user and is never part of the exported
   * interface of this class, so the library built at C++11 serves a C++17
   * consumer. The characters are kept as they are: the narrow path is UTF-8
   * and is the native narrow string of `std::filesystem::path` on POSIX; on
   * Windows the conversion goes through `wstring()`.
   * @tparam StdPath Deduced from the target; only `std::filesystem::path` is
   * accepted.
   * @return A `std::filesystem::path` with the same path.
   */
  template <class StdPath,
            typename std::enable_if<
                std::is_same<StdPath, std::filesystem::path>::value,
                int>::type
            = 0>
  operator StdPath () const // NOLINT(google-explicit-constructor)
  {
    return detail::path_to_standard<StdPath> (*this);
  }

  /**
   * @brief Implicit construction from a `std::filesystem::path` (C++17).
   * @details A constructor template that accepts exactly
   * `std::filesystem::path`, inline and never exported. It is the better
   * match than the constructor from `std::string` that the standard path
   * would reach through its own conversion to a string on POSIX.
   * @tparam StdPath Deduced from the argument; only `std::filesystem::path`
   * is accepted.
   * @param source The standard path to copy.
   */
  template <class StdPath,
            typename std::enable_if<
                std::is_same<StdPath, std::filesystem::path>::value,
                int>::type
            = 0>
  path (StdPath const &source) // NOLINT(google-explicit-constructor)
      : path (detail::path_from_standard (source))
  {
  }
#endif

  // Generic format observers
  /**
   * @brief Returns a copy of the path as a `std::string`.
   * @return A `std::string` representation of the path.
   */
  string_type
  string () const
  {
    return m_path;
  }
  /**
   * @brief Converts and returns the path as a `std::wstring`.
   * @details The narrow path is read as UTF-8 and written as UTF-16 where
   * `wchar_t` has 2 bytes (Windows) and as UTF-32 where it has 4. The
   * conversion is `lumex::core::unicode::convert::to_wide`: it does not depend
   * on the C locale, and ill-formed UTF-8 (a byte that does not start a
   * complete sequence, an overlong form, a surrogate, a value above U+10FFFF)
   * is skipped.
   * @return A `std::wstring` representation of the path.
   */
  std::wstring wstring () const;
  /**
   * @brief Returns a copy of the path as a UTF-8 encoded `std::string`.
   * @return A `std::string` (UTF-8) representation of the path.
   */
  string_type
  u8string () const
  {
    return string ();
  }

  // Decomposition
  /**
   * @brief Extracts the root name component from the path.
   * @return A `path` object representing the root name (e.g., drive letter on
   * Windows, empty on POSIX).
   */
  path root_name () const;
  /**
   * @brief Extracts the root directory component from the path.
   * @return A `path` object representing the root directory (e.g., "/" on
   * POSIX, "\" on Windows).
   */
  path root_directory () const;
  /**
   * @brief Extracts the root path component from the path (root name + root
   * directory).
   * @return A `path` object representing the root path.
   */
  path root_path () const;
  /**
   * @brief Extracts the relative path component from the path (after the root
   * path).
   * @return A `path` object representing the relative path.
   */
  path relative_path () const;
  /**
   * @brief Extracts the parent path component from the path.
   * @return A `path` object representing the parent directory.
   */
  path parent_path () const;
  /**
   * @brief Extracts the filename component from the path.
   * @return A `path` object representing the filename (including extension).
   */
  path filename () const;
  /**
   * @brief Extracts the stem component from the path (filename without
   * extension).
   * @return A `path` object representing the filename stem.
   */
  path stem () const;
  /**
   * @brief Extracts the extension component from the path.
   * @return A `path` object representing the extension (including the leading
   * dot).
   */
  path extension () const;

  // Queries
  /**
   * @brief Checks if the path is empty.
   * @return True if the path string is empty, false otherwise.
   */
  bool
  empty () const
  {
    return m_path.empty ();
  }
  /**
   * @brief Checks if the path has a root name component.
   * @return True if the path has a root name, false otherwise.
   */
  bool has_root_name () const;
  /**
   * @brief Checks if the path has a root directory component.
   * @return True if the path has a root directory, false otherwise.
   */
  bool has_root_directory () const;
  /**
   * @brief Checks if the path has a root path component.
   * @return True if the path has a root path, false otherwise.
   */
  bool has_root_path () const;
  /**
   * @brief Checks if the path has a relative path component.
   * @return True if the path has a relative path, false otherwise.
   */
  bool has_relative_path () const;
  /**
   * @brief Checks if the path has a parent path component.
   * @return True if the path has a parent path, false otherwise.
   */
  bool has_parent_path () const;
  /**
   * @brief Checks if the path has a filename component.
   * @return True if the path has a filename, false otherwise.
   */
  bool has_filename () const;
  /**
   * @brief Checks if the path has a stem component (filename without
   * extension).
   * @return True if the path has a stem, false otherwise.
   */
  bool has_stem () const;
  /**
   * @brief Checks if the path has an extension component.
   * @return True if the path has an extension, false otherwise.
   */
  bool has_extension () const;
  /**
   * @brief Checks if the path is an absolute path.
   * @return True if the path is absolute, false otherwise.
   */
  bool is_absolute () const;
  /**
   * @brief Checks if the path is a relative path.
   * @return True if the path is relative, false otherwise.
   */
  bool
  is_relative () const
  {
    return !is_absolute ();
  }

  // Iterators (not implemented in this header, but part of the conceptual
  // interface)
  class iterator; ///< Forward declaration for path iterator.
  iterator
  begin () const; ///< Returns an iterator to the first component of the path.
  iterator end () const; ///< Returns an iterator to the past-the-end component
                         ///< of the path.

  // Non-member operators (declared as friends for direct access to m_path)
  friend bool operator== (path const &lhs,
                          path const &rhs); ///< Equality comparison.
  friend bool operator!= (path const &lhs,
                          path const &rhs); ///< Inequality comparison.
  friend bool
  operator< (path const &lhs,
             path const &rhs); ///< Less-than comparison (lexicographical).
  friend bool operator<= (path const &lhs,
                          path const &rhs); ///< Less-than-or-equal comparison.
  friend bool operator> (path const &lhs,
                         path const &rhs); ///< Greater-than comparison.
  friend bool
  operator>= (path const &lhs,
              path const &rhs); ///< Greater-than-or-equal comparison.
  friend path operator/ (path const &lhs,
                         path const &rhs); ///< path concatenation.

private:
#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable                                                       \
                : 4251) // Suppress C4251 for STL members in DLL interface
#endif
  std::string m_path; ///< The internal string storing the path.
#ifdef _MSC_VER
#pragma warning(pop)
#endif

  // Helper methods
  void append_separator_if_needed (); ///< Appends a separator if necessary.
  static bool is_separator (
      value_type); ///< Checks if a character is a path separator.
  std::size_t
  find_filename_pos () const; ///< Finds the starting position of the filename.
  std::size_t find_extension_pos ()
      const; ///< Finds the starting position of the extension.
};

/**
 * @brief File status information.
 * @details This class encapsulates information about a file system entry,
 *          including its type (e.g., regular file, directory) and permissions.
 */
class LUMEX_API file_status
{
public:
  /**
   * @brief Default constructor. Initializes with `file_type::none` and
   * `perms::unknown`.
   */
  LUMEX_CONSTEXPR_CTOR
  file_status () : m_type (file_type::none), m_perms (perms::unknown) {}
  /**
   * @brief Constructs a `file_status` object with a specified file type and
   * optional permissions.
   * @param type The `file_type` of the entry.
   * @param p The `perms` of the entry. Defaults to `perms::unknown`.
   */
  LUMEX_CONSTEXPR_CTOR
  explicit file_status (file_type type, perms p = perms::unknown)
      : m_type (type), m_perms (p)
  {
  }

  /**
   * @brief Retrieves the file type.
   * @return The `file_type` of the entry.
   */
  file_type
  type () const
  {
    return m_type;
  }
  /**
   * @brief Retrieves the file permissions.
   * @return The `perms` of the entry.
   */
  perms
  permissions () const
  {
    return m_perms;
  }

  /**
   * @brief Sets the file type.
   * @param type The new `file_type`.
   */
  void
  type (file_type type)
  {
    m_type = type;
  }
  /**
   * @brief Sets the file permissions.
   * @param p The new `perms`.
   */
  void
  permissions (perms p)
  {
    m_perms = p;
  }

private:
  file_type m_type; ///< The type of the file system entry.
  perms m_perms;    ///< The permissions of the file system entry.
};

/**
 * @brief Space information for a filesystem.
 * @details This class provides details about the disk space, including
 *          total capacity, free space, and available space.
 */
class LUMEX_API space_info
{
public:
  std::uintmax_t capacity{}; ///< Total capacity of the filesystem in bytes.
  std::uintmax_t free{};     ///< Total free space on the filesystem in bytes.
  std::uintmax_t
      available{}; ///< Available free space for unprivileged users in bytes.
};

/**
 * @brief Directory entry representation.
 * @details This class represents a single entry (file or subdirectory) found
 *          within a directory. It stores the path to the entry and provides
 *          methods to query its status (type, size, permissions).
 */
class LUMEX_API directory_entry
{
public:
  /**
   * @brief Default constructor. Creates an empty directory entry.
   */
  directory_entry () = default;

  /**
   * @brief Constructs a `directory_entry` from a `path`.
   * @param path_arg The path object representing the directory entry.
   */
  explicit directory_entry (fs::path const &path_arg);

  /**
   * @brief Retrieves the path of this directory entry.
   * @return A constant reference to the `path` object.
   */
  fs::path const &
  path () const
  {
    return m_path;
  }

  /**
   * @brief Checks if the file system entry exists.
   * @return True if the entry exists, false otherwise.
   */
  bool exists () const;

  /**
   * @brief Checks if the entry represents a regular file.
   * @return True if it's a regular file, false otherwise.
   */
  bool is_regular_file () const;

  /**
   * @brief Checks if the entry represents a directory.
   * @return True if it's a directory, false otherwise.
   */
  bool is_directory () const;

  /**
   * @brief Checks if the entry represents a symbolic link.
   * @return True if it's a symbolic link, false otherwise.
   */
  bool is_symlink () const;

  /**
   * @brief Checks if the entry represents a block device file.
   * @return True if it's a block device, false otherwise.
   */
  bool is_block_file () const;

  /**
   * @brief Checks if the entry represents a character device file.
   * @return True if it's a character device, false otherwise.
   */
  bool is_character_file () const;

  /**
   * @brief Checks if the entry represents a FIFO (named pipe) file.
   * @return True if it's a FIFO, false otherwise.
   */
  bool is_fifo () const;

  /**
   * @brief Checks if the entry represents a socket file.
   * @return True if it's a socket, false otherwise.
   */
  bool is_socket () const;

  /**
   * @brief Checks if the entry represents a file type other than regular file
   * or directory.
   * @return True if it's an "other" type, false otherwise.
   */
  bool is_other () const;

  /**
   * @brief Retrieves the size of the file represented by this entry.
   * @return The size of the file in bytes. Returns 0 if the entry is not a
   * regular file or an error occurs.
   */
  std::uintmax_t file_size () const;

  /**
   * @brief Retrieves the status of the file system entry, following symbolic
   * links.
   * @return A `file_status` object containing the file type and permissions.
   */
  file_status status () const;

  /**
   * @brief Retrieves the status of the file system entry, without following
   * symbolic links.
   * @return A `file_status` object containing the file type and permissions of
   * the link itself.
   */
  file_status symlink_status () const;

  /**
   * @brief Equality comparison operator for `directory_entry`.
   * @param rhs The right-hand side `directory_entry` object.
   * @return True if the paths are equal, false otherwise.
   */
  bool operator== (directory_entry const &rhs) const;

  /**
   * @brief Inequality comparison operator for `directory_entry`.
   * @param rhs The right-hand side `directory_entry` object.
   * @return True if the paths are not equal, false otherwise.
   */
  bool operator!= (directory_entry const &rhs) const;

  /**
   * @brief Less-than comparison operator for `directory_entry`.
   * @param rhs The right-hand side `directory_entry` object.
   * @return True if the left-hand side path is lexicographically less than the
   * right-hand side path, false otherwise.
   */
  bool operator< (directory_entry const &rhs) const;

  /**
   * @brief Less-than-or-equal-to comparison operator for `directory_entry`.
   * @param rhs The right-hand side `directory_entry` object.
   * @return True if the left-hand side path is lexicographically less than or
   * equal to the right-hand side path, false otherwise.
   */
  bool operator<= (directory_entry const &rhs) const;

  /**
   * @brief Greater-than comparison operator for `directory_entry`.
   * @param rhs The right-hand side `directory_entry` object.
   * @return True if the left-hand side path is lexicographically greater than
   * the right-hand side path, false otherwise.
   */
  bool operator> (directory_entry const &rhs) const;

  /**
   * @brief Greater-than-or-equal-to comparison operator for `directory_entry`.
   * @param rhs The right-hand side `directory_entry` object.
   * @return True if the left-hand side path is lexicographically greater than
   * or equal to the right-hand side path, false otherwise.
   */
  bool operator>= (directory_entry const &rhs) const;

private:
  // Qualified: member function path() shadows the namespace-scope class name.
  fs::path m_path;              ///< The path of this directory entry.
  mutable file_status m_status; ///< Cached file status for this entry. Marked
                                ///< `mutable` for lazy evaluation.
  mutable bool
      m_status_known{}; ///< Flag indicating if `m_status` has been populated.

  void
  refresh_status () const; ///< Refreshes the cached file status information.
};

/**
 * @brief Directory iterator for traversing directory contents.
 * @details This class provides an input iterator interface for iterating
 *          through the entries (files and subdirectories) within a given
 * directory. It hides the platform-specific directory enumeration mechanisms.
 */
class LUMEX_API directory_iterator
{
public:
  // Iterator traits
  using value_type = directory_entry; ///< The type of elements returned by
                                      ///< dereferencing the iterator.
  using difference_type
      = std::ptrdiff_t; ///< The type used for differences between iterators.
  using pointer = directory_entry const *;   ///< Pointer to the value type.
  using reference = directory_entry const &; ///< Reference to the value type.
  using iterator_category
      = std::input_iterator_tag; ///< The category of this iterator (input
                                 ///< iterator).

  // =================== Constructors ===================
  /**
   * @brief Default constructor. Creates an end iterator.
   */
  directory_iterator () = default;
  /**
   * @brief Constructs a `directory_iterator` for the specified path.
   * @param path_arg The `path_arg` object representing the directory to
   * iterate.
   * @note Initializes the iterator to point to the first entry. If the
   * directory cannot be opened, it becomes an end iterator (on Windows also
   * when the path is not valid UTF-8).
   */
  explicit directory_iterator (path const &path_arg);
  /**
   * @brief Copy constructor. Copies the underlying shared state.
   * @param other The `directory_iterator` object to copy from.
   */
  directory_iterator (directory_iterator const &other);
  /**
   * @brief Move constructor. Moves the underlying shared state.
   * @param other The `directory_iterator` object to move from.
   * @note The moved-from object is left in a valid, but unspecified, state.
   */
  directory_iterator (directory_iterator &&other) LUMEX_NOEXCEPT;
  /**
   * @brief Default destructor. Closes the directory handle/stream if open.
   */
  ~directory_iterator () = default;

  /**
   * @brief Copy assignment operator. Copies the underlying shared state.
   * @param other The `directory_iterator` object to copy from.
   * @return A reference to `*this` after assignment.
   */
  directory_iterator &operator= (directory_iterator const &other);
  /**
   * @brief Move assignment operator. Moves the underlying shared state.
   * @param other The `directory_iterator` object to move from.
   * @return A reference to `*this` after assignment.
   * @note The moved-from object is left in a valid, but unspecified, state.
   */
  directory_iterator &operator= (directory_iterator &&other) LUMEX_NOEXCEPT;

  // =================== Iterator operations ===================
  /**
   * @brief Dereferences the iterator to access the current `directory_entry`.
   * @return A constant reference to the `directory_entry` pointed to by the
   * iterator.
   */
  reference operator* () const;
  /**
   * @brief Dereferences the iterator to access members of the current
   * `directory_entry`.
   * @return A constant pointer to the `directory_entry` pointed to by the
   * iterator.
   */
  pointer operator->() const;
  /**
   * @brief Pre-increments the iterator to move to the next entry in the
   * directory.
   * @return A reference to the incremented `*this` object.
   */
  directory_iterator &operator++ ();
  /**
   * @brief Post-increments the iterator to move to the next entry in the
   * directory.
   * @return A copy of the iterator before it was incremented.
   */
  directory_iterator operator++ (int);

  /**
   * @brief Compares two `directory_iterator` objects for equality.
   * @param rhs The right-hand side `directory_iterator` object.
   * @return True if the iterators are equal (point to the same state), false
   * otherwise.
   */
  bool operator== (directory_iterator const &rhs) const;
  /**
   * @brief Compares two `directory_iterator` objects for inequality.
   * @param rhs The right-hand side `directory_iterator` object.
   * @return True if the iterators are not equal, false otherwise.
   */
  bool operator!= (directory_iterator const &rhs) const;

private:
  class impl; ///< Forward declaration for the private implementation details.
              /*
                Warning C4251
                'lumex::core::filesystem::fs::lumex_filesystem::directory_iterator::m_impl':
                'std::shared_ptr<lumex::core::filesystem::fs::lumex_filesystem::directory_iterator::impl>'
                needs to have dll-interface to be used by clients of
                'lumex::core::filesystem::fs::lumex_filesystem::directory_iterator' appears
                on MSVC,             because directory_iterator is exported from DLL
                (LUMEX_API),             and             its private member m_impl is an
                instance of             std::shared_ptr,             which itself             does not
                have an explicit DLL             interface.
            
                Although std::shared_ptr is a standard library and is usually safely
                used across DLL boundaries (assuming the compiler and settings are
                the same), MSVC issues this warning due to potential ODR (One
                Definition Rule) issues if the std::shared_ptr implementation differs
                between DLL and client code.
              */
#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable : 4251)
#endif
  std::shared_ptr<impl>
      m_impl; ///< Pointer to the private implementation details (PIMPL idiom).
#ifdef _MSC_VER
#pragma warning(pop)
#endif
};

/**
 * @brief Main filesystem operations class.
 * @details This class provides a collection of static methods for performing
 *          common file system operations in a cross-platform and
 * exception-safe manner. All methods return `filesystem_result` objects to
 * indicate success or failure.
 *
 * On Windows a path that is not valid UTF-8 is refused (see the file
 * description): `filesystem_result` carries `ERROR_INVALID_NAME`, `bool`
 * functions answer `false`, `directory_iterator` is an end iterator,
 * `canonical` returns an empty path. POSIX does not check the bytes.
 */
class LUMEX_API lumex_filesystem
{
public:
  // =================== File type tests ===================
  /**
   * @brief Checks if a file or directory exists at the specified path.
   * @param path_arg The `path_arg` object representing the file or directory.
   * @return True if the file or directory exists, false otherwise (also on
   * Windows for a path that is not valid UTF-8).
   */
  static bool exists (path const &path_arg);
  /**
   * @brief Checks if the specified path_arg refers to a regular file.
   * @param path_arg The `path_arg` object representing the file system entry.
   * @return True if the path_arg exists and refers to a regular file, false
   * otherwise.
   */
  static bool is_regular_file (path const &path_arg);
  /**
   * @brief Checks if the specified path_arg refers to a directory.
   * @param path_arg The `path_arg` object representing the file system entry.
   * @return True if the path_arg exists and refers to a directory, false
   * otherwise.
   */
  static bool is_directory (path const &path_arg);
  /**
   * @brief Checks if the specified path_arg refers to a symbolic link.
   * @param path_arg The `path_arg` object representing the file system entry.
   * @return True if the path_arg refers to a symbolic link, false otherwise.
   */
  static bool is_symlink (path const &path_arg);
  /**
   * @brief Checks if the specified path_arg refers to a block device file.
   * @param path_arg The `path_arg` object representing the file system entry.
   * @return True if the path_arg refers to a block device file, false
   * otherwise.
   */
  static bool is_block_file (path const &path_arg);
  /**
   * @brief Checks if the specified path_arg refers to a character device file.
   * @param path_arg The `path_arg` object representing the file system entry.
   * @return True if the path_arg refers to a character device file, false
   * otherwise.
   */
  static bool is_character_file (path const &path_arg);
  /**
   * @brief Checks if the specified path_arg refers to a FIFO (named pipe)
   * file.
   * @param path_arg The `path_arg` object representing the file system entry.
   * @return True if the path_arg refers to a FIFO file, false otherwise.
   */
  static bool is_fifo (path const &path_arg);
  /**
   * @brief Checks if the specified path_arg refers to a socket file.
   * @param path_arg The `path_arg` object representing the file system entry.
   * @return True if the path_arg refers to a socket file, false otherwise.
   */
  static bool is_socket (path const &path_arg);
  /**
   * @brief Checks if the specified path_arg refers to a file type other than
   * regular file or directory.
   * @param path_arg The `path_arg` object representing the file system entry.
   * @return True if the path_arg exists and is neither a regular file nor a
   * directory, false otherwise.
   */
  static bool is_other (path const &path_arg);
  /**
   * @brief Checks if a file is empty or a directory is empty.
   * @param path_arg The `path_arg` object representing the file or directory.
   * @return True if the path_arg exists and refers to an empty file (size 0)
   * or an empty directory, false otherwise.
   */
  static bool is_empty (path const &path_arg);

  // =================== File operations ===================
  /**
   * @brief Recursively copies a file or a directory (and its contents) from
   * one location to another.
   * @param from The `path_arg` object representing the source file or
   * directory.
   * @param to_ The `path_arg` object representing the destination path_arg.
   * @return A `filesystem_result<void>`: `ok()` on success, `err(error_code)`
   * on failure.
   */
  static filesystem_result<void> copy (path const &from, path const &to_);

  /**
   * @brief Copies a single file from one location to another.
   * @param from The `path_arg` object representing the source file.
   * @param to_ The `path_arg` object representing the destination file.
   * @return A `filesystem_result<void>`: `ok()` on success, `err(error_code)`
   * on failure.
   */
  static filesystem_result<void> copy_file (path const &from, path const &to_);

  /**
   * @brief Creates a new symbolic link `to_` that points to `from`.
   * @param from The `path_arg` object representing the target of the symbolic
   * link.
   * @param to_ The `path_arg` object representing the new symbolic link to
   * create.
   * @return A `filesystem_result<void>`: `ok()` on success, `err(error_code)`
   * on failure.
   */
  static filesystem_result<void> copy_symlink (path const &from,
                                               path const &to_);

  /**
   * @brief Creates a new directory at the specified path.
   * @param path_arg The `path_arg` object representing the directory to
   * create.
   * @return A `filesystem_result<bool>`: `ok(true)` if created, `ok(false)` if
   * already exists, `err` on failure.
   */
  static filesystem_result<bool> create_directory (path const &path_arg);

  /**
   * @brief Creates all directories in the specified path_arg, including any
   * missing parent directories.
   * @param path_arg The `path_arg` object representing the directory path_arg
   * to create.
   * @return A `filesystem_result<bool>`: `ok(true)` if created, `ok(false)` if
   * all existed, `err` on failure.
   */
  static filesystem_result<bool> create_directories (path const &path_arg);

  /**
   * @brief Creates a new symbolic link `link` that points to `target`.
   * @param target The `path_arg` object representing the existing target file
   * or directory.
   * @param link The `path_arg` object representing the new symbolic link to
   * create.
   * @return A `filesystem_result<void>`: `ok()` on success, `err(error_code)`
   * on failure.
   */
  static filesystem_result<void> create_symlink (path const &target,
                                                 path const &link);

  /**
   * @brief Creates a new symbolic link `link` that points to a directory
   * `target`.
   * @param target The `path_arg` object representing the existing target
   * directory.
   * @param link The `path_arg` object representing the new symbolic link to
   * create.
   * @return A `filesystem_result<void>`: `ok()` on success, `err(error_code)`
   * on failure.
   */
  static filesystem_result<void> create_directory_symlink (path const &target,
                                                           path const &link);

  /**
   * @brief Retrieves the current working directory.
   * @return A `filesystem_result<path>`: `ok(current_path)` on success, `err`
   * on failure.
   */
  static filesystem_result<path> current_path ();

  /**
   * @brief Sets the current working directory to the specified path_arg.
   * @param path_arg The `path_arg` object representing the new current
   * directory.
   * @return A `filesystem_result<void>`: `ok()` on success, `err(error_code)`
   * on failure.
   */
  static filesystem_result<void> current_path (path const &path_arg);

  /**
   * @brief Checks if two paths refer to the same file system entity.
   * @param path1 The first path.
   * @param path2 The second path.
   * @return True if the file types and sizes are equal, false otherwise.
   */
  static bool equivalent (path const &path1, path const &path2);

  /**
   * @brief Retrieves the size of a regular file in bytes.
   * @param path_arg The `path_arg` object representing the file.
   * @return A `filesystem_result<std::uintmax_t>`: `ok(size)` on success,
   * `err` on failure.
   */
  static filesystem_result<std::uintmax_t> file_size (path const &path_arg);

  /**
   * @brief Retrieves the last write time of a file or directory.
   * @param path_arg The `path_arg` object representing the file system entry.
   * @return A `filesystem_result<std::time_t>`: `ok(time)` on success, `err`
   * on failure.
   */
  static filesystem_result<std::time_t> last_write_time (path const &path_arg);

  /**
   * @brief Sets the last write time of a file or directory.
   * @param path_arg The `path_arg` object representing the file system entry.
   * @param new_time The new `std::time_t` value to set as the last write time.
   * @return A `filesystem_result<void>`: `ok()` on success, `err(error_code)`
   * on failure.
   */
  static filesystem_result<void> last_write_time (path const &path_arg,
                                                  std::time_t new_time);

  /**
   * @brief Sets the permissions of a file or directory.
   * @param path_arg The `path_arg` object representing the file system entry.
   * @param prms The `perms` flags representing the new permissions to apply.
   * @return A `filesystem_result<void>`: `ok()` on success, `err(error_code)`
   * on failure.
   */

  static filesystem_result<void> permissions (path const &path_arg,
                                              perms prms);
  /**
   * @brief Reads the target of a symbolic link.
   * @param path_arg The `path_arg` object representing the symbolic link.
   * @return A `filesystem_result<path>`: `ok(target_path)` on success, `err`
   * on failure.
   */

  static filesystem_result<path> read_symlink (path const &path_arg);

  /**
   * @brief Removes a file or an empty directory at the specified path_arg.
   * @param path_arg The `path_arg` object representing the file or directory
   * to remove.
   * @return A `filesystem_result<bool>`: `ok(true)` if removed, `ok(false)` if
   * not found, `err` on failure (on Windows also a path that is not valid
   * UTF-8: it is refused, not "not found").
   */
  static filesystem_result<bool> remove (path const &path_arg);

  /**
   * @brief Recursively removes a file or a directory and all its contents.
   * @param path_arg The `path_arg` object representing the file or directory
   * to remove.
   * @return A `filesystem_result<std::uintmax_t>`: `ok(count)` of removed
   * items, `err` on failure.
   */
  static filesystem_result<std::uintmax_t> remove_all (path const &path_arg);

  /**
   * @brief Renames or moves a file or directory.
   * @param from The `path_arg` object representing the source file or
   * directory.
   * @param to_ The `path_arg` object representing the new name/location.
   * @return A `filesystem_result<void>`: `ok()` on success, `err(error_code)`
   * on failure.
   */
  static filesystem_result<void> rename (path const &from, path const &to_);

  /**
   * @brief Replaces the content of a file without ever leaving it truncated.
   * @details Creates the parent directory when it does not exist, writes
   * `content` to the target path + `KTEMPORARY_FILE_SUFFIX` in the same
   * directory, closes it, and renames it over the target with `rename`
   * (which replaces an existing file on Windows too). The temporary file
   * on Windows uses a wide name even with a narrow-only stream library.
   * If opening, writing, closing or renaming fails, the temporary file is
   * removed when this call created it. The target keeps its previous
   * content (or stays absent) and the call returns the error.
   * @note The renamed file is a new file: it gets the default permissions of
   * a new file, and a symbolic link at the target is replaced by a regular
   * file instead of being followed. An existing directory or a file that
   * cannot be written at the temporary path makes the call fail. The
   * temporary name is fixed, so concurrent writers of one file need their
   * own synchronization.
   * @param path_arg The file to replace.
   * @param content The complete new content.
   * @param mode Whether the temporary file is opened in text or binary mode.
   * @return A `filesystem_result<void>`: `ok()` if the target holds `content`,
   * `err(error_code)` otherwise (`errno` of the failed step, `EINVAL` for an
   * empty path, `EIO` when the step set no `errno`, `ERROR_INVALID_NAME` on
   * Windows for a path that is not valid UTF-8). An embedded NUL in the
   * name returns `ERROR_INVALID_NAME` on Windows or `EINVAL` on POSIX
   * before opening any file. Does not throw.
   */
  static filesystem_result<void>
  replace_file_content (path const &path_arg, std::string const &content,
                        write_mode mode) LUMEX_NOEXCEPT;

  /**
   * @brief Changes the size of a regular file.
   * @param path_arg The `path_arg` object representing the file to resize.
   * @param new_size The desired new size of the file in bytes.
   * @return A `filesystem_result<void>`: `ok()` on success, `err(error_code)`
   * on failure.
   */
  static filesystem_result<void> resize_file (path const &path_arg,
                                              std::uintmax_t new_size);

  /**
   * @brief Moves a file from one location to another.
   * @param from The `path_arg` object representing the source file.
   * @param to_path The `path_arg` object representing the destination path_arg
   * for the file.
   * @return A `filesystem_result<void>`: `ok()` on success, `err(error_code)`
   * on failure.
   */
  static filesystem_result<void> move_file (path const &from,
                                            path const &to_path);

  /**
   * @brief Moves a directory and its contents from one location to another.
   * @param from The `path_arg` object representing the source directory.
   * @param to_path The `path_arg` object representing the destination path_arg
   * for the directory.
   * @return A `filesystem_result<void>`: `ok()` on success, `err(error_code)`
   * on failure.
   */
  static filesystem_result<void> move_directory (path const &from,
                                                 path const &to_path);

  /**
   * @brief Retrieves information about the free and total space on the
   * filesystem.
   * @param path_arg The `path_arg` object representing a file or directory
   * within the target filesystem.
   * @return A `filesystem_result<space_info>`: `ok(space_info)` on success,
   * `err` on failure.
   */
  static filesystem_result<space_info> space (path const &path_arg);

  /**
   * @brief Returns the status of the file or directory at the specified
   * path_arg, following symbolic links.
   * @param path_arg The `path_arg` object of the file or directory.
   * @return A `filesystem_result<file_status>` containing the file status.
   */
  static filesystem_result<file_status> status (path const &path_arg);

  /**
   * @brief Returns the status of the file or directory at the specified
   * path_arg, without following symbolic links.
   * @param path_arg The `path_arg` object of the file or directory.
   * @return A `filesystem_result<file_status>` containing the file status.
   */
  static filesystem_result<file_status> symlink_status (path const &path_arg);

  /**
   * @brief Retrieves the path_arg to the system's temporary directory.
   * @return A `filesystem_result<path>`: `ok(temp_path)` on success, `err` on
   * failure.
   */
  static filesystem_result<path> temp_directory_path ();

  /**
   * @brief Converts a `std::string` (UTF-8 encoded) to a `std::wstring`.
   * @details The same on every platform and in every C locale
   * (`lumex::core::unicode::convert::to_wide`; UTF-16 where `wchar_t` has 2
   * bytes, UTF-32 where it has 4). Invalid input is not an error: ill-formed
   * UTF-8 (a byte that does not start a complete sequence, an overlong form, a
   * surrogate, a value above U+10FFFF) is skipped, whereas
   * `MultiByteToWideChar` writes U+FFFD for it. The operations on a path do
   * not use this skipping on Windows: they use `to_wide_path`, which refuses
   * such a path.
   * @param str The `std::string` to convert.
   * @return A `std::wstring` representation.
   */
  static std::wstring to_wide_string (std::string const &str);

#if defined(LUMEX_OS_WINDOWS)
  /**
   * @brief Windows only: the wide form of a path for a Win32 call, refusing a
   * path that is not valid UTF-8.
   * @details The one place where this module (and `core/interprocess`) turns
   * a path into the `wchar_t` string of a `...W` function. Valid UTF-8 is
   * strict: no stray or truncated sequence, no overlong form, no surrogate and
   * nothing above U+10FFFF. Unlike `to_wide_string` and `path::wstring ()` it
   * does not skip what it cannot decode, because the skipped name is the name
   * of another file. Long absolute drive and UNC paths use the extended
   * Windows syntax, including the space reserved for an 8.3 name when
   * creating a directory. Relative paths keep their ordinary syntax.
   * @param path_arg The path.
   * @return `ok(wide)` for a valid path (an empty path gives an empty string),
   * `err(ERROR_INVALID_NAME)` for another.
   */
  static filesystem_result<std::wstring> to_wide_path (path const &path_arg);
#endif

  /**
   * @brief Converts a `std::wstring` to a `std::string` (UTF-8 encoded).
   * @details The same on every platform and in every C locale
   * (`lumex::core::unicode::convert::to_utf8`). Invalid input is not an
   * error: a unit that cannot be decoded (an unpaired surrogate where
   * `wchar_t` has 2 bytes, a surrogate code point or a value above U+10FFFF
   * where it has 4) is skipped, whereas `WideCharToMultiByte` writes U+FFFD
   * for it.
   * @param wstr The `std::wstring` to convert.
   * @return A `std::string` representation.
   */
  static std::string from_wide_string (std::wstring const &wstr);

  // =================== path operations ===================
  /**
   * @brief Converts a path_arg to its absolute form.
   * @param path_arg The `path_arg` object to convert.
   * @return An absolute `path_arg` object.
   */
  static path absolute (path const &path_arg);

  /**
   * @brief Returns the canonical (absolute, resolved) form of a path_arg.
   * @param path_arg The `path_arg` object to canonicalize.
   * @return A canonical `path_arg` object; an empty one when the system
   * cannot resolve it (on Windows also a path that is not valid UTF-8).
   */
  static path canonical (path const &path_arg);

  /**
   * @brief Returns the weakly canonical form of a path_arg.
   * @param path_arg The `path_arg` object to process.
   * @return A weakly canonical `path_arg` object.
   */
  static path weakly_canonical (path const &path_arg);

  /**
   * @brief Constructs a relative path_arg from `path_arg` to `base`.
   * @param path_arg The `path_arg` object to make relative.
   * @param base The `path_arg` object to make `path_arg` relative to.
   * @return A `path_arg` object representing the relative path_arg.
   */
  static path relative (path const &path_arg, path const &base);

  /**
   * @brief Constructs a proximate path_arg from `path_arg` to `base`.
   * @param path_arg The `path_arg` object to make proximate.
   * @param base The `path_arg` object to make `path_arg` proximate to.
   * @return A `path_arg` object representing the proximate path_arg.
   */
  static path proximate (path const &path_arg, path const &base);

  // =================== Convenience directory iteration ===================
  /**
   * @brief Retrieves a vector of all `directory_entry` objects within the
   * specified directory.
   * @param path_arg The `path_arg` object representing the directory.
   * @return A `std::vector` of `directory_entry` objects.
   */
  static std::vector<directory_entry>
  directory_contents (path const &path_arg);

  /**
   * @brief Retrieves a vector of all `path_arg` objects within the specified
   * directory.
   * @param path_arg The `path_arg` object representing the directory.
   * @return A `filesystem_result<std::vector<path>>` containing paths of all
   * entries, or an error.
   */
  static filesystem_result<std::vector<path>>
  directory_paths (path const &path_arg);

  // =================== Custom own methods (not from standard)
  // ===================
  /**
   * @brief Returns the path of the running executable.
   * @details On Windows the buffer grows to hold the complete module name.
   * An invalid UTF-16 name cannot be represented by a UTF-8 path.
   * @return The executable path, or an empty path on failure.
   */
  static path get_exe_path ();

  /**
   * @brief Acquire an exclusive lock on a directory to prevent its deletion.
   *
   * On Windows, opens the directory handle without FILE_SHARE_DELETE;
   * on POSIX, creates a hidden ".lock" file inside the directory and
   * applies a write lock via `fcntl`.
   *
   * @param path_arg filesystem path_arg to the directory to lock.
   */
  static void lock_directory (path const &path_arg);

  /**
   * @brief Check if a file is readable by the current process.
   * @param path_arg The filesystem path_arg to check.
   * @return `true` if the file exists, has read permissions, and can be opened
   * for reading; `false` otherwise.
   * @note Logs warnings to `std::cerr` for failures (non-existent file,
   * missing permissions, or open errors).
   */
  static bool is_readable (path const &path_arg);

  /**
   * @brief Overload of `is_readable` that accepts a C-style string path_arg.
   * @param path_str The null-terminated C-string filesystem path_arg to check.
   * @return `true` if the file is readable, `false` otherwise.
   */
  static bool
  is_readable (char const *path_str)
  {
    return is_readable (path (path_str));
  }

  /**
   * @brief Overload of `is_readable` that accepts a `std::string` path_arg.
   * @param path_str The `std::string` filesystem path_arg to check.
   * @return `true` if the file is readable, `false` otherwise.
   */
  static bool
  is_readable (std::string const &path_str)
  {
    return is_readable (path (path_str));
  }

  /**
   * @brief Check if a file is writable by the current process.
   * @param path_arg The filesystem path_arg to check.
   * @return `true` if the file exists, has write permissions, and can be
   * opened for writing; `false` otherwise.
   * @note Logs warnings to `std::cerr` for failures (non-existent file,
   * missing permissions, or open errors).
   */
  static bool is_writable (path const &path_arg);

  /**
   * @brief Overload of `is_writable` that accepts a C-style string path_arg.
   * @param path_str The null-terminated C-string filesystem path_arg to check.
   * @return `true` if the file is writable, `false` otherwise.
   */
  static bool
  is_writable (char const *path_str)
  {
    return is_writable (path (path_str));
  }

  /**
   * @brief Overload of `is_writable` that accepts a `std::string` path_arg.
   * @param path_str The `std::string` filesystem path_arg to check.
   * @return `true` if the file is writable, `false` otherwise.
   */
  static bool
  is_writable (std::string const &path_str)
  {
    return is_writable (path (path_str));
  }

  /**
   * @brief Opens a file stream by a UTF-8 path.
   * @details The path is UTF-8 on every platform, as everywhere in this
   * module. A narrow file name given to a stream is read in the ANSI code
   * page on Windows, so a path with Cyrillic (a user profile) opens another
   * file or none. Use these functions instead of `stream.open (name)` for a
   * name that is a `lumex::path` or any UTF-8 text. Where the name goes to the
   * standard library as it is:
   * - Windows with the MSVC library (cl.exe, clang-cl), with libstdc++ that
   *   has `_wfopen` (MinGW) and with libc++ that defines
   *   `_LIBCPP_HAS_OPEN_WITH_WCHAR`: the strict UTF-16 name, a `wchar_t`
   *   overload of `open`.
   * - Windows with another library: the narrow name (the library has no wide
   *   overload), checked to be valid UTF-8 first.
   * - POSIX: the bytes of the path (the file system takes them as they are).
   *
   * On Windows a path that is not valid UTF-8 is refused with
   * `ERROR_INVALID_NAME` (as `to_wide_path` does): the name of the skipped
   * bytes would be the name of another file. The stream gets `failbit` then,
   * as after any failed `open`.
   * @param stream The stream to open. A stream that is already open is a
   * failure (`EBUSY`, `failbit`), and it stays open on its old file.
   * @param path_arg The UTF-8 path.
   * @param mode The open mode; the default is that of the stream's own
   * constructor (`in`, `out` or `in | out`).
   * @return `ok()` when the stream is open; otherwise `err(code)`: `errno` of
   * the failed open (`EIO` when it set none), `EBUSY` for a stream that is
   * open, or `ERROR_INVALID_NAME` on Windows for an invalid path. The stream
   * has `failbit` set on every failure.
   */
  static filesystem_result<void>
  open_stream (std::ifstream &stream, path const &path_arg,
               std::ios_base::openmode mode = std::ios_base::in);

  /// @brief Opens an output stream using the same path conversion
  /// and error handling as the input stream overload.
  /// @param stream The stream to open. An open stream stays on its file.
  /// @param path_arg The UTF-8 path.
  /// @param mode The open mode.
  /// @return Success or the error code. Failure sets `failbit`.
  static filesystem_result<void>
  open_stream (std::ofstream &stream, path const &path_arg,
               std::ios_base::openmode mode = std::ios_base::out);

  /// @brief Opens a bidirectional stream using the same path conversion
  /// and error handling as the input stream overload.
  /// @param stream The stream to open. An open stream stays on its file.
  /// @param path_arg The UTF-8 path.
  /// @param mode The open mode.
  /// @return Success or the error code. Failure sets `failbit`.
  static filesystem_result<void>
  open_stream (std::fstream &stream, path const &path_arg,
               std::ios_base::openmode mode
               = std::ios_base::in | std::ios_base::out);

  /**
   * @brief Check if a file is both readable and writable by the current
   * process.
   * @param path_arg The filesystem path_arg to check.
   * @return `true` if `isReadable(path_arg) && isWritable(path_arg)`; `false`
   * otherwise.
   */
  static bool is_accessible (path const &path_arg);

  /**
   * @brief Overload of `is_accessible` that accepts a C-style string path_arg.
   * @param path_str The null-terminated C-string filesystem path_arg to check.
   * @return `true` if the file is accessible, `false` otherwise.
   */
  static bool
  is_accessible (char const *path_str)
  {
    return is_accessible (path (path_str));
  }

  /**
   * @brief Overload of `is_accessible` that accepts a `std::string` path_arg.
   * @param path_str The `std::string` filesystem path_arg to check.
   * @return `true` if the file is accessible, `false` otherwise.
   */
  static bool
  is_accessible (std::string const &path_str)
  {
    return is_accessible (path (path_str));
  }

private:
  // =================== OS-specific implementations ===================
#if defined(LUMEX_OS_WINDOWS)
  static filesystem_result<file_status>
  get_file_status_windows (path const &,
                           bool); ///< Internal helper for Windows file status.
#else
  static filesystem_result<file_status>
  get_file_status_posix (path const &,
                         bool); ///< Internal helper for POSIX file status.
#endif
};

// =================== path_arg non-member operators implementation
// ===================
/**
 * @brief Equality comparison operator for `path_arg`.
 * @param lhs The left-hand side `path_arg` object.
 * @param rhs The right-hand side `path_arg` object.
 * @return True if the paths are equal, false otherwise.
 */
inline bool
operator== (path const &lhs, path const &rhs)
{
  return lhs.m_path == rhs.m_path;
}

/**
 * @brief Inequality comparison operator for `path`.
 * @param lhs The left-hand side `path` object.
 * @param rhs The right-hand side `path` object.
 * @return True if the paths are not equal, false otherwise.
 */
inline bool
operator!= (path const &lhs, path const &rhs)
{
  return !(lhs == rhs);
}

/**
 * @brief Less-than comparison operator for `path`.
 * @param lhs The left-hand side `path` object.
 * @param rhs The right-hand side `path` object.
 * @return True if the left-hand side path is lexicographically less than the
 * right-hand side path, false otherwise.
 */
inline bool
operator< (path const &lhs, path const &rhs)
{
  return lhs.m_path < rhs.m_path;
}

/**
 * @brief Less-than-or-equal comparison operator for `path`.
 * @param lhs The left-hand side `path` object.
 * @param rhs The right-hand side `path` object.
 * @return True if the left-hand side path is lexicographically less than or
 * equal to the right-hand side path, false otherwise.
 */
inline bool
operator<= (path const &lhs, path const &rhs)
{
  return !(rhs < lhs);
}

/**
 * @brief Greater-than comparison operator for `path`.
 * @param lhs The left-hand side `path` object.
 * @param rhs The right-hand side `path` object.
 * @return True if the left-hand side path is lexicographically greater than
 * the right-hand side path, false otherwise.
 */
inline bool
operator> (path const &lhs, path const &rhs)
{
  return rhs < lhs;
}

/**
 * @brief Greater-than-or-equal comparison operator for `path`.
 * @param lhs The left-hand side `path` object.
 * @param rhs The right-hand side `path` object.
 * @return True if the left-hand side path is lexicographically greater than or
 * equal to the right-hand side path, false otherwise.
 */
inline bool
operator>= (path const &lhs, path const &rhs)
{
  return !(lhs < rhs);
}

/**
 * @brief path concatenation operator.
 * @param lhs The left-hand side `path` object.
 * @param rhs The right-hand side `path` object.
 * @return A new `path` object representing the concatenation of `lhs` and
 * `rhs`.
 */
inline path
operator/ (path const &lhs, path const &rhs)
{
  path result = lhs;
  result /= rhs;
  return result;
}

/**
 * @brief path concatenation operator with a `std::string`.
 * @param lhs The left-hand side `path` object.
 * @param rhs The `std::string` to append.
 * @return A new `path` object representing the concatenation.
 */
inline path
operator/ (path const &lhs, std::string const &rhs)
{
  path result = lhs;
  result /= rhs;
  return result;
}

/**
 * @brief path concatenation operator with a C-style string.
 * @param lhs The left-hand side `path` object.
 * @param rhs The null-terminated C-string to append.
 * @return A new `path` object representing the concatenation.
 */
inline path
operator/ (path const &lhs, char const *rhs)
{
  path result = lhs;
  result /= rhs;
  return result;
}

/**
 * @brief path concatenation operator with `std::string` as left operand.
 * @param lhs The `std::string` left-hand side.
 * @param rhs The right-hand side `path` object.
 * @return A new `path` object representing the concatenation.
 */
inline path
operator/ (std::string const &lhs, path const &rhs)
{
  return path (lhs) / rhs;
}

/**
 * @brief path concatenation operator with C-style string as left operand.
 * @param lhs The null-terminated C-string left-hand side.
 * @param rhs The right-hand side `path` object.
 * @return A new `path` object representing the concatenation.
 */
inline path
operator/ (char const *lhs, path const &rhs)
{
  return path (lhs) / rhs;
}

#if LUMEX_HAS_STD_PATH_CONVERSION
// =================== std::filesystem::path (C++17) ===================
// The two path classes convert to each other, so an operator with one of each
// would be ambiguous between the operators of this library and those of the
// standard library (and, for `/`, between the overloads for `path` and for
// `std::string`, which the standard path converts to on POSIX). These
// templates accept exactly `std::filesystem::path` and are the better match.
namespace detail
{
/// @brief Builds a `path` from a `std::filesystem::path` (see `path`).
template <class StdPath>
inline path
path_from_standard (StdPath const &source)
{
#if defined(LUMEX_OS_WINDOWS)
  return path (lumex_filesystem::from_wide_string (source.wstring ()));
#else
  return path (source.string ());
#endif
}

/// @brief Builds a `std::filesystem::path` from a `path` (see `path`).
template <class StdPath>
inline StdPath
path_to_standard (path const &source)
{
#if defined(LUMEX_OS_WINDOWS)
  return StdPath (source.wstring ());
#else
  return StdPath (source.string ());
#endif
}
} // namespace detail

/**
 * @brief Compares a `path` with a `std::filesystem::path`: `lhs == rhs`.
 * @details The standard path is converted to a `path` and the comparison is
 * the one of this library, in both orders of the operands.
 * @tparam StdPath Only `std::filesystem::path` is accepted.
 * @return `true` if the left path is equal to the right one.
 */
template <class StdPath,
          typename std::enable_if<
              std::is_same<StdPath, std::filesystem::path>::value, int>::type
          = 0>
inline bool
operator== (path const &lhs, StdPath const &rhs)
{
  return lhs == path (rhs);
}

/**
 * @brief Compares a `std::filesystem::path` with a `path`: `lhs == rhs`.
 * @details The standard path is converted to a `path` and the comparison is
 * the one of this library, in both orders of the operands.
 * @tparam StdPath Only `std::filesystem::path` is accepted.
 * @return `true` if the left path is equal to the right one.
 */
template <class StdPath,
          typename std::enable_if<
              std::is_same<StdPath, std::filesystem::path>::value, int>::type
          = 0>
inline bool
operator== (StdPath const &lhs, path const &rhs)
{
  return path (lhs) == rhs;
}

/**
 * @brief Compares a `path` with a `std::filesystem::path`: `lhs != rhs`.
 * @details The standard path is converted to a `path` and the comparison is
 * the one of this library, in both orders of the operands.
 * @tparam StdPath Only `std::filesystem::path` is accepted.
 * @return `true` if the left path is not equal to the right one.
 */
template <class StdPath,
          typename std::enable_if<
              std::is_same<StdPath, std::filesystem::path>::value, int>::type
          = 0>
inline bool
operator!= (path const &lhs, StdPath const &rhs)
{
  return lhs != path (rhs);
}

/**
 * @brief Compares a `std::filesystem::path` with a `path`: `lhs != rhs`.
 * @details The standard path is converted to a `path` and the comparison is
 * the one of this library, in both orders of the operands.
 * @tparam StdPath Only `std::filesystem::path` is accepted.
 * @return `true` if the left path is not equal to the right one.
 */
template <class StdPath,
          typename std::enable_if<
              std::is_same<StdPath, std::filesystem::path>::value, int>::type
          = 0>
inline bool
operator!= (StdPath const &lhs, path const &rhs)
{
  return path (lhs) != rhs;
}

/**
 * @brief Compares a `path` with a `std::filesystem::path`: `lhs < rhs`.
 * @details The standard path is converted to a `path` and the comparison is
 * the one of this library, in both orders of the operands.
 * @tparam StdPath Only `std::filesystem::path` is accepted.
 * @return `true` if the left path is less than the right one.
 */
template <class StdPath,
          typename std::enable_if<
              std::is_same<StdPath, std::filesystem::path>::value, int>::type
          = 0>
inline bool
operator< (path const &lhs, StdPath const &rhs)
{
  return lhs < path (rhs);
}

/**
 * @brief Compares a `std::filesystem::path` with a `path`: `lhs < rhs`.
 * @details The standard path is converted to a `path` and the comparison is
 * the one of this library, in both orders of the operands.
 * @tparam StdPath Only `std::filesystem::path` is accepted.
 * @return `true` if the left path is less than the right one.
 */
template <class StdPath,
          typename std::enable_if<
              std::is_same<StdPath, std::filesystem::path>::value, int>::type
          = 0>
inline bool
operator< (StdPath const &lhs, path const &rhs)
{
  return path (lhs) < rhs;
}

/**
 * @brief Compares a `path` with a `std::filesystem::path`: `lhs <= rhs`.
 * @details The standard path is converted to a `path` and the comparison is
 * the one of this library, in both orders of the operands.
 * @tparam StdPath Only `std::filesystem::path` is accepted.
 * @return `true` if the left path is less than or equal to the right one.
 */
template <class StdPath,
          typename std::enable_if<
              std::is_same<StdPath, std::filesystem::path>::value, int>::type
          = 0>
inline bool
operator<= (path const &lhs, StdPath const &rhs)
{
  return lhs <= path (rhs);
}

/**
 * @brief Compares a `std::filesystem::path` with a `path`: `lhs <= rhs`.
 * @details The standard path is converted to a `path` and the comparison is
 * the one of this library, in both orders of the operands.
 * @tparam StdPath Only `std::filesystem::path` is accepted.
 * @return `true` if the left path is less than or equal to the right one.
 */
template <class StdPath,
          typename std::enable_if<
              std::is_same<StdPath, std::filesystem::path>::value, int>::type
          = 0>
inline bool
operator<= (StdPath const &lhs, path const &rhs)
{
  return path (lhs) <= rhs;
}

/**
 * @brief Compares a `path` with a `std::filesystem::path`: `lhs > rhs`.
 * @details The standard path is converted to a `path` and the comparison is
 * the one of this library, in both orders of the operands.
 * @tparam StdPath Only `std::filesystem::path` is accepted.
 * @return `true` if the left path is greater than the right one.
 */
template <class StdPath,
          typename std::enable_if<
              std::is_same<StdPath, std::filesystem::path>::value, int>::type
          = 0>
inline bool
operator> (path const &lhs, StdPath const &rhs)
{
  return lhs > path (rhs);
}

/**
 * @brief Compares a `std::filesystem::path` with a `path`: `lhs > rhs`.
 * @details The standard path is converted to a `path` and the comparison is
 * the one of this library, in both orders of the operands.
 * @tparam StdPath Only `std::filesystem::path` is accepted.
 * @return `true` if the left path is greater than the right one.
 */
template <class StdPath,
          typename std::enable_if<
              std::is_same<StdPath, std::filesystem::path>::value, int>::type
          = 0>
inline bool
operator> (StdPath const &lhs, path const &rhs)
{
  return path (lhs) > rhs;
}

/**
 * @brief Compares a `path` with a `std::filesystem::path`: `lhs >= rhs`.
 * @details The standard path is converted to a `path` and the comparison is
 * the one of this library, in both orders of the operands.
 * @tparam StdPath Only `std::filesystem::path` is accepted.
 * @return `true` if the left path is greater than or equal to the right one.
 */
template <class StdPath,
          typename std::enable_if<
              std::is_same<StdPath, std::filesystem::path>::value, int>::type
          = 0>
inline bool
operator>= (path const &lhs, StdPath const &rhs)
{
  return lhs >= path (rhs);
}

/**
 * @brief Compares a `std::filesystem::path` with a `path`: `lhs >= rhs`.
 * @details The standard path is converted to a `path` and the comparison is
 * the one of this library, in both orders of the operands.
 * @tparam StdPath Only `std::filesystem::path` is accepted.
 * @return `true` if the left path is greater than or equal to the right one.
 */
template <class StdPath,
          typename std::enable_if<
              std::is_same<StdPath, std::filesystem::path>::value, int>::type
          = 0>
inline bool
operator>= (StdPath const &lhs, path const &rhs)
{
  return path (lhs) >= rhs;
}

/**
 * @brief Concatenation of a `path` and a `std::filesystem::path`: `lhs / rhs`.
 * @tparam StdPath Only `std::filesystem::path` is accepted.
 * @return A `path`: the result has the type of the left operand.
 */
template <class StdPath,
          typename std::enable_if<
              std::is_same<StdPath, std::filesystem::path>::value, int>::type
          = 0>
inline path
operator/ (path const &lhs, StdPath const &rhs)
{
  return lhs / path (rhs);
}

/**
 * @brief Concatenation of a `std::filesystem::path` and a `path`: `lhs / rhs`.
 * @tparam StdPath Only `std::filesystem::path` is accepted.
 * @return A `std::filesystem::path`: the result has the type of the left
 * operand, and the standard `/` does the concatenation.
 */
template <class StdPath,
          typename std::enable_if<
              std::is_same<StdPath, std::filesystem::path>::value, int>::type
          = 0>
inline StdPath
operator/ (StdPath const &lhs, path const &rhs)
{
  return lhs / detail::path_to_standard<StdPath> (rhs);
}
#endif

/**
 * @brief Checks if a file exists at the specified path
 * @param path_arg Path to the file
 * @return True if the file exists, false otherwise (also on Windows for a path
 * that is not valid UTF-8)
 */
LUMEX_PUBLIC_API
bool is_file_exists (std::string const &path_arg);

/**
 * @brief Checks if a file or directory name is valid
 * @param name Name to check
 * @throws std::invalid_argument if the name contains invalid characters or is
 * reserved
 */
LUMEX_PUBLIC_API void check_name (std::string const &name);

/**
 * @brief Filters name, replacing invalid characters with '_' (noexcept
 * wrapper)
 * @param name Original name
 * @param defaultValue Returned if name is empty or completely invalid
 * @return Sanitized name or defaultValue
 */
LUMEX_PUBLIC_API std::string sanitize_name (
    std::string const &name, // NOLINT(bugprone-easily-swappable-parameters)
    std::string const &defaultValue = "unnamed") LUMEX_NOEXCEPT;
/**
 * @brief Stream insertion operator for `lumex::path`.
 * @details Allows printing `path` objects directly to `std::ostream` (e.g.,
 * `std::cout`). Declared in the namespace of the class, so that
 * argument-dependent lookup finds it from any namespace.
 * @param out The output stream.
 * @param path_arg The `lumex::path` object to print.
 * @return A reference to the output stream.
 */
inline std::ostream &
operator<< (std::ostream &out, path const &path_arg)
{
  out << path_arg.string ();
  return out;
}

/**
 * @brief Stream insertion operator for `lumex::directory_entry`.
 * @details Allows printing `directory_entry` objects directly to
 * `std::ostream` (e.g., `std::cout`). It prints the path_arg string of the
 * entry.
 * @param out The output stream.
 * @param entry The `lumex::directory_entry` object to print.
 * @return A reference to the output stream.
 */
inline std::ostream &
operator<< (std::ostream &out, directory_entry const &entry)
{
  out << entry.path ().string ();
  return out;
}

} // namespace fs
} // namespace filesystem
} // namespace core
} // namespace lumex

// Convenience type aliases
namespace lumex
{
/**
 * @brief Global alias for
 * `lumex::core::filesystem::fs::lumex_filesystem::path`.
 * @details This allows `path` to be used without full namespace qualification.
 */
using path = core::filesystem::fs::path;

/**
 * @brief Global alias for
 * `lumex::core::filesystem::fs::lumex_filesystem::directory_entry`.
 * @details This allows `directory_entry` to be used without full namespace
 * qualification.
 */
using directory_entry = core::filesystem::fs::directory_entry;

/**
 * @brief Global alias for
 * `lumex::core::filesystem::fs::lumex_filesystem::directory_iterator`.
 * @details This allows `directory_iterator` to be used without full namespace
 * qualification.
 */
using directory_iterator = core::filesystem::fs::directory_iterator;

/**
 * @brief Global alias for
 * `lumex::core::filesystem::fs::lumex_filesystem::file_type`.
 * @details This allows `file_type` to be used without full namespace
 * qualification.
 */
using file_type = core::filesystem::fs::file_type;

/**
 * @brief Global alias for
 * `lumex::core::filesystem::fs::lumex_filesystem::file_status`.
 * @details This allows `file_status` to be used without full namespace
 * qualification.
 */
using file_status = core::filesystem::fs::file_status;

/**
 * @brief Global alias for
 * `lumex::core::filesystem::fs::lumex_filesystem::perms`.
 * @details This allows `perms` to be used without full namespace
 * qualification.
 */
using perms = core::filesystem::fs::perms;

/**
 * @brief Global alias for `lumex::core::filesystem::fs::write_mode`.
 * @details This allows `write_mode` to be used without full namespace
 * qualification.
 */
using write_mode = core::filesystem::fs::write_mode;

/**
 * @brief Global alias for
 * `lumex::core::filesystem::fs::lumex_filesystem::space_info`.
 * @details This allows `space_info` to be used without full namespace
 * qualification.
 */
using space_info = core::filesystem::fs::space_info;

/**
 * @brief Global alias for
 * `lumex::core::filesystem::fs::lumex_filesystem::lumex_filesystem`.
 * @details This allows `filesystem` to be used without full namespace
 * qualification.
 */
using filesystem = core::filesystem::fs::lumex_filesystem;

/**
 * @brief Global alias for
 * `lumex::core::filesystem::fs::lumex_filesystem::filesystem_result`.
 * @details This allows `filesystem_result` to be used without full namespace
 * qualification.
 * @tparam T The type of the value held by the result.
 */
template <typename T>
using filesystem_result = core::filesystem::fs::filesystem_result<T>;
} // namespace lumex

#if defined(__clang__)
#pragma clang diagnostic pop
#endif

#endif // !LUMEX_CORE_FILESYSTEM_FS_HPP
