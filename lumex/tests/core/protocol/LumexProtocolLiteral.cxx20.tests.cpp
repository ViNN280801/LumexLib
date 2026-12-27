#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "lumex/core/protocol/LumexProtocol"

namespace protocol = lumex::core::protocol;

TEST (LumexProtocolLiteralTest, RollbackRestoresTheOriginalBuffer)
{
#if defined(__cpp_lib_constexpr_vector)                                       \
    && __cpp_lib_constexpr_vector >= 201907L
  static_assert (
      []
        {
          protocol::layout::bytes_t data{ 1 };
          {
            protocol::layout::detail::buffer_rollback rollback (data);
            data.push_back (2);
          }
          {
            protocol::layout::detail::buffer_rollback rollback (data);
            data.push_back (3);
            rollback.keep ();
          }
          return data.size () == 2 && data[1] == 3;
        }(),
      "rollback and commit");
  protocol::layout::bytes_t bytes;
  {
    protocol::layout::detail::buffer_rollback rollback (bytes);
    bytes.push_back (1);
  }
  EXPECT_TRUE (bytes.empty ());
#else
  GTEST_SKIP () << "constexpr vector unavailable";
#endif
}

TEST (LumexProtocolLiteralTest, SessionStartsWithUnknownFirmware)
{
#if defined(__cpp_lib_constexpr_vector)                                       \
    && __cpp_lib_constexpr_vector >= 201907L                                  \
    && defined(__cpp_lib_constexpr_string)                                    \
    && __cpp_lib_constexpr_string >= 201907L                                  \
    && !(defined(__clang__) && defined(__GLIBCXX__))
  static_assert (protocol::index::session_context_t ().firmware () == 0,
                 "unknown firmware");
  EXPECT_TRUE (protocol::index::session_context_t ().model ().empty ());
#else
  GTEST_SKIP () << "Constant evaluation of strings and vectors unavailable";
#endif
}
