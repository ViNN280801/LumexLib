// LumexFilesystemLiteral.cxx11.tests.cpp
//
// file_status, space_info, filesystem_result<int> and filesystem_result<void>
// must support constant initialization and trivial destruction from C++11.
// The std::string member keeps path and directory_entry from being literal
// types before C++20. The std::shared_ptr in directory_iterator keeps it
// non-literal even in C++20.
#include <type_traits>

#include <gtest/gtest.h>

#include "lumex/core/filesystem/LumexFilesystem"

namespace
{
using lumex::file_status;
using lumex::file_type;
using lumex::filesystem_result;
using lumex::perms;
using lumex::space_info;

constexpr file_status k_default_status;
constexpr file_status k_typed_status (file_type::directory);
constexpr file_status k_full_status (file_type::regular, perms::unknown);
constexpr filesystem_result<int> k_int_result;
constexpr filesystem_result<void> k_void_result;
constexpr space_info k_space{};

static_assert (std::is_trivially_destructible<file_status>::value,
               "file_status");
static_assert (std::is_trivially_destructible<space_info>::value,
               "space_info");
static_assert (std::is_trivially_destructible<filesystem_result<int>>::value,
               "filesystem_result<int>");
static_assert (std::is_trivially_destructible<filesystem_result<void>>::value,
               "filesystem_result<void>");
} // namespace

TEST (LumexFilesystemLiteralTest, ConstantObjects_AgreeWithTheRunTimeOnes)
{
  EXPECT_EQ (k_default_status.type (), file_type::none);
  EXPECT_EQ (k_default_status.permissions (), perms::unknown);
  EXPECT_EQ (k_typed_status.type (), file_type::directory);
  EXPECT_EQ (k_full_status.type (), file_type::regular);
  EXPECT_TRUE (static_cast<bool> (k_int_result));
  EXPECT_TRUE (static_cast<bool> (k_void_result));
  EXPECT_EQ (k_space.capacity, 0U);
  EXPECT_EQ (k_space.free, 0U);
  EXPECT_EQ (k_space.available, 0U);
}
