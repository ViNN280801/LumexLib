// bench_format.cpp
// Throughput of LumexFormat against std::format, std::ostringstream,
// std::snprintf and std::to_string on the same scenarios.
//
// Usage: LumexFmtBenchmark [output.csv] [--quick]
// Writes one CSV row per (scenario, method): median / min / max ns per call
// over the repetitions. `plot_results.py` turns the CSV into SVG charts and
// a Markdown table. LumexFmtBenchmark --capacity [output.csv] records
// the returned strings' sizes and capacities separately without timing.
#include <algorithm>
#include <chrono>
#include <cstdarg>
#include <cstddef>
#include <cstdio>
#include <fstream>
#include <functional>
#include <iomanip>
#include <initializer_list>
#include <ios>
#include <iostream>
#include <iterator>
#include <ostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>
#if __cplusplus >= 202002L && defined(__has_include)
#if __has_include(<format>)
#include <format>
#endif
#endif

#include "lumex/core/fmt/LumexFormat.hpp"

namespace lfmt = lumex::core::fmt;

namespace
{
struct result_t
{
  std::string scenario;
  std::string method;
  double median_ns;
  double min_ns;
  double max_ns;
  long long iterations;
  long long repetitions;
};

struct method_t
{
  std::string name;
  std::function<std::string (int)> produce;
};

struct scenario_t
{
  std::string name;
  std::string description;
  std::vector<method_t> methods;
};

struct append_buffers_t
{
  std::string lumex;
#if defined(__cpp_lib_format)
  std::string standard;
#endif
  std::ostringstream stream;
};

/** Keeps the optimizer from dropping the formatted text. */
std::size_t volatile g_sink = 0;

double
value_at (int i)
{
  return 1.0 + i * 0.001;
}

#if defined(__clang__) || defined(__GNUC__)
__attribute__ ((__format__ (__printf__, 1, 2)))
#endif
std::string
snprintf_text (char const *pattern, ...)
{
  char buffer[256];
  va_list args;
  va_start (args, pattern);
  // Pass the full array extent and reject errors or truncation before reading.
#if defined(__clang__)
#pragma clang diagnostic push
#if __has_warning("-Wunsafe-buffer-usage-in-libc-call")
#pragma clang diagnostic ignored "-Wunsafe-buffer-usage-in-libc-call"
#endif
#endif
  int const size = std::vsnprintf (buffer, sizeof (buffer), pattern, args);
#if defined(__clang__)
#pragma clang diagnostic pop
#endif
  va_end (args);
  if (size < 0 || static_cast<std::size_t> (size) >= sizeof (buffer))
    throw std::runtime_error ("snprintf failed or truncated the output");
  return std::string (buffer, static_cast<std::size_t> (size));
}

// The append methods borrow their buffers for the lifetime of the scenarios.
std::vector<scenario_t>
make_scenarios (append_buffers_t &buffers)
{
  std::vector<scenario_t> scenarios;

  scenarios.push_back (scenario_t{
      "int",
      "\"{}\" of an int",
      { { "LumexFormat",
          [] (int i) { return lfmt::format ("{}", i * 7919); } },
#if defined(__cpp_lib_format)
        { "std::format", [] (int i) { return std::format ("{}", i * 7919); } },
#endif
        { "ostringstream",
          [] (int i)
            {
              std::ostringstream stream;
              stream << i * 7919;
              return stream.str ();
            } },
        { "snprintf", [] (int i) { return snprintf_text ("%d", i * 7919); } },
        { "to_string", [] (int i) { return std::to_string (i * 7919); } } } });

  scenarios.push_back (
      scenario_t{ "int_hex_padded",
                  "\"{:#010x}\" of an int",
                  { { "LumexFormat", [] (int i)
                        { return lfmt::format ("{:#010x}", i * 7919); } },
#if defined(__cpp_lib_format)
                    { "std::format", [] (int i)
                        { return std::format ("{:#010x}", i * 7919); } },
#endif
                    { "ostringstream",
                      [] (int i)
                        {
                          std::ostringstream stream;
                          stream << "0x" << std::hex << std::setw (8)
                                 << std::setfill ('0') << i * 7919;
                          return stream.str ();
                        } },
                    { "snprintf", [] (int i)
                        {
                          return snprintf_text (
                              "0x%08x", static_cast<unsigned> (i * 7919));
                        } } } });

  scenarios.push_back (scenario_t{
      "double_fixed",
      "\"{:.3f}\" of a double",
      { { "LumexFormat",
          [] (int i) { return lfmt::format ("{:.3f}", value_at (i)); } },
#if defined(__cpp_lib_format)
        { "std::format",
          [] (int i) { return std::format ("{:.3f}", value_at (i)); } },
#endif
        { "ostringstream",
          [] (int i)
            {
              std::ostringstream stream;
              stream << std::fixed << std::setprecision (3) << value_at (i);
              return stream.str ();
            } },
        { "snprintf",
          [] (int i) { return snprintf_text ("%.3f", value_at (i)); } } } });

  scenarios.push_back (
      scenario_t{ "double_shortest",
                  "\"{}\" of a double (shortest round trip; to_string prints "
                  "6 fixed digits, "
                  "shown for scale)",
                  { { "LumexFormat", [] (int i)
                        { return lfmt::format ("{}", value_at (i)); } },
#if defined(__cpp_lib_format)
                    { "std::format", [] (int i)
                        { return std::format ("{}", value_at (i)); } },
#endif
                    { "to_string", [] (int i)
                        { return std::to_string (value_at (i)); } } } });

  scenarios.push_back (scenario_t{
      "string_padded",
      "\"{:>16}\" of a std::string",
      { { "LumexFormat", [] (int)
            { return lfmt::format ("{:>16}", std::string ("channel")); } },
#if defined(__cpp_lib_format)
        { "std::format", [] (int)
            { return std::format ("{:>16}", std::string ("channel")); } },
#endif
        { "ostringstream",
          [] (int)
            {
              std::ostringstream stream;
              stream << std::setw (16) << std::string ("channel");
              return stream.str ();
            } },
        { "snprintf",
          [] (int) { return snprintf_text ("%16s", "channel"); } } } });

  scenarios.push_back (scenario_t{
      "log_line",
      "\"channel {:>3} flow {:8.3f} ml/min state {}\"",
      { { "LumexFormat",
          [] (int i)
            {
              return lfmt::format (
                  "channel {:>3} flow {:8.3f} ml/min state {}", i % 16,
                  value_at (i), "running");
            } },
#if defined(__cpp_lib_format)
        { "std::format",
          [] (int i)
            {
              return std::format ("channel {:>3} flow {:8.3f} ml/min state {}",
                                  i % 16, value_at (i), "running");
            } },
#endif
        { "ostringstream",
          [] (int i)
            {
              std::ostringstream stream;
              stream << "channel " << std::setw (3) << i % 16 << " flow "
                     << std::setw (8) << std::fixed << std::setprecision (3)
                     << value_at (i) << " ml/min state " << "running";
              return stream.str ();
            } },
        { "snprintf", [] (int i)
            {
              return snprintf_text ("channel %3d flow %8.3f ml/min state %s",
                                    i % 16, value_at (i), "running");
            } } } });

  scenarios.push_back (scenario_t{
      "ten_args",
      "ten \"{}\" fields (ints and strings)",
      { { "LumexFormat",
          [] (int i)
            {
              return lfmt::format ("{} {} {} {} {} {} {} {} {} {}", i, "a",
                                   i + 1, "bb", i + 2, "ccc", i + 3, "dddd",
                                   i + 4, "eeeee");
            } },
#if defined(__cpp_lib_format)
        { "std::format",
          [] (int i)
            {
              return std::format ("{} {} {} {} {} {} {} {} {} {}", i, "a",
                                  i + 1, "bb", i + 2, "ccc", i + 3, "dddd",
                                  i + 4, "eeeee");
            } },
#endif
        { "ostringstream",
          [] (int i)
            {
              std::ostringstream stream;
              stream << i << ' ' << "a" << ' ' << i + 1 << ' ' << "bb" << ' '
                     << i + 2 << ' ' << "ccc" << ' ' << i + 3 << ' ' << "dddd"
                     << ' ' << i + 4 << ' ' << "eeeee";
              return stream.str ();
            } },
        { "snprintf", [] (int i)
            {
              return snprintf_text ("%d %s %d %s %d %s %d %s %d %s", i, "a",
                                    i + 1, "bb", i + 2, "ccc", i + 3, "dddd",
                                    i + 4, "eeeee");
            } } } });

  scenarios.push_back (scenario_t{
      "append_to_buffer",
      "format_to into a reused std::string",
      { { "LumexFormat",
          [&buffer = buffers.lumex] (int i)
            {
              buffer.clear ();
              lfmt::format_to (std::back_inserter (buffer), "{}:{:.2f};", i,
                               value_at (i));
              return buffer;
            } },
#if defined(__cpp_lib_format)
        { "std::format",
          [&buffer = buffers.standard] (int i)
            {
              buffer.clear ();
              std::format_to (std::back_inserter (buffer), "{}:{:.2f};", i,
                              value_at (i));
              return buffer;
            } },
#endif
        { "ostringstream",
          [&stream = buffers.stream] (int i)
            {
              stream.str (std::string ());
              stream << i << ':' << std::fixed << std::setprecision (2)
                     << value_at (i) << ';';
              return stream.str ();
            } },
        { "snprintf", [] (int i)
            { return snprintf_text ("%d:%.2f;", i, value_at (i)); } } } });
  return scenarios;
}

/** Compare the first 50 inputs where the methods use the same precision. */
bool
check_same_output (scenario_t const &scenario)
{
  bool same = true;
  for (int i = 0; i < 50; ++i)
    {
      std::string const reference = scenario.methods.front ().produce (i);
      for (method_t const &method : scenario.methods)
        {
          if (scenario.name == "double_shortest" && method.name == "to_string")
            continue; // 6 fixed digits by design, shown for scale
          std::string const text = method.produce (i);
          if (text != reference)
            {
              std::cerr << scenario.name << ": " << method.name << " printed '"
                        << text << "', LumexFormat '" << reference << "'\n";
              same = false;
            }
        }
    }
  return same;
}

result_t
measure (scenario_t const &scenario, method_t const &method,
         long long iterations, int repetitions)
{
  // Warm-up: caches, allocator, first-call costs.
  for (long long i = 0; i < iterations / 10 + 1; ++i)
    g_sink = g_sink + method.produce (static_cast<int> (i)).size ();

  std::vector<double> samples;
  for (int r = 0; r < repetitions; ++r)
    {
      std::chrono::steady_clock::time_point const start
          = std::chrono::steady_clock::now ();
      for (long long i = 0; i < iterations; ++i)
        g_sink = g_sink + method.produce (static_cast<int> (i)).size ();
      std::chrono::duration<double, std::nano> const elapsed
          = std::chrono::steady_clock::now () - start;
      samples.push_back (elapsed.count () / static_cast<double> (iterations));
    }
  std::sort (samples.begin (), samples.end ());
  result_t result;
  result.scenario = scenario.name;
  result.method = method.name;
  result.median_ns = samples[samples.size () / 2];
  result.min_ns = samples.front ();
  result.max_ns = samples.back ();
  result.iterations = iterations;
  result.repetitions = repetitions;
  return result;
}

/** CSV field text with embedded quotes doubled (RFC 4180). */
std::string
csv_quoted (std::string const &text)
{
  std::string result;
  for (char const c : text)
    {
      if (c == '"')
        result += '"';
      result += c;
    }
  return result;
}

std::string
compiler_name ()
{
#if defined(_MSC_VER) && !defined(__clang__)
  return lfmt::format ("MSVC {}", _MSC_VER);
#elif defined(__clang__)
  return lfmt::format ("Clang {}.{}", __clang_major__, __clang_minor__);
#elif defined(__GNUC__)
  return lfmt::format ("GCC {}.{}", __GNUC__, __GNUC_MINOR__);
#else
  return "unknown";
#endif
}

std::string
stl_name ()
{
#if defined(_MSVC_STL_UPDATE)
  return lfmt::format ("MSVC STL {}", _MSVC_STL_UPDATE);
#elif defined(_LIBCPP_VERSION)
  return lfmt::format ("libc++ {}", _LIBCPP_VERSION);
#elif defined(__GLIBCXX__)
  return lfmt::format ("libstdc++ {}", __GLIBCXX__);
#else
  return "unknown";
#endif
}

char const *
architecture ()
{
#if defined(_M_ARM64EC)
  return "arm64ec";
#elif defined(_M_ARM64) || defined(__aarch64__)
  return "arm64";
#elif defined(_M_X64) || defined(__x86_64__)
  return "x64";
#elif defined(_M_IX86) || defined(__i386__)
  return "x86";
#elif defined(_M_ARM) || defined(__arm__)
  return "arm";
#else
  return "unknown";
#endif
}

bool
collect_capacity (std::ostream &csv, scenario_t const &scenario)
{
  auto const &methods = scenario.methods;
  auto const find = [&] (char const *name) {
    return std::find_if (methods.begin (), methods.end (),
                         [name] (method_t const &m) { return m.name == name; });
  };
  auto const lumex = find ("LumexFormat");
  auto const standard = find ("std::format");
  if (lumex == methods.end () || standard == methods.end ())
    {
      std::cerr << "--capacity requires LumexFormat and std::format\n";
      return false;
    }
  for (int i : { 0, 1, 9, 10, 99, 100, 9999, 199999 })
    {
      auto const left = lumex->produce (i);
      auto const right = standard->produce (i);
      if (left != right)
        {
          std::cerr << scenario.name << " output differs for input " << i
                    << '\n';
          return false;
        }
      auto const record = [&] (method_t const &method,
                               std::string const &text) {
        csv << compiler_name () << ',' << stl_name () << ',' << architecture ()
            << ',' << __cplusplus << ','
#if defined(NDEBUG)
            << "release"
#else
            << "debug"
#endif
            << ',' << scenario.name << ',' << i << ',' << method.name << ','
            << text.size () << ',' << text.capacity () << '\n';
      };
      record (*lumex, left);
      record (*standard, right);
    }
  return true;
}

int
write_capacity (char const *path)
{
  std::ostringstream csv;
  csv.exceptions (std::ios::badbit | std::ios::failbit);
  csv << "compiler,stl,architecture,cplusplus,build,scenario,input,method,"
         "size_bytes,capacity_bytes\n";
  append_buffers_t buffers;
  auto const scenarios = make_scenarios (buffers);
  for (char const *name : { "int", "ten_args" })
    {
      auto const scenario = std::find_if (
          scenarios.begin (), scenarios.end (),
          [name] (scenario_t const &s) { return s.name == name; });
      if (scenario == scenarios.end () || !collect_capacity (csv, *scenario))
        return 1;
    }

  // Create the file exclusively after all output checks have passed.
  auto const data = csv.str ();
#if defined(_MSC_VER)
  std::FILE *file = nullptr;
  if (fopen_s (&file, path, "wbx") != 0)
#else
  std::FILE *file = std::fopen (path, "wbx");
  if (!file)
#endif
    {
      std::cerr << "Cannot create " << path << ". Choose a new file.\n";
      return 1;
    }
  bool written = true;
  for (char const byte : data)
    if (std::fputc (static_cast<unsigned char> (byte), file) == EOF)
      {
        written = false;
        break;
      }
  if (std::fclose (file) != 0 || !written)
    {
      std::cerr << "Cannot write " << path << '\n';
      return 1;
    }
  std::cout << "written " << path << '\n';
  return 0;
}
} // namespace

int
main (int argc, char **argv)
{
  std::string output = "format_benchmark.csv";
  bool quick = false;
  for (int i = 1; i < argc; ++i)
    {
      std::string_view const arg (*std::next (argv, i));
      if (arg == "--capacity")
        {
          if (i == 1 && argc == 2)
            return write_capacity ("format_capacity.csv");
          if (i == 1 && argc == 3)
            {
              char const *const path = *std::next (argv, 2);
              std::string_view const name (path);
              if (!name.empty () && name.compare (0, 2, "--") != 0)
                return write_capacity (path);
            }
          std::cerr << "Usage: LumexFmtBenchmark --capacity [output.csv]\n";
          return 1;
        }
      if (arg == "--quick")
        quick = true;
      else
        output = arg;
    }
  long long const iterations = quick ? 20000 : 200000;
  int const repetitions = quick ? 3 : 15;

  append_buffers_t buffers;
  std::vector<scenario_t> const scenarios = make_scenarios (buffers);
  bool all_same = true;
  for (scenario_t const &scenario : scenarios)
    all_same = check_same_output (scenario) && all_same;
  if (!all_same)
    {
      std::cerr << "methods disagree on the output; numbers would compare "
                   "different work\n";
      return 1;
    }

  std::ofstream csv (output.c_str ());
  csv << "# compiler=" << compiler_name () << " cplusplus=" << __cplusplus
#if defined(NDEBUG)
      << " build=release"
#else
      << " build=debug"
#endif
      << "\n";
  csv << "scenario,description,method,median_ns,min_ns,max_ns,iterations,"
         "repetitions\n";
  for (scenario_t const &scenario : scenarios)
    for (method_t const &method : scenario.methods)
      {
        result_t const result
            = measure (scenario, method, iterations, repetitions);
        csv << lfmt::format ("{},\"{}\",{},{:.2f},{:.2f},{:.2f},{},{}\n",
                             result.scenario,
                             csv_quoted (scenario.description), result.method,
                             result.median_ns, result.min_ns, result.max_ns,
                             result.iterations, result.repetitions);
        std::cout << lfmt::format ("{:<18} {:<22} {:>9.1f} ns/call\n",
                                   result.scenario, result.method,
                                   result.median_ns);
      }
  std::cout << "written " << output << " (sink " << g_sink << ")\n";
  return 0;
}
