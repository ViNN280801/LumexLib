// Runs the checks of cmake.consumer_math_no_exceptions_*: math with exceptions
// off (see CMakeLists.txt). Plain C++11, no test framework: the build has no
// exceptions, and gtest needs them.

#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <limits>
#include <string>
#if defined(_MSC_VER)
#include <stdlib.h> // _set_abort_behavior
#endif

#include "lumex/core/math/LumexMath"

#if defined(__unix__) || defined(__APPLE__)
#define NOEXC_HAS_FORK 1
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#else
#define NOEXC_HAS_FORK 0
#endif

#if defined(__cpp_exceptions) || defined(__EXCEPTIONS) || defined(_CPPUNWIND)
#define NOEXC_COMPILER_HAS_EXCEPTIONS 1
#else
#define NOEXC_COMPILER_HAS_EXCEPTIONS 0
#endif

namespace ops = lumex::core::math::ops;
namespace integer = lumex::core::math::integer;

// The build really has (or has not) exceptions as the case says.
#if defined(MATH_NO_EXCEPTIONS_COMPILER)
#if NOEXC_COMPILER_HAS_EXCEPTIONS
#error "the compiler mode must build without exceptions"
#endif
#elif defined(MATH_NO_EXCEPTIONS_MACRO)
#if !NOEXC_COMPILER_HAS_EXCEPTIONS
#error "the macro mode must build with exceptions on"
#endif
#endif
#if !defined(LUMEX_MATH_HAS_EXCEPTIONS) || LUMEX_MATH_HAS_EXCEPTIONS != 0
#error "the library must see the exceptions as off"
#endif

namespace
{
int g_failures = 0;

#define CHECK(...)                                                            \
  do                                                                          \
    {                                                                         \
      if (!(__VA_ARGS__))                                                     \
        {                                                                     \
          std::fprintf (stderr, "FAILED line %d: %s\n", __LINE__,             \
                        #__VA_ARGS__);                                        \
          ++g_failures;                                                       \
        }                                                                     \
    }                                                                         \
  while (0)

// What a program without exceptions still gets: every value that fits is cast
// as before.
void
check_values_that_fit ()
{
  CHECK (ops::checked_narrow_cast<double, int> (2.0, "two") == 2);
  CHECK (ops::checked_narrow_cast<double, int> (-2.7, "negative") == -2);
  CHECK (ops::checked_narrow_cast<long long, int> (123456LL, "wide")
         == 123456);
  CHECK (ops::checked_narrow_cast<long long, unsigned short> (65535LL, "word")
         == 65535);
  CHECK (ops::checked_narrow_cast<double, unsigned long long> (0.0, "zero")
         == 0ULL);
  CHECK (ops::checked_narrow_cast<double, unsigned long long> (-0.0, "zero")
         == 0ULL);
}

// The checked integer functions never throw and never terminate: they work
// the same without exceptions, and an empty result is how they report.
void
check_integer_functions ()
{
  CHECK (integer::checked_add (2, 3).value_or (0) == 5);
  CHECK (!integer::checked_add (std::numeric_limits<int>::max (), 1)
              .has_value ());
  CHECK (!integer::checked_div (1, 0).has_value ());
  CHECK (!integer::checked_div (std::numeric_limits<int>::min (), -1)
              .has_value ());
  CHECK (integer::checked_mul<long long> (3037000499LL, 3037000499LL)
             .has_value ());
  CHECK (!integer::checked_mul<long long> (3037000500LL, 3037000500LL)
              .has_value ());
  CHECK (integer::checked_shl (1U, 31).value_or (0U) == 2147483648U);
  CHECK (!integer::checked_shl (1U, 32).has_value ());
  CHECK (integer::checked_pow (3, 4).value_or (0) == 81);
  CHECK (integer::saturating_add (std::numeric_limits<int>::max (), 1)
         == std::numeric_limits<int>::max ());
  CHECK (integer::checked_round<int> (2.5).value_or (0) == 3);
  CHECK (integer::checked_round<int> (-2.5).value_or (0) == -3);
  CHECK (!integer::checked_round<int> (3.0e10).has_value ());
  CHECK (
      !integer::checked_round<int> (std::numeric_limits<double>::quiet_NaN ())
           .has_value ());
  CHECK (!integer::checked_cast<unsigned> (-1).has_value ());
  CHECK (integer::checked_cast<int> (-2.7).value_or (0) == -2);
}

// The calls that must terminate. Each one is run in a child process.
enum terminating_case
{
  not_a_number,
  positive_infinity,
  negative_infinity,
  double_above_the_range,
  double_below_the_range,
  integer_above_the_range,
  negative_to_unsigned,
  power_of_two_bound_of_a_64_bit_target,
  terminating_case_count
};

void
run_terminating_case (int which)
{
  double const nan_value = std::numeric_limits<double>::quiet_NaN ();
  double const infinity = std::numeric_limits<double>::infinity ();
  int sink = 0;
  switch (which)
    {
    case not_a_number:
      sink = ops::checked_narrow_cast<double, int> (nan_value, "frequency");
      break;
    case positive_infinity:
      sink = ops::checked_narrow_cast<double, int> (infinity, "frequency");
      break;
    case negative_infinity:
      sink = ops::checked_narrow_cast<double, int> (-infinity, "frequency");
      break;
    case double_above_the_range:
      sink = ops::checked_narrow_cast<double, int> (3.0e10, "frequency");
      break;
    case double_below_the_range:
      sink = ops::checked_narrow_cast<double, short> (-3.3e5, "frequency");
      break;
    case integer_above_the_range:
      sink = ops::checked_narrow_cast<long long, int> (1LL << 40, "count");
      break;
    case negative_to_unsigned:
      sink = static_cast<int> (
          ops::checked_narrow_cast<int, unsigned> (-1, "count"));
      break;
    case power_of_two_bound_of_a_64_bit_target:
      sink = static_cast<int> (
          ops::checked_narrow_cast<double, unsigned long long> (
              18446744073709551616.0, "count"));
      break;
    default:
      break;
    }
  // Reached only when the cast returned.
  std::fprintf (stderr, "case %d returned (%d)\n", which, sink);
}

[[noreturn]] void
terminate_handler_exit_42 ()
{
  std::_Exit (42);
}

#if defined(_MSC_VER) && !NOEXC_COMPILER_HAS_EXCEPTIONS
// With _HAS_EXCEPTIONS=0 (the standard library of MSVC without exceptions)
// the terminate handler is not consulted: std::terminate ends in abort, which
// raises SIGABRT before it ends the process. The handler of the signal gives
// the same exit code 42 as the handler of std::terminate.
extern "C" void
abort_signal_handler (int)
{
  std::_Exit (42);
}
#endif

// The exit code of a child that ran the case: 42 when std::terminate was
// called, 43 when an exception came out instead (the macro mode has them on).
int
run_child (int which)
{
  std::set_terminate (terminate_handler_exit_42);
#if defined(_MSC_VER) && !NOEXC_COMPILER_HAS_EXCEPTIONS
  std::signal (SIGABRT, abort_signal_handler);
  // No message box of the debug runtime in front of the handler.
  _set_abort_behavior (0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
#endif
#if NOEXC_COMPILER_HAS_EXCEPTIONS
  try
    {
      run_terminating_case (which);
    }
  catch (...)
    {
      std::_Exit (43);
    }
#else
  run_terminating_case (which);
#endif
  return 0;
}

// Runs the case in a child process and returns its exit code, or -1.
int
exit_code_of_child (char const *self, int which)
{
  std::fflush (nullptr);
#if NOEXC_HAS_FORK
  static_cast<void> (self);
  pid_t const pid = fork ();
  if (pid == 0)
    std::_Exit (run_child (which));
  int status = 0;
  if (pid < 0 || waitpid (pid, &status, 0) != pid || !WIFEXITED (status))
    return -1;
  return WEXITSTATUS (status);
#else
  // cmd.exe drops the outer pair of quotes of the command line, and expands
  // `%name%` in it: a path of the executable with a percent sign fails the run
  // (loudly, as an exit code that is not 42), it does not pass by mistake.
  std::string const command
      = std::string ("\"\"") + self + "\" " + std::to_string (which) + "\"";
  return std::system (command.c_str ());
#endif
}

void
check_terminates (char const *self, int which)
{
  int const code = exit_code_of_child (self, which);
  if (code != 42)
    std::fprintf (stderr,
                  "case %d did not call std::terminate (exit code %d)\n",
                  which, code);
  CHECK (code == 42);
}
} // namespace

int
main (int argc, char **argv)
{
  // A child on a system without fork: the case number is the argument.
  if (argc == 2)
    return run_child (std::atoi (argv[1]));

  check_values_that_fit ();
  check_integer_functions ();
  for (int which = 0; which < terminating_case_count; ++which)
    check_terminates (argv[0], which);
  if (g_failures != 0)
    {
      std::fprintf (stderr, "%d check(s) failed\n", g_failures);
      return 1;
    }
  std::puts ("math without exceptions: all checks passed");
  return 0;
}
