// Built with exceptions: at () must throw std::out_of_range and operator<<
// must set the badbit. The same access in lib.cpp must terminate in either
// link order.
// Exit code 0 on success.
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <ostream>
#include <sstream>
#include <stdexcept>
#include <streambuf>

#include "lumex/core/string_view/LumexStringView"
#include "lumex/core/utility/attr/LumexAttributes.hpp"

#include "lib.hpp"

namespace
{
// A stream buffer that refuses every character: the inserter must set the
// badbit and, with exceptions enabled, catch whatever the buffer throws.
struct failing_buf : std::streambuf
{
  int_type
  overflow (int_type) override
  {
    throw std::runtime_error ("buffer");
  }
  std::streamsize
  xsputn (char const *, std::streamsize) override
  {
    throw std::runtime_error ("buffer");
  }
};

// Installed only for the last call. An uncaught out_of_range from the
// throwing copy would also terminate, but with an exception in flight.
[[noreturn]] void
terminate_handler ()
{
  if (std::current_exception ())
    {
      std::fputs ("lib_at threw an exception\n", stderr);
      std::_Exit (1);
    }
  std::puts ("string_view mixed_exceptions: ok");
  std::fflush (stdout);
  std::_Exit (0);
}
} // namespace

int
main ()
{
  using lumex::core::string_view::view::lumex_string_view;
  int failures = 0;
  lumex_string_view const view ("abc");
  std::ostringstream sink;
  lib_print (sink, view);
  if (sink.str () != "abc")
    {
      std::fputs ("lib_print failed\n", stderr);
      ++failures;
    }
  if (lib_at (view, 0) != 'a')
    {
      std::fputs ("lib_at failed\n", stderr);
      ++failures;
    }
  bool threw = false;
  try
    {
      LUMEX_ATTRIBUTE_MAYBE_UNUSED_VAR (view.at (view.size ()));
    }
  catch (std::out_of_range const &)
    {
      threw = true;
    }
  if (!threw)
    {
      std::fputs ("at () did not throw std::out_of_range\n", stderr);
      ++failures;
    }
  failing_buf buf;
  std::ostream out (&buf);
  try
    {
      out << view;
    }
  catch (...)
    {
      std::fputs ("an exception escaped operator<<\n", stderr);
      ++failures;
    }
  if (!out.bad ())
    {
      std::fputs ("operator<< did not set the badbit\n", stderr);
      ++failures;
    }
  if (failures != 0)
    return 1;

  std::set_terminate (terminate_handler);
  lib_at (view, view.size ());
  std::fputs ("lib_at returned for an out-of-range index\n", stderr);
  return 1;
}
