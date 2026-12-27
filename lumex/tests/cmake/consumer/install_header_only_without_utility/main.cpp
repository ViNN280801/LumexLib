// cmake.install_header_only_without_utility: the header-only
// modules compile and work from an install prefix that has no core/utility
// module. Their umbrellas include core/utility headers, which LumexLib
// installs whatever LUMEX_BUILD_UTILITY says. Exit code 0 on success, 1 when
// a call returns an unexpected value.

// Exercise the debug counters even when the outer build selects Release.
#undef NDEBUG

#include <csignal>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#if !defined(_WIN32)
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

#include "lumex/core/atomic/LumexAtomic"
#include "lumex/core/generators/LumexGenerators"
#include "lumex/core/math/LumexMath"
#include "lumex/core/optional/LumexOptional"
#include "lumex/core/smart_ptr/LumexSmartPtr"
#include "lumex/core/span/LumexSpan"
#include "lumex/core/string/LumexString"
#include "lumex/core/string_view/LumexStringView"

namespace
{
int failures = 0;

void
check (bool condition, char const *what)
{
  if (!condition)
    {
      std::printf ("failed: %s\n", what);
      ++failures;
    }
}
} // namespace

int
main (int argc, char **argv)
{
  // With --violate: a span with the checks on (the target defines
  // LUMEX_SPAN_CHECKS=1) is indexed out of range and must abort with the
  // message of the span module, with no utility library to link.
  if (argc > 1 && std::strcmp (argv[1], "--violate") == 0)
    {
      int raw[4] = { 1, 2, 3, 4 };
      lumex::core::span::view::span<int> const view (raw, 4);
      volatile std::size_t const index = 4;
      return view[index] == 0 ? 2 : 3; // not reached
    }

  std::vector<int> const numbers = { 1, 2, 3 };
  lumex_string_view const text_view ("key=value");
  check (text_view.find ('=') == 3 && text_view.substr (4) == "value"
             && text_view.contains ("y=v"),
         "string_view: find, substr, contains");
  check (lumex::core::string::utility::stringify ("n=", 2) == "n=2",
         "string: stringify");
  check (lumex::core::string::text::join (numbers, ",") == "1,2,3",
         "string: join");

  check (lumex::core::math::ops::avg (numbers) == 2.0, "math: avg");
  check (LUMEX_MATH_CONSTANTS_PI > 3.14 && LUMEX_MATH_CONSTANTS_PI < 3.15,
         "math: constants");
  // The checked integer functions return the library optional, which the
  // math target links: the slice has it without utility.
  namespace lmi = lumex::core::math::integer;
  check (lmi::checked_add (2, 3).value_or (0) == 5, "math: checked_add");
  check (!lmi::checked_add<int> (2147483647, 1).has_value (),
         "math: checked_add overflow");
  check (lmi::checked_round<int> (2.5).value_or (0) == 3,
         "math: checked_round");

  lumex::core::generators::number_generator::number_generator<int> dice (1, 6);
  int const roll = dice ();
  check (roll >= 1 && roll <= 6, "generators: NumberGenerator");

  lumex::core::optional::opt::optional<int> value;
  check (!value.has_value (), "optional: empty");
  value.emplace (7);
  check (value.value_or (0) == 7, "optional: emplace");

  lumex::core::atomic::smart_ptr::atomic_shared_ptr<int> cell (
      std::make_shared<int> (1));
  cell.store (std::make_shared<int> (2));
  check (*cell.load () == 2, "atomic: atomic_shared_ptr");

  namespace sp = lumex::core::smart_ptr;
  auto const owner = sp::make_shared<int> (7);
  sp::weak_ptr<int> const observer (owner);
  auto const copy = observer.lock ();
  check (copy == owner && copy.use_count () == 2, "smart_ptr: lock");

  std::vector<int> const span_source = { 4, 5, 6, 7 };
  lumex::core::span::view::span<int const> const view (span_source);
  check (view.size () == 4 && view.subspan (1, 2).back () == 6,
         "span: subspan");
  check (lumex::core::span::view::as_bytes (view).size () == 4 * sizeof (int),
         "span: as_bytes");

  // The span checks are on and abort a violation.
  if (argc > 0)
    {
#if defined(_WIN32)
      std::string const command = std::string ("\"") + argv[0]
                                  + "\" --violate 2> span_violation.txt";
      int const status = std::system (command.c_str ());
      check (status != 0, "span: a violated check ends the program");
#else
      // The child is started directly (fork and exec, no shell), so that its
      // own wait status is seen: it must die of SIGABRT, and nothing else (an
      // exit code of 134 would be a handler that calls exit, not abort).
      pid_t const child = fork ();
      if (child == 0)
        {
          if (std::freopen ("span_violation.txt", "w", stderr) != nullptr)
            execl (argv[0], argv[0], "--violate",
                   static_cast<char *> (nullptr));
          _exit (127);
        }
      int status = 0;
      check (child > 0 && waitpid (child, &status, 0) == child,
             "span: the child is waited for");
      check (WIFSIGNALED (status) && WTERMSIG (status) == SIGABRT,
             "span: a violated check aborts the program (SIGABRT)");
#endif
      std::ifstream stream ("span_violation.txt");
      std::ostringstream text;
      text << stream.rdbuf ();
      check (text.str ().find ("LUMEX_SPAN_CHECKS: index < m_storage.size ()")
                 == 0,
             "span: the message of the failed check");
    }

  std::printf ("header-only modules from the install prefix: %d failure(s)\n",
               failures);
  return failures == 0 ? 0 : 1;
}
