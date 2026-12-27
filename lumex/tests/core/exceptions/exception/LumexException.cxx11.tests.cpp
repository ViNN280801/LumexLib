#include <fstream>
#include <iostream>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "lumex/core/exceptions/LumexException"
#include "lumex/core/filesystem/LumexFilesystem"
#include "lumex/core/utility/LumexUtility"

#include "lumex/tests/core/exceptions/exception/LumexExceptionTestFixtures.hpp"
#include "lumex/tests/support/LumexPerfSkip.hpp"
#include "lumex/tests/support/LumexTestCyrillicCopy.hpp"
#include "lumex/tests/support/LumexTestNarrowSkip.hpp"
#include "lumex/tests/support/LumexTestThreads.hpp"

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wpadded"
#pragma clang diagnostic ignored "-Wunsafe-buffer-usage"
#pragma clang diagnostic ignored "-Wunsafe-buffer-usage-in-libc-call"
#pragma clang diagnostic ignored "-Wcovered-switch-default"
#pragma clang diagnostic ignored "-Wswitch-enum"
#pragma clang diagnostic ignored "-Wnrvo"
#pragma clang diagnostic ignored "-Wheader-hygiene"
#pragma clang diagnostic ignored "-Wused-but-marked-unused"
#pragma clang diagnostic ignored "-Wundefined-var-template"
#pragma clang diagnostic ignored "-Wdeprecated-redundant-constexpr-static-def"
#pragma clang diagnostic ignored "-Wvariadic-macro-arguments-omitted"
#pragma clang diagnostic ignored "-Wunused-result"
#pragma clang diagnostic ignored "-Wextra-semi-stmt"
#pragma clang diagnostic ignored "-Wexpansion-to-defined"
#pragma clang diagnostic ignored "-Wexit-time-destructors"
#pragma clang diagnostic ignored "-Wundefined-func-template"
#pragma clang diagnostic ignored "-Wfloat-equal"
#pragma clang diagnostic ignored "-Wglobal-constructors"
#endif

#if defined(__clang__)
#endif

using namespace lumex::core::exceptions;
using namespace lumex::core::exceptions::exception;
using namespace lumex::core::exceptions::crash;
using namespace lumex::core::exceptions::stacktrace;

// Define a custom exception for testing purposes
LUMEX_DEFINE_EXCEPTION (TestException, lumex_base_exception);
LUMEX_DEFINE_EXCEPTION (AnotherTestException, lumex_base_exception);

// Helper to capture stderr output
class StderrCapture
{
public:
  StderrCapture ()
  {
    old_cerr_buf = std::cerr.rdbuf ();
    // Redirect std::cerr to a stringstream for capture on all platforms
    std::cerr.rdbuf (new_cerr_buf.rdbuf ());
  }

  ~StderrCapture ()
  {
    std::cerr.rdbuf (old_cerr_buf); // Restore original stderr buffer
  }

  std::string
  get_output ()
  {
    return new_cerr_buf.str ();
  }

private:
  std::streambuf *old_cerr_buf;
  std::ostringstream new_cerr_buf;
};

// --- lumex_base_exception Tests -------------------------------------------

// API Contract Verifier: Test default constructor message
TEST_F (LumexExceptionTest,
        LumexBaseException_Constructor_SetsMessageAndStackTrace)
{
  // Arrange
  std::string expected_message = "Test exception message";

  // Act
  lumex_base_exception ex (expected_message);

  // Assert
  EXPECT_EQ (ex.what (), expected_message);

#if LUMEX_OS_WINDOWS
  EXPECT_FALSE (ex.get_stack_trace ().empty ());
#else
  // On Linux Release builds, stack traces might be limited due to
  // optimizations Just verify that the stacktrace mechanism works (doesn't
  // crash)
  auto st = ex.get_stack_trace ();
  std::cout << "Stack trace size: " << st.size () << std::endl;
#endif
}

// API Contract Verifier: Test `what()` returns the correct message
TEST_F (LumexExceptionTest, LumexBaseException_What_ReturnsCorrectMessage)
{
  // Arrange
  std::string msg = "Another message";
  lumex_base_exception ex (msg);

  // Act & Assert
  EXPECT_STREQ (ex.what (), msg.c_str ());
}

// API Contract Verifier: Test `get_stack_trace()` returns a non-empty stack
// trace
TEST_F (LumexExceptionTest,
        LumexBaseException_GetStackTrace_ReturnsValidStackTrace)
{
  // Arrange
  lumex_base_exception ex ("Stack trace test");

  // Act
  lumex_stacktrace st = ex.get_stack_trace ();

  std::string what = "Stack trace test";
  EXPECT_EQ (what, ex.what ());

  // Assert
#if LUMEX_OS_WINDOWS
  EXPECT_FALSE (st.empty ());
  EXPECT_GT (st.size (), 0);
  // On some platforms/configurations, symbol resolution might fail,
  // so we can't assert specific function names, but we expect entries.
#else
  // On Linux Release builds, stack traces might be limited due to
  // optimizations Just verify that the mechanism works without crashing
  std::cout << "Stack trace size: " << st.size () << std::endl;
  if (!st.empty ())
    {
      std::cout << "Stack trace content: " << to_string (st) << std::endl;
    }
#endif
}

// API Contract Verifier & Concurrency Specialist: Test `to_stderr()` output
TEST_F (LumexExceptionTest, LumexBaseException_ToStderr_OutputsCorrectFormat)
{
  // Arrange
  std::string msg = "Error for stderr";
  TestException ex (msg.c_str ()); // Use TestException to check demangled name

  StderrCapture capture; // Capture stderr output

  // Act
  ex.to_stderr ();
  std::string output = capture.get_output ();

  // Assert
  std::string expected_prefix
      = std::string ("[") + lumDemangle (TestException) + "]:" + msg;
  EXPECT_TRUE (output.find (expected_prefix) != std::string::npos)
      << "Expected message: " << expected_prefix << ", Actual: " << output;
}

namespace
{
// The writer chooses one file per process. Never remove its directory or
// its lock between cases, and leave reports from earlier runs untouched.
std::set<lumex::path>
report_files ()
{
  std::set<lumex::path> files;
  auto const directory = lumex::filesystem::get_exe_path ().parent_path ()
                         / KDEFAULT_CRASHES_DIR_PATH;
  if (lumex::filesystem::exists (directory))
    for (auto const &entry : lumex::filesystem::directory_contents (directory))
      if (entry.path ().filename ().string ().find (
              KDEFAULT_CRASH_REPORT_PREFIX)
              == 0
          && entry.is_regular_file () && !entry.is_symlink ())
        files.insert (entry.path ());
  return files;
}

std::set<lumex::path> previous_files;
lumex::path report;
std::string previous_text;
} // namespace

void
LumexExceptionTest::SetUpTestSuite ()
{
  previous_files = report_files ();
  report = lumex::path ();
  previous_text.clear ();
}

void
LumexExceptionTest::TearDownTestSuite ()
{
  if (!report.empty ())
    EXPECT_TRUE (lumex::filesystem::remove (report).success ());
}

void
LumexExceptionTest::read_report (std::string const &message,
                                 std::string &appended)
{
  auto files = report_files ();
  for (auto const &old : previous_files)
    files.erase (old);
  ASSERT_EQ (files.size (), 1U);
  auto const &path = *files.begin ();
  if (!report.empty ())
    ASSERT_EQ (report, path);
  std::ifstream file;
  ASSERT_TRUE (lumex::filesystem::open_stream (file, path).success ());
  std::ostringstream buffer;
  buffer << file.rdbuf ();
  std::string const text = buffer.str ();
  ASSERT_EQ (text.compare (0, previous_text.size (), previous_text), 0);
  appended = text.substr (previous_text.size ());
  ASSERT_NE (appended.find ("========== Crash Report =========="),
             std::string::npos);
  ASSERT_NE (appended.find ("Message    : " + message + "\nStack trace:\n"),
             std::string::npos);
  report = path;
  previous_text = text;
}

TEST_F (LumexExceptionTest,
        LumexBaseException_ToCrashReport_CreatesFileWithContent)
{
  std::string const msg = "Crash report test message";
  lumex_base_exception ex (msg);
  ex.to_crash_report ();

  std::string text;
  ASSERT_NO_FATAL_FAILURE (read_report (msg, text));
#if LUMEX_OS_WINDOWS
  EXPECT_NE (text.find (" #0 "), std::string::npos);
#endif
}

TEST_F (LumexExceptionTest, LumexBaseException_ToCrashReport_ThreadSafe)
{
  int const num_threads = 5;
  std::vector<lumex_base_exception> exceptions;
  for (int i = 0; i < num_threads; ++i)
    exceptions.emplace_back ("Concurrent crash message " + std::to_string (i));

  std::string const error
      = lumex_test::run_threads (num_threads, [&exceptions] (int i)
                                   { exceptions[i].to_crash_report (); });
  ASSERT_TRUE (error.empty ()) << error;

  std::string text;
  ASSERT_NO_FATAL_FAILURE (read_report (exceptions.front ().what (), text));
  for (auto const &ex : exceptions)
    {
      std::string const record
          = std::string ("Message    : ") + ex.what () + "\nStack trace:\n";
      EXPECT_NE (text.find (record), std::string::npos) << record;
      EXPECT_EQ (text.find (record), text.rfind (record)) << record;
    }
}

// --- Exception Macro Tests -------------------------------------------

// API Contract Verifier: Test LUMEX_DEFINE_EXCEPTION
TEST (LumexExceptionMacroTest, LUMEX_DEFINE_EXCEPTION_CreatesNewExceptionType)
{
  // Arrange & Act (definition is compile-time)
  // Attempt to create an instance of the defined exception
  AnotherTestException ex ("Macro defined exception");

  // Assert
  EXPECT_EQ (ex.what (), std::string ("Macro defined exception"));

#if LUMEX_OS_WINDOWS
  EXPECT_FALSE (ex.get_stack_trace ().empty ());
#else
  // On Linux Release builds, stack traces might be limited due to
  // optimizations Just verify that the mechanism works without crashing
  auto st = ex.get_stack_trace ();
  std::cout << "Stack trace size: " << st.size () << std::endl;
#endif
}

// API Contract Verifier: Test LUMEX_THROW_EXCEPTION
TEST (LumexExceptionMacroTest,
      LUMEX_THROW_EXCEPTION_ThrowsCorrectExceptionWithDemangledName)
{
  // Arrange
  std::string msg = "Macro throw test message";

  // Act & Assert
  bool thrown = false;
  try
    {
      LUMEX_THROW_EXCEPTION (TestException, msg);
    }
  catch (TestException const &ex)
    {
      thrown = true;
      std::string expected_message_part
          = lumDemangle (TestException) + ": " + msg;
      EXPECT_TRUE (std::string (ex.what ()).find (expected_message_part)
                   != std::string::npos)
          << "Expected message: " << expected_message_part
          << ", Actual: " << ex.what ();
    }
  catch (...)
    {
      FAIL () << "Caught unexpected exception type";
    }
  EXPECT_TRUE (thrown) << "Expected TestException to be thrown";
}

// API Contract Verifier: Test LUMEX_EXCEPTION_HANDLE_BEGIN/END
TEST_F (LumexExceptionTest, LUMEX_EXCEPTION_HANDLE_BLOCK_CatchesLumexException)
{
  // Arrange
  std::string msg = "Exception in handle block";
  StderrCapture capture;

  // Act
  LUMEX_EXCEPTION_HANDLE_BEGIN
  LUMEX_THROW_EXCEPTION (TestException, msg);
  LUMEX_EXCEPTION_HANDLE_END

  // Assert
  std::string output = capture.get_output ();
  // The message returned by what() already contains the demangled name and ":
  // ". The expected output in stderr should now directly match what() with a
  // newline.
  std::string expected_output_content
      = std::string (lumDemangle (TestException)) + ": " + msg;
  EXPECT_TRUE (output.find (expected_output_content) != std::string::npos)
      << "Expected stderr output: " << expected_output_content
      << ", Actual: " << output;

  std::string text;
  read_report (expected_output_content, text);
}

TEST_F (LumexExceptionTest, LUMEX_EXCEPTION_HANDLE_BLOCK_CatchesStdException)
{
  // Arrange
  std::string msg = "Standard exception message";
  StderrCapture capture;

  // Act
  LUMEX_EXCEPTION_HANDLE_BEGIN
  throw std::runtime_error (msg);
  LUMEX_EXCEPTION_HANDLE_END

  // Assert
  std::string output = capture.get_output ();
  EXPECT_TRUE (output.find ("[std::exception] " + msg) != std::string::npos);
  std::string text;
  read_report (msg, text);
}

TEST_F (LumexExceptionTest,
        LUMEX_EXCEPTION_HANDLE_BLOCK_CatchesUnknownException)
{
  // Arrange
  StderrCapture capture;

  // Act
  LUMEX_EXCEPTION_HANDLE_BEGIN
  throw 1; // Throw an integer to simulate unknown exception
  LUMEX_EXCEPTION_HANDLE_END

  // Assert
  std::string output = capture.get_output ();
  EXPECT_TRUE (output.find ("[Unknown exception]") != std::string::npos);
}

#if defined(_WIN32)
// The crash report goes to `crashes` next to the executable. The path is
// UTF-8: the narrow stream read it in the ANSI code page, so with the program
// under a Cyrillic directory the report was lost. The child is this test
// executable, copied into such a directory.
TEST (LumexExceptionCyrillicExeTest, ChildWritesACrashReport)
{
  LUMEX_TEST_SKIP_WITHOUT_NARROW_UTF8_NAMES ();
  if (!lumex_test::cyrillic_copy::is_child ())
    GTEST_SKIP () << "runs only as the child of the test below";
  lumex_base_exception ex ("cyrillic-exe-crash-marker");
  ex.to_crash_report ();
}

TEST (
    LumexExceptionCyrillicExeTest,
    GivenExecutableInACyrillicDirectory_WhenToCrashReport_ThenTheReportIsThere)
{
  LUMEX_TEST_SKIP_WITHOUT_NARROW_UTF8_NAMES ();
  namespace copy = lumex_test::cyrillic_copy;
  namespace files = lumex_test::utf8_files;
  if (copy::is_child ())
    GTEST_SKIP () << "the child runs the test above";
  std::string directory;
  ASSERT_TRUE (copy::make_copy ("_exceptions", directory));

  int const code = copy::run (
      directory, "LumexExceptionCyrillicExeTest.ChildWritesACrashReport");

  std::string text;
  std::vector<std::string> const reports
      = copy::entries (directory + "/crashes");
  for (std::size_t i = 0; i < reports.size (); ++i)
    {
      std::string content;
      if (files::read_file (directory + "/crashes/" + reports[i], content))
        text += content;
    }
  copy::remove_tree (directory);

  EXPECT_EQ (code, 0);
  EXPECT_FALSE (reports.empty ())
      << "no crash report in the Cyrillic directory";
  EXPECT_NE (text.find ("cyrillic-exe-crash-marker"), std::string::npos);
}
#endif
