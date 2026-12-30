// Windows DbgHelp synchronization across independently compiled callers.
#if defined(_WIN32)
#include <string>
#include <thread>

#include <gtest/gtest.h>
#include <windows.h>

#include <dbghelp.h>

#include "lumex/core/utility/debug/LumexDebug.hpp"
#include "lumex/core/utility/debug/detail/LumexDbgHelp.hpp"
#include "lumex/tests/support/LumexTestCyrillicCopy.hpp"

std::string capture_from_other_unit ();

namespace
{
using lumex::core::utility::debug::detail::dbghelp_lock;
using lumex::core::utility::debug::detail::dbghelp_object_name;

TEST (LumexDbgHelpTest, ObjectNameUsesUnpaddedDecimalProcessId)
{
  auto const zero = dbghelp_object_name (L"Test.", 0);
  auto const power = dbghelp_object_name (L"Test.", 1000);
  auto const maximum = dbghelp_object_name (L"Test.", MAXDWORD);
  EXPECT_STREQ (zero.data (), L"Test.0");
  EXPECT_STREQ (power.data (), L"Test.1000");
  ASSERT_EQ (maximum.back (), L'\0');
  EXPECT_STREQ (maximum.data (), L"Test.4294967295");
}

TEST (LumexDbgHelpTest, LockKeepsTheProcessMutexAndEventNames)
{
  dbghelp_lock const lock (0);
  ASSERT_TRUE (lock);
  std::wstring const pid = std::to_wstring (GetCurrentProcessId ());
  HANDLE const mutex = OpenMutexW (SYNCHRONIZE, FALSE,
                                   (L"Local\\Lumex.DbgHelp." + pid).c_str ());
  ASSERT_NE (mutex, nullptr);
  EXPECT_TRUE (CloseHandle (mutex));
  HANDLE const marker = OpenEventW (
      SYNCHRONIZE, FALSE, (L"Local\\Lumex.DbgHelp.Active." + pid).c_str ());
  ASSERT_NE (marker, nullptr);
  EXPECT_TRUE (CloseHandle (marker));
}

TEST (LumexDbgHelpTest, RecursionAndCompetingTryLockFailUntilRelease)
{
  {
    dbghelp_lock const first;
    ASSERT_TRUE (first);
    dbghelp_lock const nested (0);
    EXPECT_FALSE (nested);
    EXPECT_FALSE (nested.ensure_symbols ());
    EXPECT_EQ (capture_from_other_unit ().find ("  #0: [0x"), 0U);
    EXPECT_EQ (lumex::core::utility::debug::capture_stack_trace (0, -1).find (
                   "  #0:"),
               std::string::npos);
    bool acquired = true;
    std::thread other (
        [&acquired] ()
          {
            dbghelp_lock const contender (0);
            acquired = static_cast<bool> (contender);
          });
    other.join ();
    EXPECT_FALSE (acquired);
  }
  dbghelp_lock const next (0);
  EXPECT_TRUE (next);
}

TEST (LumexDbgHelpTest, ExternalSessionKeepsItsPathAndOptions)
{
  namespace copy = lumex_test::cyrillic_copy;
  if (!copy::is_child ())
    {
      EXPECT_EQ (
          copy::run (copy::self_directory (),
                     "LumexDbgHelpTest.ExternalSessionKeepsItsPathAndOptions"),
          0);
      return;
    }

  HANDLE const process = GetCurrentProcess ();
  std::wstring original (32768, L'\0');
  ASSERT_TRUE (SymInitializeW (process, L".", TRUE));
  ASSERT_TRUE (SymGetSearchPathW (process, &original[0],
                                  static_cast<DWORD> (original.size ())));
  SymSetOptions (SymGetOptions () & ~static_cast<DWORD> (SYMOPT_LOAD_LINES));
  DWORD const options = SymGetOptions ();
  EXPECT_FALSE (capture_from_other_unit ().empty ());
  std::wstring current (32768, L'\0');
  EXPECT_TRUE (SymGetSearchPathW (process, &current[0],
                                  static_cast<DWORD> (current.size ())));
  EXPECT_STREQ (current.c_str (), original.c_str ());
  EXPECT_EQ (SymGetOptions (), options);
  ASSERT_TRUE (SymCleanup (process));

  // The external owner has gone away. A new capture starts a fresh session.
  EXPECT_FALSE (capture_from_other_unit ().empty ());
  EXPECT_TRUE (SymGetSearchPathW (process, &current[0],
                                  static_cast<DWORD> (current.size ())));
  std::wstring const exe = copy::self_path ();
  EXPECT_NE (current.find (exe.substr (0, exe.find_last_of (L"\\/"))),
             std::wstring::npos);
}

TEST (LumexDbgHelpTest, AnotherTranslationUnitReusesTheActiveSession)
{
  HANDLE const process = GetCurrentProcess ();
  std::wstring before (32768, L'\0');
  std::wstring after (32768, L'\0');
  {
    dbghelp_lock const first;
    ASSERT_TRUE (first.ensure_symbols ());
    ASSERT_TRUE (SymGetSearchPathW (process, &before[0],
                                    static_cast<DWORD> (before.size ())));
    ASSERT_TRUE (SymSetSearchPathW (process, L"."));
    ASSERT_TRUE (SymGetSearchPathW (process, &after[0],
                                    static_cast<DWORD> (after.size ())));
  }
  EXPECT_FALSE (capture_from_other_unit ().empty ());
  dbghelp_lock const last;
  ASSERT_TRUE (last);
  std::wstring actual (32768, L'\0');
  EXPECT_TRUE (SymGetSearchPathW (process, &actual[0],
                                  static_cast<DWORD> (actual.size ())));
  EXPECT_STREQ (actual.c_str (), after.c_str ());
  EXPECT_TRUE (SymSetSearchPathW (process, before.c_str ()));
}
} // namespace
#endif
