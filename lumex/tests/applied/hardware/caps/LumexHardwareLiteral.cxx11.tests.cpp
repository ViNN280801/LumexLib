#include <type_traits>

#include <gtest/gtest.h>

#include "lumex/applied/hardware/caps/LumexCPUVectorizationCapabilities.hpp"
#include "lumex/applied/hardware/caps/LumexHardwareCapabilities.hpp"

TEST (LumexHardwareLiteralTest, DetectorsHaveNoPerInstanceState)
{
  namespace caps = lumex::applied::hardware::caps;
  constexpr caps::CPUVectorizationDetector cpu{};
  constexpr caps::HardwareCapabilities hardware{};
  static_assert (std::is_trivially_destructible<decltype (cpu)>::value,
                 "CPU detector");
  static_assert (std::is_trivially_destructible<decltype (hardware)>::value,
                 "hardware detector");
  EXPECT_TRUE (std::is_empty<decltype (cpu)>::value);
  EXPECT_TRUE (std::is_empty<decltype (hardware)>::value);
}
