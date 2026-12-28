# Local JSON Schema validation

Include `lumex/applied/json/LumexJson`, link `lumex::json` and provide nlohmann/json 3.x. The module is header-only and requires C++11 with exceptions enabled.

Use `lumex::applied::json::schema::LumexJsonSchemaRegistry` for parsed documents. It owns copies of registered schemas. Load the files you trust and pass the schema objects to `add` in any order. The registry performs no file or network access.

```cpp
#include <nlohmann/json.hpp>

#include "lumex/applied/json/LumexJson"

namespace schema = lumex::applied::json::schema;

nlohmann::json check_batch (nlohmann::json const &input)
{
  schema::LumexJsonSchemaRegistry registry;
  registry.add (nlohmann::json::parse (R"({
    "$id":"urn:sample:labels",
    "definitions":{"label":{"type":"string","minLength":1}}
  })"));
  auto const root = nlohmann::json::parse (R"({
    "type":"array", "minItems":1,
    "items":{"$ref":"urn:sample:labels#/definitions/label"}
  })");
  return registry.normalize (root, input);
}
```

Call `registry.validate(root, input)` to check without copying the result. Both operations run the same checks. Normalization returns a validated copy that retains permitted extra properties and explicit nulls. Optional properties stay absent and defaults are annotations. A required property must exist even when its type allows null.

For raw JSON text, `schema::LumexJsonDraft7 checker(root, registry)` binds a snapshot to `validation::ILumexJsonSchemaValidator` and `normalization::ILumexJsonNormalizer`. Both interfaces live under `lumex::applied::json`. The checker parses once per call. A registry can serve concurrent readers while it stays unchanged.

## Supported draft-07 subset

| Rule | Behavior |
| --- | --- |
| Boolean schema, `type`, `const`, `enum` | A type can be a name or a nonempty list of distinct names. Whole floating-point values satisfy `integer`. Comparisons use the numeric values stored by nlohmann/json. |
| `properties`, `required`, `additionalProperties` | Object members can be required independently of `properties`. Extra members are allowed by default. Use `false` to reject them or a schema to check their values. |
| `items`, `minItems`, `maxItems` | One schema checks every element. Size limits are inclusive. |
| `minimum`, `maximum`, `exclusiveMinimum`, `exclusiveMaximum` | Numeric bounds apply only to numbers. |
| `minLength`, `maxLength`, `pattern` | Length counts Unicode code points in valid UTF-8. Pattern matching uses `std::regex_search` with ECMAScript syntax on UTF-8 bytes. Anchor the pattern for a full match. |
| `anyOf`, `oneOf` | At least one or exactly one branch must match. All branches are checked. An invalid reference or schema fails the operation even when another branch matches. |
| `$id`, `$ref`, `definitions`, `$defs` | Each registered document needs a unique root identifier. The entry schema can be anonymous. A reference takes precedence over sibling assertions. |
| `$schema`, `$comment`, `title`, `description`, `default`, `examples`, `readOnly`, `writeOnly` | Ignored. Declaring a dialect does not change the supported rules. |

The registry matches identifiers as exact local keys, ignoring a trailing empty fragment. Nested identifiers, anchors and relative URI resolution are unsupported. An empty reference or `#` selects the current document. A fragment such as `#/definitions/a~1b` selects a schema in that document. A named reference can include a fragment. URI percent escapes are decoded before RFC 6901 pointer escapes. A referenced document becomes the base of its own local pointers.

Each walk checks the shape and keywords of the entry schema, including unused properties and definitions. Other documents are checked on first use. Reference lookup is lazy. An absent property, an empty array or a rule for a different instance type causes no lookup for that property or item. A schema containing `$ref` applies just the referenced schema to the value. Recursion may descend to a child value. A cycle at the same value fails.

The walker resolves every applicable reference for present values, including explicit nulls. It continues through object members, array elements and all alternatives even after a mismatch. For example, if an array exceeds `maxItems`, an unknown `$ref` in `items` still fails validation and normalization, even when a different `anyOf` branch matches. A schema error, a reference error or an exhausted budget stops the walk immediately. Otherwise each branch retains its first mismatch, and only matching branches count toward `anyOf` and `oneOf`.

## Errors and limits

Both operations throw `schema::LumexJsonDraft7Exception` by default. Inspect `reason()`, `instance_pointer()`, `schema_id()`, `schema_pointer()` and `reference_chain()`. The empty pointer selects the root. Missing members have their own instance pointer. If no alternative matches, the message includes the first branch failure.

Set `schema::draft7_options_t::reject_unknown_keywords` to `false` only when ignoring unknown keywords is intentional. Known rules and references remain active. Pass the options as the third argument to the registry operations or the raw checker constructor. To capture raw errors independently, use `schema::LumexJsonDraft7 checker(root, registry, options, false)` and pass a `std::exception_ptr` to `validate` or `normalize`. Check the pointer even if normalization returned null, since null can be valid. The single-argument calls discard suppressed errors.

Only use trusted schemas. Regular expressions can consume excessive time and stack even on short inputs. Bound input sizes before parsing and review expressions for the expected input range. The evaluation budget does not limit parsing, regex work or the size of an individual comparison. The walker accepts JSON nesting and evaluation depth up to 128 edges and allows 1,000,000 schema applications per call by default. All branches share this budget. A reference and its target each count as one application. Set `draft7_options_t::max_evaluations` for a different budget. Supply parsed documents with valid UTF-8 keys and strings.

The existing `LumexJsonSchemaTraverser`, `LumexJsonSchemaValidator` and `LumexJsonSchemaNormalizer` retain their original keyword set, path syntax, error policy and projection behavior. Choose the new API explicitly to enable local references and draft-07 checks.
