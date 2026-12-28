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
 * @file LumexJsonDraft7.hpp
 * @brief Raw JSON validation and normalization with local schemas.
 */
#ifndef LUMEX_APPLIED_JSON_SCHEMA_JSON_DRAFT7_HPP
#define LUMEX_APPLIED_JSON_SCHEMA_JSON_DRAFT7_HPP

#include <algorithm>
#include <exception>
#include <string>
#include <utility>

#include <nlohmann/json.hpp>

#include "lumex/applied/json/normalization/ILumexJsonNormalizer.hpp"
#include "lumex/applied/json/schema/LumexJsonDraft7Exception.hpp"
#include "lumex/applied/json/schema/LumexJsonDraft7Walker.hpp"
#include "lumex/applied/json/schema/LumexJsonSchemaRegistry.hpp"
#include "lumex/applied/json/validation/ILumexJsonSchemaValidator.hpp"
#include "lumex/core/string_view/view/LumexStringView.hpp"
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
 * @brief Binds a schema and a registry snapshot to both raw JSON interfaces.
 * @details Implements the same draft-07 subset as LumexJsonSchemaRegistry.
 * Each call parses once. Validation discards the result and normalization
 * returns the checked document unchanged.
 */
class LumexJsonDraft7 final : public validation::ILumexJsonSchemaValidator,
                              public normalization::ILumexJsonNormalizer
{
  using view_t = lumex::core::string_view::view::lumex_string_view;

public:
  /**
   * @param schema Root schema for each call.
   * @param registry Owned snapshot of local reference targets.
   * @param options Schema keyword policy and work limit.
   * @param throw_on_error When false, the two-argument calls store the error
   * in the exception pointer and the one-argument calls discard it.
   */
  explicit LumexJsonDraft7 (nlohmann::json const &schema,
                            LumexJsonSchemaRegistry registry = {},
                            draft7_options_t options = {},
                            bool throw_on_error = true)
      : _registry (std::move (registry)), _options (options),
        _throw_on_error (throw_on_error)
  {
    detail::draft7_walker::check_document (schema, true);
    _schema = schema;
  }

  LumexJsonDraft7 (LumexJsonDraft7 const &) = default;
  LumexJsonDraft7 (LumexJsonDraft7 &&) = default;
  LumexJsonDraft7 &operator= (LumexJsonDraft7 const &) = default;
  LumexJsonDraft7 &operator= (LumexJsonDraft7 &&) = default;
  ~LumexJsonDraft7 () override = default;

  /** @brief Checks raw JSON text with the configured error policy. */
  void
  validate (view_t raw) const override
  {
    std::exception_ptr ignored;
    validate (raw, ignored);
  }

  /** @brief Resets error and checks the text without copying the result. */
  void
  validate (view_t raw, std::exception_ptr &error) const override
  {
    LUMEX_ATTRIBUTE_MAYBE_UNUSED_VAR (normalize (raw, error));
  }

  /** @brief Returns the checked instance, or null on a suppressed error. */
  LUMEX_ATTRIBUTE_NODISCARD ("Discarding the result loses the parsed document")
  nlohmann::json
  normalize (view_t raw) const override
  {
    std::exception_ptr ignored;
    return normalize (raw, ignored);
  }

  /** @brief Resets error and returns the checked instance.
   * @throws LumexJsonDraft7Exception For invalid text, schema or instance
   * when error reporting by exception is enabled.
   */
  LUMEX_ATTRIBUTE_NODISCARD ("Discarding the result loses the parsed document")
  nlohmann::json
  normalize (view_t raw, std::exception_ptr &error) const override
  {
    error = nullptr;
    try
      {
        auto input = _parse (raw);
        _registry.validate (_schema, input, _options);
        return input;
      }
    catch (std::exception const &)
      {
        if (_throw_on_error)
          throw;
        error = std::current_exception ();
        return nullptr;
      }
  }

private:
  static nlohmann::json
  _parse (view_t raw)
  {
    try
      {
        if (!raw.empty ()
            && std::find (raw.begin (), raw.end (), '\0') == raw.end ())
          return nlohmann::json::parse (raw.begin (), raw.end ());
      }
    catch (nlohmann::json::exception const &)
      {
        // Parser diagnostics can contain application data.
      }
    throw LumexJsonDraft7Exception (LumexJsonDraft7Failure::parse_error, "",
                                    "", "", {}, "invalid JSON text");
  }

  LumexJsonSchemaRegistry _registry;
  nlohmann::json _schema;
  draft7_options_t _options;
  bool _throw_on_error;
};
} // namespace schema
} // namespace json
} // namespace applied
} // namespace lumex

#endif // !LUMEX_APPLIED_JSON_SCHEMA_JSON_DRAFT7_HPP
