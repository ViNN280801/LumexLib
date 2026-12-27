#include <type_traits>

#include <gtest/gtest.h>

#include "lumex/xml/memory/XmlMemoryPage.hpp"
#include "lumex/xml/xpath/document/XPathDocumentOrderComparator.hpp"
#include "lumex/xml/xpath/memory/XPathMemoryBlock.hpp"
#include "lumex/xml/xpath/memory/XPathStack.hpp"
#include "lumex/xml/xpath/node/XPathNodeSet.hpp"
#include "lumex/xml/xpath/parser/lexer/XPathLexerString.hpp"

TEST (LumexXmlLiteralTest, DefaultXPathViewsAreEmpty)
{
  namespace xpath = lumex::xml::xpath;
  constexpr xpath::parser::lexer::XPathLexerString token{};
  constexpr xpath::node::XPathNodeSetRaw nodes{};
  static_assert (token.begin == nullptr && token.end == nullptr,
                 "empty token");
  static_assert (std::is_trivially_destructible<decltype (token)>::value,
                 "token");
  static_assert (std::is_trivially_destructible<decltype (nodes)>::value,
                 "raw node set");
  EXPECT_TRUE (nodes.empty ());
}

TEST (LumexXmlLiteralTest, EmptyPagesAndStackHaveNoOwner)
{
  namespace xpath = lumex::xml::xpath;
  constexpr lumex::xml::memory::XmlMemoryPage page{};
  constexpr xpath::memory::XPathStack stack{};
  constexpr xpath::memory::XPathMemoryBlock block{ nullptr, 0, { {} } };
  constexpr xpath::document::document_order_comparator comparator{};
  static_assert (page.allocator == nullptr && page.busy_size == 0,
                 "memory page");
  static_assert (stack.result == nullptr && stack.temp == nullptr,
                 "allocator stack");
  static_assert (block.next == nullptr && block.capacity == 0, "memory block");
  static_assert (std::is_trivially_destructible<decltype (comparator)>::value,
                 "comparator");
  EXPECT_EQ (page.prev, page.next);
  EXPECT_EQ (page.freed_size, 0u);
}
