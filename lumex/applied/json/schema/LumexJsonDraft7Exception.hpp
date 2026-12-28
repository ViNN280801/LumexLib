/*
 * Copyright (c) 2026 Vladislav Semykin <vladislav.semykin@gmail.com>
 *
 * SPDX-License-Identifier: MIT
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to
 * deal in the Software without restriction, including without limitation the
 * rights to use, copy, modify, merge, publish, distribute, sublicense, and/or
 * sell copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
 * FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS
 * IN THE SOFTWARE.
 */

/**
 * @file LumexJsonDraft7Exception.hpp
 * @brief Diagnostics for the opt-in draft-07 subset.
 */
#ifndef LUMEX_APPLIED_JSON_SCHEMA_JSON_DRAFT7_EXCEPTION_HPP
#define LUMEX_APPLIED_JSON_SCHEMA_JSON_DRAFT7_EXCEPTION_HPP

#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "lumex/core/utility/attr/LumexAttributes.hpp"
#include "lumex/core/utility/macros/LumexKeywords.hpp"

namespace lumex
{
namespace applied
{
namespace json
{
namespace schema
{
/** @brief Only a mismatch can be discarded by a schema alternative. */
enum class LumexJsonDraft7Failure
{
  parse_error,
  invalid_schema,
  unsupported_keyword,
  duplicate_id,
  unknown_id,
  invalid_reference,
  cyclic_reference,
  limit_exceeded,
  mismatch
};

/** @brief Carries both RFC 6901 pointers, the resource and the reference path.
 * @details The empty pointer denotes the root. An empty identifier denotes
 * an anonymous root. For a missing property the instance pointer identifies
 * the absent member. No instance values are included in the message.
 */
class LumexJsonDraft7Exception final : public std::runtime_error
{
public:
  LumexJsonDraft7Exception (LumexJsonDraft7Failure reason,
                            std::string instance, std::string id,
                            std::string rule,
                            std::vector<std::string> references,
                            std::string const &detail)
      : std::runtime_error (_message (instance, id, rule, references, detail)),
        _reason (reason), _instance (std::move (instance)),
        _id (std::move (id)), _rule (std::move (rule)),
        _references (std::move (references))
  {
  }

  LumexJsonDraft7Exception (LumexJsonDraft7Exception const &) = default;
  LumexJsonDraft7Exception (LumexJsonDraft7Exception &&) = default;
  LumexJsonDraft7Exception &operator= (LumexJsonDraft7Exception const &)
      = default;
  LumexJsonDraft7Exception &operator= (LumexJsonDraft7Exception &&) = default;
  ~LumexJsonDraft7Exception () override = default;

  /** @brief Identifies the kind of failure independently of message text. */
  LUMEX_ATTRIBUTE_NODISCARD (
      "Discarding the reason loses the failure category")
  LumexJsonDraft7Failure
  reason () const LUMEX_NOEXCEPT
  {
    return _reason;
  }

  /** @brief Points into the instance being checked. */
  LUMEX_ATTRIBUTE_NODISCARD (
      "Discarding the pointer loses the location in the instance")
  std::string const &
  instance_pointer () const LUMEX_NOEXCEPT
  {
    return _instance;
  }

  /** @brief Identifies the schema document containing the failed rule. */
  LUMEX_ATTRIBUTE_NODISCARD (
      "Discarding the identifier loses the document containing the rule")
  std::string const &
  schema_id () const LUMEX_NOEXCEPT
  {
    return _id;
  }

  /** @brief Points to the failing rule relative to schema_id(). */
  LUMEX_ATTRIBUTE_NODISCARD (
      "Discarding the pointer loses the location of the failed rule")
  std::string const &
  schema_pointer () const LUMEX_NOEXCEPT
  {
    return _rule;
  }

  /** @brief Lists the original reference strings, outermost first. */
  LUMEX_ATTRIBUTE_NODISCARD (
      "Discarding the chain loses the path through referenced schemas")
  std::vector<std::string> const &
  reference_chain () const LUMEX_NOEXCEPT
  {
    return _references;
  }

private:
  static std::string
  _message (std::string const &instance, std::string const &id,
            std::string const &rule,
            std::vector<std::string> const &references,
            std::string const &detail)
  {
    std::string message
        = "instance '" + instance + "', schema '" + id + "#" + rule + "'";
    for (auto const &ref : references)
      message += " via $ref '" + ref + "'";
    message += " - " + detail;
    // A JSON key may contain NUL. Keep the rest of what() visible.
    for (auto pos = message.find ('\0'); pos != std::string::npos;
         pos = message.find ('\0', pos + 1))
      message.replace (pos, 1, "\\u0000");
    return message;
  }

  LumexJsonDraft7Failure _reason;
  std::string _instance;
  std::string _id;
  std::string _rule;
  std::vector<std::string> _references;
};
} // namespace schema
} // namespace json
} // namespace applied
} // namespace lumex

#endif // !LUMEX_APPLIED_JSON_SCHEMA_JSON_DRAFT7_EXCEPTION_HPP
