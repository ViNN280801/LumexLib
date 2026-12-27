#include <type_traits>

#include <gtest/gtest.h>

#include "lumex/xml/writer/XmlWriterFile.hpp"

TEST (LumexXmlLiteralTest, FileWriterHasAVirtualDestructor)
{
  using writer = lumex::xml::writer::XmlWriterFile;
#if __cplusplus >= 202002L
  static_assert (
      []
        {
          writer output (nullptr);
          return true;
        }(),
      "writer lifetime");
#else
  GTEST_SKIP () << "constexpr destruction unavailable";
#endif
  EXPECT_TRUE (std::has_virtual_destructor<writer>::value);
}
