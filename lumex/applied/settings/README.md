# LumexSettings for section and key preferences {#lumex_settings}

Use `ILumexSettings` when each preference has a section, a key and a string value. A view can store its scale as `"2"` and remove the override when the user returns to the default. The application decides how to interpret the string.

## Set and clear an override

The INI backend also works in memory. This program checks that an empty update leaves an existing value intact, then removes the key explicitly.

```cpp
#include <iostream>
#include <string>

#include "lumex/applied/settings/LumexSettings"

int
main ()
{
  lumex::applied::settings::ini::LumexSettingsINI settings;
  settings.add ("view", "scale", "2");
  settings.add ("view", "scale", "");
  std::string const scale = settings.get ("view", "scale");
  if (scale != "2")
    return 1;

  settings.remove ("view", "scale");
  if (!settings.get ("view", "scale").empty ())
    return 2;
  std::cout << "scale=" << scale << '\n';
}
```

The program prints `scale=2`. The string returned by `get` is a copy. All three backends ignore `add` if the section, key or value is empty. A missing key and an empty value read from a file both give an empty string. Choose a distinct stored value if the application needs to tell those states apart.

## Build and select a backend

The compiled library supports C++11 on Windows and Unix systems including Linux. For an installed package, use `find_package(LumexLib REQUIRED)` and `target_link_libraries(app PRIVATE lumex::settings)`. In a selective source build enable `LUMEX_BUILD_CORE`, `LUMEX_BUILD_APPLIED`, `LUMEX_BUILD_SETTINGS` and the modules required for `lumex::filesystem`, `lumex::logging` and `lumex::time`. These three targets are public dependencies.

Pass the format explicitly to `LumexSettingsFactory::create`, for example `LumexSettingsFactory::create (LumexSettingsExtensions::INI)`. It returns a `std::unique_ptr<ILumexSettings>`. Check for a null pointer before use. An unavailable backend or unknown format gives a null result.

| Format | Availability | How to store the example |
| --- | --- | --- |
| `INI` | Always available with settings | Put `scale=2` under `[view]`. |
| `JSON` | The vendored nlohmann header enables `LUMEX_SETTINGS_WITH_JSON`. | Use `{"view":{"scale":"2"}}`. |
| `XML` | Building `lumex::xml` adds a public dependency and enables `LUMEX_SETTINGS_WITH_XML`. | Use `<settings><view><scale>2</scale></view></settings>`. |

The target supplies the feature definitions to consumers. The JSON reader converts numbers and booleans to strings, skips arrays and nulls, and places top-level scalar keys in the `settings` section. Saving writes string values grouped by section. The XML reader uses leaf elements as keys. A leaf directly under the root belongs to a section named after the root. Saving creates a `settings` root and uses section and key names as element names, so choose names valid in XML.

## Load, validate and repair preferences

1. Call `load (path)` on a fresh backend and check the result. Use a `std::string` or `lumex::path`. Syntax alone cannot establish that any settings loaded. For example, an INI file containing only `[view]` can pass `is_ini_valid` and still make `load` return `false` after clearing the old values.
2. Validate the returned strings against application rules. For a scale that permits only `"1"` and `"2"`, reject other text even if the file parsed successfully. Change values with `add` or `remove`, then check `save (path)` to confirm that the write succeeded.
3. For automatic recovery, give `LumexSettingsGuard` a shared settings object and a filename. When `load` returns `false`, `ensure_exists_with_defaults` attempts a backup, calls the supplied creation function and reloads if that function succeeds. The callback must save the defaults. Backup failure does not block regeneration, so use explicit recovery if preserving the original is mandatory.

For individual keys, `ensure_keys_with_defaults` examines the current in-memory values. By default it replaces empty strings. A supplied validator decides whether to keep each value, including an empty one. Rejection or a thrown validation exception selects the default. The method returns `true` only if it selected defaults and saved successfully. A `false` result can mean either no change or failure. A failed save can leave changes in memory.

The [settings workflow](https://github.com/ViNN280801/LumexLib/blob/f509a52b9c77f0b01f2ea57857d157f318224619/lumex/examples/settings/example_settings_workflow.cpp) shows both recovery calls. Run it in an empty working directory because it deletes any existing `lumex_settings_workflow.ini` before creating a new one. Guard operations can also write diagnostics through `LumexLogging`.

## Comparison with existing solutions

A nested `std::map` works for in-memory preferences and lets callers distinguish a missing entry from an empty string. `ILumexSettings` adds file parsing, serialization and a common interface across formats. For JSON arrays or typed numbers, use a JSON document directly. For XML attributes or repeated sibling elements, use `lumex::xml`.

## Strengths and weaknesses

- Code that reads and updates strings can use the same section and key names across backends. The guard lets applications repair selected preferences without replacing every setting.
- Saving reconstructs the document from the stored strings. Comments, original layout and richer document structure can be lost.
- Coordinate access to a shared backend. The guard locks its own operations, and direct calls on the settings object bypass that lock.
