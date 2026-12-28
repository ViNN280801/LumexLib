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
 * @file LumexJsonSchemaRegistry.hpp
 * @brief Local schema documents and validation of parsed JSON.
 */
#ifndef LUMEX_APPLIED_JSON_SCHEMA_JSON_SCHEMA_REGISTRY_HPP
#define LUMEX_APPLIED_JSON_SCHEMA_JSON_SCHEMA_REGISTRY_HPP

#include <string>

#include <nlohmann/json.hpp>

#include "lumex/applied/json/schema/LumexJsonDraft7Exception.hpp"
#include "lumex/applied/json/schema/LumexJsonDraft7Walker.hpp"
#include "lumex/core/utility/attr/LumexAttributes.hpp"

namespace lumex
{
namespace applied
{
namespace json
{
namespace schema
{
/**
 * @brief Owns local schemas keyed by their root identifiers.
 * @details Use trusted schemas. Identifiers are exact local keys. Reference
 * resolution performs no I/O. Validation state is local to each call.
 * Registration and lookup use logarithmically many key comparisons.
 * Concurrent readers can share the registry while it stays unchanged.
 */
class LumexJsonSchemaRegistry final
{
public:
  LumexJsonSchemaRegistry () = default;
  LumexJsonSchemaRegistry (LumexJsonSchemaRegistry const &) = default;
  LumexJsonSchemaRegistry (LumexJsonSchemaRegistry &&) = default;
  LumexJsonSchemaRegistry &operator= (LumexJsonSchemaRegistry const &)
      = default;
  LumexJsonSchemaRegistry &operator= (LumexJsonSchemaRegistry &&) = default;
  ~LumexJsonSchemaRegistry () = default;

  /**
   * @brief Copies one document after checking its identifier and nesting.
   * @details References may point forward. Schema rules are checked when
   * validation reaches the document.
   * @throws LumexJsonDraft7Exception For a missing, malformed or duplicate
   * identifier, invalid JSON value or excessive nesting.
   */
  void
  add (nlohmann::json const &document)
  {
    auto const id = detail::draft7_walker::document_id (document, true);
    detail::draft7_walker::check_document (document, true);
    if (!_documents.emplace (id, document).second)
      throw LumexJsonDraft7Exception (LumexJsonDraft7Failure::duplicate_id, "",
                                      id, "/$id", {},
                                      "duplicate schema identifier");
  }

  /**
   * @brief Checks a parsed instance against a draft-07 subset.
   * @details Supports boolean schemas, type, const, enum, properties,
   * required, additionalProperties, homogeneous items, numeric and size
   * bounds, pattern, anyOf, oneOf and local references. A mismatch does
   * not prevent reference checks on present values. The ECMAScript
   * regular expression engine operates on bytes and has no time limit.
   * @throws LumexJsonDraft7Exception On schema, reference or instance errors.
   */
  void
  validate (nlohmann::json const &schema, nlohmann::json const &input,
            draft7_options_t options = {}) const
  {
    detail::draft7_walker (schema, _documents, options).validate (input);
  }

  /**
   * @brief Validates and returns an independent copy of the instance.
   * @details Keeps permitted extra properties and explicit nulls. An omitted
   * property stays absent, including when its schema declares a default.
   * @throws LumexJsonDraft7Exception Under the same conditions as validate().
   */
  LUMEX_ATTRIBUTE_NODISCARD (
      "Discarding the copy loses the validated document")
  nlohmann::json
  normalize (nlohmann::json const &schema, nlohmann::json const &input,
             draft7_options_t options = {}) const
  {
    validate (schema, input, options);
    return input;
  }

private:
  detail::draft7_documents_t _documents;
};
} // namespace schema
} // namespace json
} // namespace applied
} // namespace lumex

#endif // !LUMEX_APPLIED_JSON_SCHEMA_JSON_SCHEMA_REGISTRY_HPP
