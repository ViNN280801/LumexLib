#include <cstddef>
#include <cstdint>
#include <exception>
#include <fstream>
#include <initializer_list>
#include <limits>
#include <string>
#include <utility>
#include <vector>

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include "lumex/applied/json/LumexJson"
#include "lumex/core/string_view/view/LumexStringView.hpp"
#include "lumex/core/utility/attr/LumexAttributes.hpp"

namespace
{
using lumex::applied::json::schema::draft7_options_t;
using lumex::applied::json::schema::LumexJsonDraft7;
using lumex::applied::json::schema::LumexJsonSchemaRegistry;
using error_t = lumex::applied::json::schema::LumexJsonDraft7Exception;
using reason_t = lumex::applied::json::schema::LumexJsonDraft7Failure;
using json = nlohmann::json;

template <typename Action>
error_t
rejection (Action action)
{
  try
    {
      action ();
    }
  catch (error_t const &error)
    {
      return error;
    }
  ADD_FAILURE () << "expected a schema error";
  return { reason_t::parse_error, "", "", "", {}, "missing failure" };
}

void
expect_same_error (error_t const &expected, error_t const &actual)
{
  EXPECT_EQ (actual.reason (), expected.reason ());
  EXPECT_EQ (actual.instance_pointer (), expected.instance_pointer ());
  EXPECT_EQ (actual.schema_id (), expected.schema_id ());
  EXPECT_EQ (actual.schema_pointer (), expected.schema_pointer ());
  EXPECT_EQ (actual.reference_chain (), expected.reference_chain ());
  EXPECT_STREQ (actual.what (), expected.what ());
}

error_t
check_failure (json const &schema, json const &input, reason_t reason,
               std::string const &pointer,
               LumexJsonSchemaRegistry const &registry = {},
               draft7_options_t options = {})
{
  auto const validation
      = rejection ([&] { registry.validate (schema, input, options); });
  auto const normalization = rejection (
      [&]
        {
          LUMEX_ATTRIBUTE_MAYBE_UNUSED_VAR (
              registry.normalize (schema, input, options));
        });
  EXPECT_EQ (validation.reason (), reason);
  EXPECT_EQ (validation.schema_pointer (), pointer);
  expect_same_error (validation, normalization);
  return validation;
}

error_t
check_text_failure (json const &schema, char const *text, reason_t reason,
                    std::string const &rule, std::string const &instance,
                    LumexJsonSchemaRegistry const &registry = {},
                    draft7_options_t options = {})
{
  auto const error = check_failure (schema, json::parse (text), reason, rule,
                                    registry, options);
  EXPECT_EQ (error.instance_pointer (), instance);
  LumexJsonDraft7 const checker (schema, registry, options);
  expect_same_error (error, rejection ([&] { checker.validate (text); }));
  expect_same_error (
      error,
      rejection (
          [&]
            { LUMEX_ATTRIBUTE_MAYBE_UNUSED_VAR (checker.normalize (text)); }));
  return error;
}

void
check_text_success (json const &schema, char const *text,
                    draft7_options_t options = {})
{
  auto const input = json::parse (text);
  LumexJsonSchemaRegistry registry;
  EXPECT_NO_THROW (registry.validate (schema, input, options));
  EXPECT_EQ (registry.normalize (schema, input, options), input);
  LumexJsonDraft7 const checker (schema, registry, options);
  EXPECT_NO_THROW (checker.validate (text));
  EXPECT_EQ (checker.normalize (text), input);
}

TEST (LumexJsonDraft7Test, LoadsDirectoryPartsAndReportsTheWholeChain)
{
  std::string const file = __FILE__;
  auto const directory
      = file.substr (0, file.find_last_of ("/\\") + 1) + "parts/";
  LumexJsonSchemaRegistry registry;
  for (auto const *name : { "bundle.json", "labels.json" })
    {
      std::ifstream stream (directory + name);
      ASSERT_TRUE (stream.good ());
      registry.add (json::parse (stream));
    }
  auto const root = json::parse (R"({"$ref":"urn:sample:bundle"})");
  auto const input = json::parse (R"({"labels":["A12","Z99"]})");
  EXPECT_EQ (registry.normalize (root, input), input);
  auto const error
      = check_failure (root, json::parse (R"({"labels":["A12","wrong"]})"),
                       reason_t::mismatch, "/$defs/code/pattern", registry);
  EXPECT_EQ (error.instance_pointer (), "/labels/1");
  EXPECT_EQ (error.schema_id (), "urn:sample:labels");
  EXPECT_EQ (error.reference_chain (),
             (std::vector<std::string>{ "urn:sample:bundle",
                                        "urn:sample:labels#/definitions/label",
                                        "#/$defs/code" }));
  EXPECT_NE (std::string (error.what ()).find ("urn:sample:bundle"),
             std::string::npos);
  EXPECT_EQ (std::string (error.what ()).find ("wrong"), std::string::npos);
}

TEST (LumexJsonDraft7Test,
      OwnsRegisteredDocumentsAndRejectsInvalidOrConflictingIds)
{
  LumexJsonSchemaRegistry registry;
  for (auto const *text :
       { "false", "{}", R"({"$id":0})", R"({"$id":""})", R"({"$id":"a#x"})",
         R"({"$id":"a b"})", R"({"$id":"bad%"})" })
    EXPECT_EQ (
        rejection ([&] { registry.add (json::parse (text)); }).reason (),
        reason_t::invalid_schema);
  auto document = json::parse (R"({"$id":"urn:local#","type":"integer"})");
  registry.add (document);
  registry.validate (document, 42);
  document["type"] = "boolean";
  document["$id"] = "urn:local";
  EXPECT_EQ (rejection ([&] { registry.add (document); }).reason (),
             reason_t::duplicate_id);
  check_failure (document, true, reason_t::duplicate_id, "/$id", registry);
  auto const root = json::parse (R"({"$ref":"urn:local#"})");
  EXPECT_NO_THROW (registry.validate (root, 12));
  check_failure (root, true, reason_t::mismatch, "/type", registry);
}

TEST (LumexJsonDraft7Test,
      ResolvesEscapedPointersAndIgnoresRefSiblingAssertions)
{
  auto const root = json::parse (R"({
      "definitions":{"a/b~c d":{"oneOf":[false,{"type":"integer"}]}},
      "$ref":"#/definitions/a~1b~0c%20d/oneOf/1",
      "type":"string", "maximum":0
    })");
  LumexJsonSchemaRegistry registry;
  EXPECT_NO_THROW (registry.validate (root, 7));
  check_failure (root, "x", reason_t::mismatch,
                 "/definitions/a~1b~0c d/oneOf/1/type");
  auto const empty
      = json::parse (R"({"$defs":{"":{"const":1}},"$ref":"#%2F$defs/"})");
  EXPECT_EQ (registry.normalize (empty, 1), 1);
}

TEST (LumexJsonDraft7Test, InvalidReferencesAreNeverIgnored)
{
  draft7_options_t relaxed;
  relaxed.reject_unknown_keywords = false;
  for (auto const *name :
       { "#bad", "#/%", "#/%xz", "#/absent", "#/properties",
         "#/definitions/x~2", "#/oneOf/01", "#/oneOf/-", "#/oneOf/99",
         "#/title", "#/oneOf/0#", "bad name" })
    {
      auto root = json::parse (
          R"({"oneOf":[true,true],"properties":{},"title":"x"})");
      root["$ref"] = name;
      auto const error = check_failure (root, 0, reason_t::invalid_reference,
                                        "/$ref", {}, relaxed);
      ASSERT_EQ (error.reference_chain ().size (), 1U);
      EXPECT_EQ (error.reference_chain ().front (), name);
    }
  check_failure (json::parse (R"({"$ref":42})"), 0, reason_t::invalid_schema,
                 "/$ref");
  check_failure (json::parse (R"({"$ref":"https://example.invalid/schema"})"),
                 false, reason_t::unknown_id, "/$ref", {}, relaxed);
}

TEST (LumexJsonDraft7Test,
      ResolvesOnlyAppliedReferencesAndKeepsErrorsOutOfMatchCounts)
{
  auto const root
      = json::parse (R"({"properties":{"unused":{"$ref":"missing"}}})");
  EXPECT_NO_THROW (
      LumexJsonSchemaRegistry ().validate (root, json::object ()));
  auto const error
      = check_failure (root, json::parse (R"({"unused":null})"),
                       reason_t::unknown_id, "/properties/unused/$ref");
  EXPECT_EQ (error.instance_pointer (), "/unused");
  for (auto const *name : { "anyOf", "oneOf" })
    {
      json schema;
      schema[name] = json::parse (R"([true,{"$ref":"missing"}])");
      check_text_failure (schema, "1", reason_t::unknown_id,
                          std::string ("/") + name + "/1/$ref", "");
    }
}

TEST (LumexJsonDraft7Test,
      ResolvesReferencesAfterAnEarlierMismatchInAnAlternative)
{
  auto const array = json::parse (R"({
    "anyOf":[true,{"maxItems":0,"items":{"$ref":"urn:unknown"}}]
  })");
  auto const error = check_text_failure (array, "[7]", reason_t::unknown_id,
                                         "/anyOf/1/items/$ref", "/0");
  EXPECT_EQ (error.reference_chain (),
             (std::vector<std::string>{ "urn:unknown" }));
  auto const object = json::parse (R"({
    "oneOf":[{"required":["count"],"properties":{
      "label":{"$ref":"urn:unknown"}
    }},true]
  })");
  check_text_failure (object, R"({"label":null})", reason_t::unknown_id,
                      "/oneOf/0/properties/label/$ref", "/label");
  auto const nested = json::parse (R"({
    "anyOf":[{"type":"null","oneOf":[{"$ref":"urn:part"}]},true]
  })");
  LumexJsonSchemaRegistry registry;
  registry.add (json::parse (R"({
    "$id":"urn:part","properties":{"label":{"$ref":"urn:unknown"}}
  })"));
  auto const cause
      = check_text_failure (nested, R"({"label":"ok"})", reason_t::unknown_id,
                            "/properties/label/$ref", "/label", registry);
  EXPECT_EQ (cause.schema_id (), "urn:part");
  EXPECT_EQ (cause.reference_chain (),
             (std::vector<std::string>{ "urn:part", "urn:unknown" }));
}

TEST (LumexJsonDraft7Test, ChecksLaterMembersItemsAndSiblingAlternatives)
{
  for (auto const *rule :
       { R"({"type":"string"})", R"({"const":42})", R"({"enum":[false]})",
         R"({"required":["id"]})", R"({"properties":{"count":false}})" })
    {
      SCOPED_TRACE (rule);
      auto schema = json::parse (rule);
      schema["properties"]["label"]["$ref"] = "urn:unknown";
      check_text_failure (schema, R"({"count":4,"label":0})",
                          reason_t::unknown_id, "/properties/label/$ref",
                          "/label");
      json wrapped;
      wrapped["anyOf"] = json::array ({ schema, true });
      check_text_failure (wrapped, R"({"label":null,"count":0})",
                          reason_t::unknown_id,
                          "/anyOf/0/properties/label/$ref", "/label");
    }
  auto const extra = json::parse (R"({
    "enum":[{}],"additionalProperties":{"$ref":"urn:unknown"}
  })");
  check_text_failure (extra, R"({"a/b~":0})", reason_t::unknown_id,
                      "/additionalProperties/$ref", "/a~1b~0");
  auto const rows = json::parse (R"({
    "items":{"type":"object","properties":{"tag":{"$ref":"urn:unknown"}}}
  })");
  check_text_failure (rows, R"([false,{},{"tag":3}])", reason_t::unknown_id,
                      "/items/properties/tag/$ref", "/2/tag");
  auto const branches = json::parse (R"({
    "anyOf":[false],"oneOf":[{"$ref":"urn:unknown"}]
  })");
  check_text_failure (branches, "9", reason_t::unknown_id, "/oneOf/0/$ref",
                      "");
}

TEST (LumexJsonDraft7Test, ResolvesOnlyReferencesApplicableToTheInstance)
{
  auto const object = json::parse (R"({
    "type":"object","required":["id"],"properties":{"tag":{"$ref":"urn:unknown"}}
  })");
  auto const array = json::parse (R"({
    "minItems":1,"items":{"$ref":"urn:unknown"}
  })");
  check_text_failure (object, "{}", reason_t::mismatch, "/required", "/id");
  check_text_failure (array, "[]", reason_t::mismatch, "/minItems", "");
  json schema;
  schema["anyOf"] = json::array ({ true, object, array });
  check_text_success (schema, "{}");
  check_text_success (schema, "[]");
  check_text_success (schema, "4");
  schema["oneOf"] = json::array ({ true, array });
  check_text_success (schema, "[]");
  auto const reference = json::parse (R"({
    "$defs":{"a/b~":true},"$ref":"#%2F$defs%2Fa~1b~0",
    "properties":{"tag":{"$ref":"urn:unknown"}}
  })");
  check_text_success (reference, R"({"tag":0})");
  check_text_failure (
      json::parse (R"({"$defs":{"no":false},"$ref":"#/$defs/no"})"), "null",
      reason_t::mismatch, "/$defs/no", "");
}

TEST (LumexJsonDraft7Test, KeepsTheFirstMismatchUnlessASchemaErrorOccurs)
{
  auto schema = json::parse (R"({
    "required":["id"],"properties":{"label":false},"anyOf":[false]
  })");
  check_text_failure (schema, R"({"label":0})", reason_t::mismatch,
                      "/required", "/id");
  schema["properties"]["label"] = json::parse (R"({"$ref":"#/missing"})");
  check_text_failure (schema, R"({"label":0})", reason_t::invalid_reference,
                      "/properties/label/$ref", "/label");
  schema["properties"]["label"]["$ref"] = "#/properties/label";
  check_text_failure (schema, R"({"label":0})", reason_t::cyclic_reference,
                      "/properties/label/$ref", "/label");
  LumexJsonSchemaRegistry registry;
  registry.add (json::parse (R"({"$id":"urn:bad","required":false})"));
  schema["properties"]["label"]["$ref"] = "urn:bad";
  check_text_failure (schema, R"({"label":0})", reason_t::invalid_schema,
                      "/required", "/label", registry);
  auto const items = json::parse (R"({
    "$defs":{"none":false},"items":{"$ref":"#/$defs/none"}
  })");
  auto const error = check_text_failure (items, "[1,2]", reason_t::mismatch,
                                         "/$defs/none", "/0");
  EXPECT_EQ (error.reference_chain (),
             (std::vector<std::string>{ "#/$defs/none" }));
}

TEST (LumexJsonDraft7Test, SharesOneBudgetAcrossMismatchesAndReferences)
{
  auto const schema = json::parse (R"({
    "$defs":{"number":{"type":"number"}},
    "oneOf":[true,{"maxItems":0,"items":{"$ref":"#/$defs/number"}}]
  })");
  draft7_options_t options;
  options.max_evaluations = 4;
  auto const error
      = check_text_failure (schema, "[42]", reason_t::limit_exceeded,
                            "/$defs/number", "/0", {}, options);
  EXPECT_EQ (error.reference_chain (),
             (std::vector<std::string>{ "#/$defs/number" }));
  options.max_evaluations = 5;
  check_text_success (schema, "[42]", options);
}

TEST (LumexJsonDraft7Test,
      DetectsLocalAndCrossDocumentCyclesButAllowsRecursionWithProgress)
{
  LumexJsonSchemaRegistry registry;
  registry.add (json::parse (R"({"$id":"urn:b","$ref":"urn:a"})"));
  auto const root = json::parse (R"({"$id":"urn:a","$ref":"urn:b"})");
  auto const error
      = check_failure (root, 1, reason_t::cyclic_reference, "/$ref", registry);
  EXPECT_EQ (error.schema_id (), "urn:b");
  EXPECT_EQ (error.reference_chain (),
             (std::vector<std::string>{ "urn:b", "urn:a" }));
  check_failure (json::parse (R"({"$ref":"#"})"), 1,
                 reason_t::cyclic_reference, "/$ref");
  check_failure (json::parse (R"({"anyOf":[true,{"$ref":""}]})"), 1,
                 reason_t::cyclic_reference, "/anyOf/1/$ref");
  auto const tree = json::parse (
      R"({"type":"object","properties":{"next":{"$ref":"#"}}})");
  EXPECT_NO_THROW (
      registry.validate (tree, json::parse (R"({"next":{"next":{}}})")));
  auto const leaf
      = check_failure (tree, json::parse (R"({"next":{"next":null}})"),
                       reason_t::mismatch, "/type");
  EXPECT_EQ (leaf.instance_pointer (), "/next/next");
  auto const repeated
      = json::parse (R"({"definitions":{"n":{"type":"integer"}},
      "items":{"$ref":"#/definitions/n"}})");
  EXPECT_NO_THROW (registry.validate (repeated, json::array ({ 1, 2, 3 })));
}

TEST (LumexJsonDraft7Test,
      StrictChecksIncludeUnusedPropertiesButExcludeDataAndAnnotations)
{
  auto const root = json::parse (
      R"({"properties":{"a~/":{"unknown":true,"type":"boolean"}}})");
  auto const error
      = check_failure (root, json::object (), reason_t::unsupported_keyword,
                       "/properties/a~0~1/unknown");
  EXPECT_EQ (error.instance_pointer (), "");
  draft7_options_t relaxed;
  relaxed.reject_unknown_keywords = false;
  LumexJsonSchemaRegistry registry;
  EXPECT_NO_THROW (registry.validate (root, json::object (), relaxed));
  check_failure (root, json::parse (R"({"a~/":1})"), reason_t::mismatch,
                 "/properties/a~0~1/type", registry, relaxed);
  auto const annotations = json::parse (R"({
    "$schema":"http://json-schema.org/draft-07/schema#",
    "$comment":"annotation", "title":"Name", "description":"Text",
    "readOnly":true,"writeOnly":false,
    "default":{"$ref":"ignored"},"examples":[{"unexpected":true}],
    "const":{"unknown":1}, "enum":[{"unknown":1}], "properties":{"unknown":true}
  })");
  EXPECT_NO_THROW (
      registry.validate (annotations, json::parse (R"({"unknown":1})")));
}

TEST (LumexJsonDraft7Test,
      RejectsMalformedKnownKeywordsEvenWhenUnknownKeywordsAreAllowed)
{
  draft7_options_t relaxed;
  relaxed.reject_unknown_keywords = false;
  for (auto const *text : { R"({"type":[]})",
                            R"({"type":"date"})",
                            R"({"type":[1]})",
                            R"({"type":["string","string"]})",
                            R"({"required":["x","x"]})",
                            R"({"required":true})",
                            R"({"required":[1]})",
                            R"({"properties":null})",
                            R"({"additionalProperties":3})",
                            R"({"items":[true]})",
                            R"({"enum":[]})",
                            R"({"enum":{}})",
                            R"({"oneOf":[]})",
                            R"({"anyOf":0})",
                            R"({"anyOf":[null]})",
                            R"({"minimum":false})",
                            R"({"exclusiveMinimum":"1"})",
                            R"({"maxItems":-1})",
                            R"({"minLength":0.1})",
                            R"({"pattern":"["})",
                            R"({"pattern":1})",
                            R"({"$defs":[]})",
                            R"({"items":{"$id":"urn:nested"}})" })
    {
      SCOPED_TRACE (text);
      EXPECT_EQ (rejection (
                     [&]
                       {
                         LumexJsonSchemaRegistry ().validate (
                             json::parse (text), nullptr, relaxed);
                       })
                     .reason (),
                 reason_t::invalid_schema);
    }
}

TEST (LumexJsonDraft7Test,
      ChecksPresentNullAndMissingRequiredMembersWithoutChangingTheInput)
{
  auto const root = json::parse (R"({
    "type":"object","required":["a/b~","extra"],
    "properties":{"a/b~":{"type":["string","null"]},"opt":{"default":5}}
  })");
  auto input = json::parse (R"({"a/b~":null,"extra":{"keep":true}})");
  LumexJsonSchemaRegistry registry;
  auto copy = registry.normalize (root, input);
  EXPECT_EQ (copy, input);
  EXPECT_EQ (copy.count ("opt"), 0U);
  copy["extra"]["keep"] = false;
  EXPECT_NE (copy, input);
  input.erase ("a/b~");
  auto const error
      = check_failure (root, input, reason_t::mismatch, "/required");
  EXPECT_EQ (error.instance_pointer (), "/a~1b~0");
  input["a/b~"] = false;
  EXPECT_EQ (check_failure (root, input, reason_t::mismatch,
                            "/properties/a~1b~0/type")
                 .instance_pointer (),
             "/a~1b~0");
  input["a/b~"] = "";
  input.erase ("extra");
  EXPECT_EQ (check_failure (root, input, reason_t::mismatch, "/required")
                 .instance_pointer (),
             "/extra");
}

TEST (LumexJsonDraft7Test, AppliesAdditionalPropertiesOnlyToUndeclaredMembers)
{
  auto root = json::parse (
      R"({"properties":{"id":{"type":"string"}},"additionalProperties":false})");
  auto const input = json::parse (R"({"id":"ok","a/b~":2})");
  auto const error = check_failure (root, input, reason_t::mismatch,
                                    "/additionalProperties");
  EXPECT_EQ (error.instance_pointer (), "/a~1b~0");
  LumexJsonSchemaRegistry registry;
  root["additionalProperties"] = true;
  EXPECT_EQ (registry.normalize (root, input), input);
  root["additionalProperties"]
      = json::parse (R"({"minimum":2,"type":"number"})");
  EXPECT_EQ (registry.normalize (root, input), input);
  root["additionalProperties"]["minimum"] = 3;
  check_failure (root, input, reason_t::mismatch,
                 "/additionalProperties/minimum");
  check_failure (json::parse (R"({"additionalProperties":false})"), input,
                 reason_t::mismatch, "/additionalProperties");
}

TEST (LumexJsonDraft7Test,
      EvaluatesAlternativesIndependentlyAndCombinesSiblingAssertions)
{
  auto root = json::parse (R"({"oneOf":[{"type":"number"},{"type":"integer"}],
      "anyOf":[{"minimum":-2},{"minimum":-1}],"maximum":4})");
  LumexJsonSchemaRegistry registry;
  EXPECT_EQ (registry.normalize (root, 1.25), 1.25);
  check_failure (root, 1, reason_t::mismatch, "/oneOf");
  check_failure (root, "string", reason_t::mismatch, "/oneOf");
  check_failure (root, 4.5, reason_t::mismatch, "/maximum");
  check_failure (root, -2.5, reason_t::mismatch, "/anyOf");
  auto const refs = json::parse (
      R"({"anyOf":[{"$ref":"#/$defs/n"},false],"$defs":{"n":{"type":"number"}}})");
  auto const error
      = check_failure (refs, "string", reason_t::mismatch, "/anyOf");
  EXPECT_NE (std::string (error.what ()).find ("#/$defs/n/type"),
             std::string::npos);
  EXPECT_NE (std::string (error.what ()).find ("via $ref"), std::string::npos);
}

TEST (LumexJsonDraft7Test,
      ChecksBooleansConstAndEnumWithStructuralNumericEquality)
{
  LumexJsonSchemaRegistry registry;
  EXPECT_EQ (registry.normalize (true, nullptr), nullptr);
  check_failure (false, nullptr, reason_t::mismatch, "");
  auto const fixed
      = json::parse (R"({"const":{"a":[1,true]},"enum":[{"a":[1.0,true]}]})");
  EXPECT_NO_THROW (
      registry.validate (fixed, json::parse (R"({"a":[1.0,true]})")));
  check_failure (fixed, nullptr, reason_t::mismatch, "/const");
  check_failure (fixed, json::parse (R"({"a":[1,1]})"), reason_t::mismatch,
                 "/const");
  check_failure (json::parse (R"({"const":null,"enum":[0]})"), nullptr,
                 reason_t::mismatch, "/enum");
  check_failure (json::parse (R"({"type":"integer","const":"x"})"), "x",
                 reason_t::mismatch, "/type");
  EXPECT_NO_THROW (registry.validate (
      json::parse (R"({"type":["boolean","null"]})"), false));
  EXPECT_NO_THROW (registry.validate (
      json::parse (R"({"type":["array","object"]})"), json::array ()));
}

TEST (LumexJsonDraft7Test,
      EnforcesInclusiveAndExclusiveBoundsAtStoredPrecision)
{
  LumexJsonSchemaRegistry registry;
  auto root = json::parse (R"({"minimum":-2,"maximum":3})");
  EXPECT_NO_THROW (registry.validate (root, -2.0));
  EXPECT_NO_THROW (registry.validate (root, 3));
  EXPECT_NO_THROW (registry.validate (root, "unrelated"));
  check_failure (root, -2.1, reason_t::mismatch, "/minimum");
  check_failure (root, 3.1, reason_t::mismatch, "/maximum");
  root["exclusiveMinimum"] = -2;
  root["exclusiveMaximum"] = 3.0;
  check_failure (root, -2.0, reason_t::mismatch, "/exclusiveMinimum");
  check_failure (root, 3, reason_t::mismatch, "/exclusiveMaximum");
  auto const largest = (std::numeric_limits<std::uint64_t>::max) ();
  auto const smallest = (std::numeric_limits<std::int64_t>::min) ();
  check_failure (json{ { "minimum", largest } }, -1, reason_t::mismatch,
                 "/minimum");
  check_failure (json{ { "maximum", smallest } }, largest, reason_t::mismatch,
                 "/maximum");
  check_failure (json{ { "maximum", largest } }, static_cast<double> (largest),
                 reason_t::mismatch, "/maximum");
  check_failure (json{ { "enum", json::array ({ largest }) } }, -1,
                 reason_t::mismatch, "/enum");
  check_failure (json{ { "const", 9007199254740993ULL } }, 9007199254740992.0,
                 reason_t::mismatch, "/const");
  EXPECT_NO_THROW (registry.validate (json ({ { "type", "integer" } }), 2.0));
  check_failure (json{ { "type", "integer" } }, 1.5, reason_t::mismatch,
                 "/type");
}

TEST (LumexJsonDraft7Test, CountsCodePointsAndArrayItemsAndSearchesForPatterns)
{
  auto const root = json::parse (R"({"minItems":1.0,"maxItems":2,"items":{
    "type":"string","minLength":2,"maxLength":3,"pattern":"[0-9]"}})");
  auto const input = json::parse (R"(["\ud83d\ude809","e\u03011"])");
  LumexJsonSchemaRegistry registry;
  EXPECT_EQ (registry.normalize (root, input), input);
  EXPECT_NO_THROW (registry.validate (root, json::array ({ "12" })));
  check_failure (root, json::array (), reason_t::mismatch, "/minItems");
  check_failure (root, json::array ({ "12", "12", "12" }), reason_t::mismatch,
                 "/maxItems");
  auto const error
      = check_failure (root, json::parse (R"(["12","\ud83d\ude80"])"),
                       reason_t::mismatch, "/items/minLength");
  EXPECT_EQ (error.instance_pointer (), "/1");
  check_failure (root, json::array ({ "1234" }), reason_t::mismatch,
                 "/items/maxLength");
  check_failure (root, json::array ({ "abc" }), reason_t::mismatch,
                 "/items/pattern");
}

TEST (LumexJsonDraft7Test, AppliesLimitsToBothModesAndDoesNotSwallowExhaustion)
{
  auto const root = json::parse (R"({"anyOf":[true,true]})");
  draft7_options_t options;
  options.max_evaluations = 2;
  check_failure (root, 0, reason_t::limit_exceeded, "/anyOf/1", {}, options);
  options.max_evaluations = 3;
  EXPECT_EQ (LumexJsonSchemaRegistry ().normalize (root, 0, options), 0);
  json deep = nullptr;
  for (std::size_t i = 0; i < 129; ++i)
    {
      json next = json::array ();
      next.push_back (std::move (deep));
      deep = std::move (next);
    }
  check_failure (true, deep, reason_t::limit_exceeded, "");
  check_failure (true, (std::numeric_limits<double>::infinity) (),
                 reason_t::parse_error, "");
}

TEST (LumexJsonDraft7Test, RawInterfacesShareRegistryAndReportTheSameFailure)
{
  LumexJsonSchemaRegistry registry;
  auto const root = json::parse (R"({"$ref":"urn:quantity"})");
  registry.add (
      json::parse (R"({"$id":"urn:quantity","type":"number","minimum":1})"));
  LumexJsonDraft7 const bound (root, registry);
  registry = LumexJsonSchemaRegistry ();
  lumex::applied::json::validation::ILumexJsonSchemaValidator const &validator
      = bound;
  lumex::applied::json::normalization::ILumexJsonNormalizer const &normalizer
      = bound;
  std::exception_ptr error = std::make_exception_ptr (0);
  validator.validate ("1", error);
  EXPECT_FALSE (error);
  EXPECT_EQ (normalizer.normalize ("1.0"), 1.0);
  auto const violation = rejection ([&] { validator.validate ("0"); });
  EXPECT_EQ (violation.schema_pointer (), "/minimum");
  EXPECT_EQ (violation.schema_id (), "urn:quantity");
  error = std::make_exception_ptr (0);
  auto const other = rejection (
      [&]
        {
          LUMEX_ATTRIBUTE_MAYBE_UNUSED_VAR (normalizer.normalize ("0", error));
        });
  EXPECT_FALSE (error);
  EXPECT_STREQ (other.what (), violation.what ());
  EXPECT_EQ (
      rejection ([&] { validator.validate (lumex_string_view ()); }).reason (),
      reason_t::parse_error);
  EXPECT_EQ (
      rejection ([&] { validator.validate (lumex_string_view ("1\0x", 3)); })
          .reason (),
      reason_t::parse_error);
  EXPECT_EQ (rejection ([&] { validator.validate ("1e999"); }).reason (),
             reason_t::parse_error);
}

TEST (LumexJsonDraft7Test, ReportingPolicyIsIndependentOfKeywordPolicy)
{
  auto const schema = json::parse (R"({"unsupported":true,"const":null})");
  LumexJsonDraft7 const reporting (schema, {}, {}, false);
  std::exception_ptr error;
  EXPECT_NO_THROW (reporting.validate ("1"));
  EXPECT_EQ (reporting.normalize ("1"), nullptr);
  reporting.validate ("null", error);
  ASSERT_TRUE (error);
  EXPECT_EQ (rejection ([&] { std::rethrow_exception (error); }).reason (),
             reason_t::unsupported_keyword);
  draft7_options_t options;
  options.reject_unknown_keywords = false;
  LumexJsonDraft7 const relaxed (schema, {}, options, false);
  EXPECT_EQ (relaxed.normalize ("null", error), nullptr);
  EXPECT_FALSE (error);
  EXPECT_EQ (relaxed.normalize ("1", error), nullptr);
  ASSERT_TRUE (error);
  EXPECT_EQ (rejection ([&] { std::rethrow_exception (error); }).reason (),
             reason_t::mismatch);
  relaxed.validate ("bad", error);
  ASSERT_TRUE (error);
  EXPECT_EQ (rejection ([&] { std::rethrow_exception (error); }).reason (),
             reason_t::parse_error);
  relaxed.validate ("null", error);
  EXPECT_FALSE (error);
}

TEST (LumexJsonDraft7Test,
      PreservesTheSnapshotAndErrorPolicyAcrossCopiesAndMoves)
{
  LumexJsonSchemaRegistry registry;
  registry.add (json::parse (R"({
    "$id":"urn:batch","anyOf":[true,{"maxItems":0,"items":{"$ref":"urn:item"}}]
  })"));
  LumexJsonSchemaRegistry snapshot;
  snapshot = registry;
  registry.add (json::parse (R"({"$id":"urn:item","type":"number"})"));
  auto const root = json::parse (R"({"$ref":"urn:batch"})");
  EXPECT_NO_THROW (registry.validate (root, json::array ({ 2 })));
  LumexJsonDraft7 original (root, std::move (snapshot), {}, false);
  LumexJsonDraft7 copy (original);
  original = LumexJsonDraft7 (true);
  LumexJsonDraft7 moved (std::move (copy));
  original = moved;
  std::exception_ptr error;
  original.validate ("[2]", error);
  ASSERT_TRUE (error);
  auto const cause = rejection ([&] { std::rethrow_exception (error); });
  EXPECT_EQ (cause.reason (), reason_t::unknown_id);
  EXPECT_EQ (cause.instance_pointer (), "/0");
  EXPECT_EQ (cause.schema_id (), "urn:batch");
  EXPECT_EQ (cause.schema_pointer (), "/anyOf/1/items/$ref");
  EXPECT_EQ (cause.reference_chain (),
             (std::vector<std::string>{ "urn:batch", "urn:item" }));
  EXPECT_EQ (moved.normalize ("[]", error), json::array ());
  EXPECT_FALSE (error);
  EXPECT_EQ (moved.normalize ("[2]", error), nullptr);
  ASSERT_TRUE (error);
  expect_same_error (cause,
                     rejection ([&] { std::rethrow_exception (error); }));
}
} // namespace
