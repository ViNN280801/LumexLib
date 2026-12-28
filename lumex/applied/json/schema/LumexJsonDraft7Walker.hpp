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
 * @file LumexJsonDraft7Walker.hpp
 * @brief Per-call evaluation of the local draft-07 subset.
 */
#ifndef LUMEX_APPLIED_JSON_SCHEMA_JSON_DRAFT7_WALKER_HPP
#define LUMEX_APPLIED_JSON_SCHEMA_JSON_DRAFT7_WALKER_HPP

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <map>
#include <memory>
#include <regex>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "lumex/applied/json/schema/LumexJsonDraft7Exception.hpp"
#include "lumex/applied/json/schema/LumexJsonDraft7Values.hpp"
#include "lumex/core/utility/attr/LumexAttributes.hpp"

namespace lumex
{
namespace applied
{
namespace json
{
namespace schema
{
/** @brief Controls keyword checking and the total work of a single walk. */
struct draft7_options_t
{
  /** @brief Reject unknown keywords even under absent properties. */
  bool reject_unknown_keywords = true;
  /** @brief Bound schema applications, counting references and alternatives.
   */
  std::size_t max_evaluations = 1000000;
};

namespace detail
{
using draft7_documents_t = std::map<std::string, nlohmann::json>;

class draft7_walker final
{
  using value_t = nlohmann::json;
  using failure_t = LumexJsonDraft7Failure;
  using values = draft7_values;
  using mismatch_t = std::unique_ptr<LumexJsonDraft7Exception>;

  /// @cond LUMEX_INTERNAL
  struct reference_t
  {
    value_t const *schema;
    value_t const *target;
    value_t const *instance;
    std::string const &text;
    reference_t const *parent;
  };

  struct location_t
  {
    std::string instance;
    std::string id;
    std::string pointer;
    reference_t const *chain;

    static std::string
    token (std::string const &key)
    {
      std::string result = "/";
      for (char ch : key)
        if (ch == '~')
          result += "~0";
        else if (ch == '/')
          result += "~1";
        else
          result += ch;
      return result;
    }

    location_t
    rule (std::string const &name) const
    {
      return { instance, id, pointer + token (name), chain };
    }

    location_t
    child (std::string const &name) const
    {
      return { instance + token (name), id, pointer, chain };
    }

    std::vector<std::string>
    references () const
    {
      std::vector<std::string> refs;
      for (auto link = chain; link != nullptr; link = link->parent)
        refs.push_back (link->text);
      std::reverse (refs.begin (), refs.end ());
      return refs;
    }

    LUMEX_ATTRIBUTE_NORETURN void
    fail (failure_t reason, std::string const &message) const
    {
      throw LumexJsonDraft7Exception (reason, instance, id, pointer,
                                      references (), message);
    }

    // Keep the first mismatch while looking for schema errors in other
    // applicable rules. Copy the chain before the reference frames unwind.
    void
    reject (mismatch_t &first, std::string const &message) const
    {
      if (!first)
        first.reset (new LumexJsonDraft7Exception (failure_t::mismatch,
                                                   instance, id, pointer,
                                                   references (), message));
    }

    void
    require (bool condition, std::string const &message) const
    {
      if (!condition)
        fail (failure_t::invalid_schema, message);
    }
  };
  /// @endcond

public:
  draft7_walker (value_t const &root, draft7_documents_t const &documents,
                 draft7_options_t options)
      : _root (root), _documents (documents),
        _root_id (document_id (root, false)),
        _remaining (options.max_evaluations),
        _strict (options.reject_unknown_keywords)
  {
  }

  draft7_walker (draft7_walker const &) = delete;
  draft7_walker (draft7_walker &&) = delete;
  draft7_walker &operator= (draft7_walker const &) = delete;
  draft7_walker &operator= (draft7_walker &&) = delete;
  ~draft7_walker () = default;

  static std::string
  document_id (value_t const &document, bool required)
  {
    location_t const at = { "", "", "/$id", nullptr };
    auto const id = document.find ("$id");
    if (id == document.cend ())
      {
        at.require (!required, "a registered schema needs an $id");
        return {};
      }
    at.require (id->is_string (), "expected a string identifier");
    std::string name = id->get<std::string> ();
    if (!name.empty () && name.back () == '#')
      name.pop_back ();
    at.require (!name.empty () && _valid_name (name),
                "expected a nonempty local identifier without a fragment");
    return name;
  }

  // Bound nesting before recursive JSON comparisons and copies, including
  // values inside enum, annotations and unconstrained additional properties.
  static void
  check_document (value_t const &doc, bool schema)
  {
    _check_json (doc, schema, { "", "", "", nullptr }, 0);
  }

  void
  validate (value_t const &input)
  {
    location_t const start = { "", _root_id, "", nullptr };
    _check_json (input, false, start, 0);
    _check_json (_root, true, start, 0);
    auto const stored = _documents.find (_root_id);
    if (stored != _documents.end () && !values::equal (stored->second, _root))
      start.rule ("$id").fail (failure_t::duplicate_id,
                               "root conflicts with a registered document");
    _check_schema (_root, start);
    mismatch_t first;
    _apply (_root, input, start, 0, first);
    if (first)
      throw std::move (*first);
  }

private:
  static int
  _hex (char ch)
  {
    if (ch >= '0' && ch <= '9')
      return ch - '0';
    if (ch >= 'a' && ch <= 'f')
      return ch - 'a' + 10;
    if (ch >= 'A' && ch <= 'F')
      return ch - 'A' + 10;
    return -1;
  }

  static bool
  _valid_name (std::string const &name)
  {
    for (std::size_t i = 0; i < name.size (); ++i)
      {
        auto const ch = static_cast<unsigned char> (name[i]);
        if (ch <= 0x20U || ch == 0x7fU || ch == '#')
          return false;
        if (ch == '%'
            && (name.size () - i < 3 || _hex (name[i + 1]) < 0
                || _hex (name[i + 2]) < 0))
          return false;
      }
    return true;
  }

  static std::string
  _pointer (std::string const &fragment, location_t const &at)
  {
    std::string decoded;
    for (std::size_t i = 0; i < fragment.size (); ++i)
      if (fragment[i] != '%')
        decoded += fragment[i];
      else
        {
          if (fragment.size () - i < 3 || _hex (fragment[i + 1]) < 0
              || _hex (fragment[i + 2]) < 0)
            at.fail (failure_t::invalid_reference, "invalid percent escape");
          decoded += static_cast<char> (_hex (fragment[i + 1]) * 16
                                        + _hex (fragment[i + 2]));
          i += 2;
        }
    return decoded;
  }

  static void
  _check_json (value_t const &node, bool schema, location_t const &at,
               std::size_t depth)
  {
    if (depth > 128)
      at.fail (failure_t::limit_exceeded, "JSON nesting exceeds 128");
    if ((!node.is_structured () && !node.is_null () && !node.is_boolean ()
         && !node.is_number () && !node.is_string ())
        || (node.is_number_float () && !std::isfinite (node.get<double> ())))
      at.fail (schema ? failure_t::invalid_schema : failure_t::parse_error,
               "expected a JSON value");
    if (!node.is_structured ())
      return;
    std::size_t index = 0;
    for (auto it = node.cbegin (); it != node.cend (); ++it)
      {
        auto const name
            = node.is_object () ? it.key () : std::to_string (index++);
        _check_json (*it, schema, schema ? at.rule (name) : at.child (name),
                     depth + 1);
      }
  }

  static bool
  _annotation (std::string const &key)
  {
    return key == "$schema" || key == "$comment" || key == "title"
           || key == "description" || key == "readOnly" || key == "writeOnly"
           || key == "default" || key == "examples";
  }

  static void
  _names (value_t const &list, bool types, location_t const &at)
  {
    at.require (list.is_array () && (!types || !list.empty ()),
                "expected an array of names");
    std::set<std::string> seen;
    for (auto const &item : list)
      at.require (
          item.is_string () && (!types || values::valid_type (item))
              && seen.insert (item.get_ref<std::string const &> ()).second,
          "invalid or duplicate name");
  }

  // Check schema positions once per call. Never interpret an instance
  // literal, default, example or property name as a schema keyword.
  void
  _check_schema (value_t const &node, location_t const &at)
  {
    if (!_checked.insert (&node).second || node.is_boolean ())
      return;
    at.require (node.is_object (), "expected a boolean or object schema");
    for (auto it = node.cbegin (); it != node.cend (); ++it)
      {
        auto const &key = it.key ();
        auto const &value = *it;
        auto const pos = at.rule (key);
        if (key == "$id")
          pos.require (at.pointer.empty (),
                       "nested schema identifiers are unsupported");
        else if (key == "$ref")
          pos.require (value.is_string (), "expected a reference string");
        else if (key == "properties" || key == "definitions" || key == "$defs")
          {
            pos.require (value.is_object (), "expected a map of schemas");
            for (auto part = value.cbegin (); part != value.cend (); ++part)
              _check_schema (*part, pos.rule (part.key ()));
          }
        else if (key == "items" || key == "additionalProperties")
          _check_schema (value, pos);
        else if (key == "oneOf" || key == "anyOf")
          {
            pos.require (value.is_array () && !value.empty (),
                         "expected a nonempty array of schemas");
            for (std::size_t i = 0; i < value.size (); ++i)
              _check_schema (value[i], pos.rule (std::to_string (i)));
          }
        else if (key == "type")
          {
            if (value.is_array ())
              _names (value, true, pos);
            else
              pos.require (values::valid_type (value), "invalid type name");
          }
        else if (key == "required")
          _names (value, false, pos);
        else if (key == "enum")
          pos.require (value.is_array () && !value.empty (),
                       "expected a nonempty array");
        else if (key == "minItems" || key == "maxItems" || key == "minLength"
                 || key == "maxLength")
          pos.require (values::integer (value)
                           && values::compare (value, 0) >= 0,
                       "expected a nonnegative integer");
        else if (key == "minimum" || key == "maximum"
                 || key == "exclusiveMinimum" || key == "exclusiveMaximum")
          pos.require (value.is_number (), "expected a numeric bound");
        else if (key == "pattern")
          {
            pos.require (value.is_string (), "expected a string pattern");
            try
              {
                _patterns.emplace (
                    &value, std::regex (value.get_ref<std::string const &> (),
                                        std::regex::ECMAScript));
              }
            catch (std::regex_error const &)
              {
                pos.fail (failure_t::invalid_schema,
                          "invalid ECMAScript pattern");
              }
          }
        else if (key != "const" && !_annotation (key) && _strict)
          pos.fail (failure_t::unsupported_keyword,
                    "unsupported schema keyword");
      }
  }

  value_t const &
  _document (std::string const &id, location_t const &at) const
  {
    if (id == _root_id)
      return _root;
    auto const it = _documents.find (id);
    if (it == _documents.end ())
      at.fail (failure_t::unknown_id, "unknown schema identifier");
    return it->second;
  }

  // The active chain contains only ancestors. A recursive schema can
  // reappear at a different instance, or in another alternative.
  void
  _reference (value_t const &node, value_t const &input, location_t const &at,
              std::size_t depth, mismatch_t &first)
  {
    auto const &text = node.at ("$ref").get_ref<std::string const &> ();
    reference_t link = { &node, nullptr, &input, text, at.chain };
    auto source = at.rule ("$ref");
    source.chain = &link;
    auto const hash = text.find ('#');
    std::string id = text.substr (0, hash);
    std::string const fragment
        = hash == std::string::npos ? std::string () : text.substr (hash + 1);
    if (!_valid_name (id) || !_valid_name (fragment))
      source.fail (failure_t::invalid_reference, "invalid reference syntax");
    if (id.empty ())
      id = at.id;
    auto const pointer = _pointer (fragment, source);
    auto const &document = _document (id, source);
    value_t const *target = nullptr;
    try
      {
        // Braces prevent the key overload from probing the deprecated
        // conversion from a JSON pointer to a string.
        target = &document.at ({ value_t::json_pointer (pointer) });
      }
    catch (value_t::exception const &)
      {
        source.fail (failure_t::invalid_reference, "unresolved JSON pointer");
      }
    for (reference_t const *p = &link; p != nullptr; p = p->parent)
      if ((p->schema == target || p->target == target)
          && p->instance == &input)
        source.fail (failure_t::cyclic_reference,
                     "reference cycle at the same instance");
    link.target = target;
    _check_schema (document, { at.instance, id, "", &link });
    if (_checked.count (target) == 0)
      source.fail (failure_t::invalid_reference,
                   "the pointer does not identify a schema");
    _apply (*target, input, { at.instance, id, pointer, &link }, depth + 1,
            first);
  }

  void
  _alternatives (value_t const &schemas, value_t const &input,
                 location_t const &at, std::size_t depth, mismatch_t &first,
                 bool exactly_one)
  {
    std::size_t matches = 0;
    std::string first_error;
    for (std::size_t i = 0; i < schemas.size (); ++i)
      {
        // Alternatives have independent results and share the walk budget.
        mismatch_t branch;
        _apply (schemas[i], input, at.rule (std::to_string (i)), depth + 1,
                branch);
        if (!branch)
          ++matches;
        else if (i == 0)
          first_error = branch->what ();
      }
    if (matches == 0)
      at.reject (first,
                 "no alternative matched. First failure - " + first_error);
    else if (exactly_one && matches > 1)
      at.reject (first, "multiple alternatives matched");
  }

  void
  _object (value_t const &schema, value_t const &input, location_t const &at,
           std::size_t depth, mismatch_t &first)
  {
    auto const required = schema.find ("required");
    if (!first && required != schema.cend ())
      for (auto const &field : *required)
        {
          auto const &name = field.get_ref<std::string const &> ();
          if (input.find (name) == input.cend ())
            {
              at.child (name)
                  .rule ("required")
                  .reject (first, "missing required property");
              break;
            }
        }
    auto const properties = schema.find ("properties");
    auto const extra = schema.find ("additionalProperties");
    if (properties == schema.cend () && extra == schema.cend ())
      return;
    for (auto it = input.cbegin (); it != input.cend (); ++it)
      {
        auto const &name = it.key ();
        if (properties != schema.cend ())
          {
            auto const rule = properties->find (name);
            if (rule != properties->cend ())
              {
                _apply (*rule, *it,
                        at.child (name).rule ("properties").rule (name),
                        depth + 1, first);
                continue;
              }
          }
        if (extra != schema.cend ())
          _apply (*extra, *it, at.child (name).rule ("additionalProperties"),
                  depth + 1, first);
      }
  }

  static void
  _bound (value_t const &schema, value_t const &number, location_t const &at,
          mismatch_t &first, char const *key, bool lower,
          bool exclusive = false)
  {
    if (first)
      return;
    auto const bound = schema.find (key);
    if (bound == schema.cend ())
      return;
    int const order = values::compare (number, *bound);
    if ((lower ? order < 0 : order > 0) || (exclusive && order == 0))
      at.rule (key).reject (first, "value outside bound");
  }

  void
  _string (value_t const &schema, std::string const &text,
           location_t const &at, mismatch_t &first) const
  {
    value_t const size = values::length (text);
    _bound (schema, size, at, first, "minLength", true);
    _bound (schema, size, at, first, "maxLength", false);
    auto const pattern = schema.find ("pattern");
    if (!first && pattern != schema.cend ())
      {
        try
          {
            if (!std::regex_search (text, _patterns.at (&*pattern)))
              at.rule ("pattern").reject (first, "pattern did not match");
          }
        catch (std::regex_error const &)
          {
            at.rule ("pattern").fail (failure_t::limit_exceeded,
                                      "regular expression evaluation failed");
          }
      }
  }

  void
  _array (value_t const &schema, value_t const &input, location_t const &at,
          std::size_t depth, mismatch_t &first)
  {
    _bound (schema, input.size (), at, first, "minItems", true);
    _bound (schema, input.size (), at, first, "maxItems", false);
    auto const items = schema.find ("items");
    if (items != schema.cend ())
      for (std::size_t i = 0; i < input.size (); ++i)
        _apply (*items, input[i], at.rule ("items").child (std::to_string (i)),
                depth + 1, first);
  }

  static void
  _assertions (value_t const &schema, value_t const &input,
               location_t const &at, mismatch_t &first)
  {
    auto const type = schema.find ("type");
    if (type != schema.cend () && !values::matches_type (*type, input))
      return at.rule ("type").reject (first, "unexpected instance type");
    auto const fixed = schema.find ("const");
    if (fixed != schema.cend () && !values::equal (*fixed, input))
      return at.rule ("const").reject (first, "value differs from const");
    auto const allowed = schema.find ("enum");
    if (allowed != schema.cend ())
      {
        for (auto const &item : *allowed)
          if (values::equal (item, input))
            return;
        at.rule ("enum").reject (first, "value absent from enum");
      }
  }

  void
  _apply (value_t const &schema, value_t const &input, location_t const &at,
          std::size_t depth, mismatch_t &first)
  {
    if (depth > 128 || _remaining == 0)
      at.fail (failure_t::limit_exceeded, "schema evaluation limit exceeded");
    --_remaining;
    if (schema.is_boolean ())
      {
        if (!schema.get<bool> ())
          at.reject (first, "false schema");
        return;
      }
    if (schema.find ("$ref") != schema.cend ())
      {
        _reference (schema, input, at, depth, first);
        return;
      }
    if (!first)
      _assertions (schema, input, at, first);
    if (input.is_object ())
      _object (schema, input, at, depth, first);
    else if (input.is_array ())
      _array (schema, input, at, depth, first);
    else if (!first && input.is_string ())
      _string (schema, input.get_ref<std::string const &> (), at, first);
    else if (!first && input.is_number ())
      {
        _bound (schema, input, at, first, "minimum", true);
        _bound (schema, input, at, first, "maximum", false);
        _bound (schema, input, at, first, "exclusiveMinimum", true, true);
        _bound (schema, input, at, first, "exclusiveMaximum", false, true);
      }
    auto const any = schema.find ("anyOf");
    if (any != schema.cend ())
      _alternatives (*any, input, at.rule ("anyOf"), depth, first, false);
    auto const one = schema.find ("oneOf");
    if (one != schema.cend ())
      _alternatives (*one, input, at.rule ("oneOf"), depth, first, true);
  }

  value_t const &_root;
  draft7_documents_t const &_documents;
  std::string _root_id;
  std::size_t _remaining;
  bool _strict;
  std::set<value_t const *> _checked;
  std::map<value_t const *, std::regex> _patterns;
};
} // namespace detail
} // namespace schema
} // namespace json
} // namespace applied
} // namespace lumex

#endif // !LUMEX_APPLIED_JSON_SCHEMA_JSON_DRAFT7_WALKER_HPP
