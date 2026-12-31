#ifndef LUMEX_BENCHMARKS_COMMON_MEASURE_HPP
#define LUMEX_BENCHMARKS_COMMON_MEASURE_HPP

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <stdexcept>

#ifndef LUMEX_BENCH_TOOLCHAIN
#define LUMEX_BENCH_TOOLCHAIN "unspecified"
#endif

namespace bench
{
struct sample_t
{
  std::int64_t elapsed_ns;
  std::uint64_t token;
};

template <typename Operation>
sample_t
measure (std::size_t iterations, Operation &op)
{
  // Dispatch through a volatile pointer even for pure functions over fixed
  // inputs. Both implementations pay the same call and accumulation cost.
  using call = std::uint64_t (*) (Operation &, std::size_t);
  volatile call invoke = [] (Operation &fn, std::size_t i) -> std::uint64_t {
    return fn (i);
  };
  std::uint64_t token = 0;
  const auto start = std::chrono::steady_clock::now ();
  for (std::size_t i = 0; i < iterations; ++i)
    token = token * 31 + invoke (op, i);
  const auto elapsed = std::chrono::steady_clock::now () - start;
  return { std::chrono::duration_cast<std::chrono::nanoseconds> (elapsed)
               .count (),
           token };
}

// Callers check full outputs first. The per-call token is a cheaper check
// during timing. Each pair starts from the same input index.
template <typename Left, typename Right>
void
compare (const char *name, std::size_t input_bytes, std::size_t iterations,
         const char *left, std::size_t left_bytes, Left &&a, const char *right,
         std::size_t right_bytes, Right &&b)
{
  const auto expected = measure (iterations, a).token;
  if (expected != measure (iterations, b).token)
    throw std::runtime_error ("Warm-up results differ");

  for (int sample = 1; sample <= 8; ++sample)
    {
      const auto report = [&] (const char *label, std::size_t bytes,
                               sample_t result) {
        if (result.token != expected)
          throw std::runtime_error ("Timed result differs from warm-up");
        std::cout << LUMEX_BENCH_TOOLCHAIN << ',' << name << ','
                  << input_bytes << ',' << iterations << ','
                  << label << ',' << bytes << ',' << sample << ','
                  << result.elapsed_ns << ',' << result.token << '\n';
      };
      if (sample % 2)
        {
          report (left, left_bytes, measure (iterations, a));
          report (right, right_bytes, measure (iterations, b));
        }
      else
        {
          report (right, right_bytes, measure (iterations, b));
          report (left, left_bytes, measure (iterations, a));
        }
    }
}
} // namespace bench

#endif
