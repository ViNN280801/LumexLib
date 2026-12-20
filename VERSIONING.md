# Versioning

LumexLib uses `MAJOR.MINOR.PATCH.TWEAK`. The first three components follow
[Semantic Versioning 2.0.0](https://semver.org/spec/v2.0.0.html), including any guarantees
of binary compatibility. The fourth number, `TWEAK`, is a project extension.

## How to choose a component

Compare all changes in the release with the last published version on the same release
line. If several rows apply, increment the highest applicable component and reset every
component to its right to zero.

| Component | When to increment it | Example change | After `2.3.4.5` |
| --- | --- | --- | --- |
| `MAJOR` | A change breaks the public API or a binary compatibility guarantee (ABI). | Removing the `to_utf8(const std::wstring&)` overload from `unicode` breaks callers that pass a wide string directly. | `3.0.0.0` |
| `MINOR` | A new feature preserves API and ABI compatibility, or a public feature is deprecated. | The `unicode` module adds a UTF-8 validation function. Existing conversion calls still work. | `2.4.0.0` |
| `PATCH` | A bug fix preserves API and ABI compatibility. | A fix makes `to_utf8(str, length)` process the full input again, including embedded null characters. | `2.3.5.0` |
| `TWEAK` | All changes leave functionality, behavior and compatibility unchanged. | A build test covers static Boost.Context with `BOOST_ALL_DYN_LINK`. The shipped libraries and their behavior stay the same. | `2.3.4.6` |

A release with a bug fix and new tests increments `PATCH`. Add a compatible feature to
the same release and it increments `MINOR`. A fix that breaks a public contract requires
`MAJOR`.

## What to check for compatibility

- **API.** Check public headers, functions, classes, templates, macros and their
  documented behavior. For [Unicode conversions](lumex/core/unicode/convert/LumexUnicodeConvert.hpp),
  check both the signature and how the explicit-length overload handles embedded nulls.
- **ABI.** Check exported symbols, calling conventions, sizes and layouts of public
  types. A break in guaranteed compatibility with an existing binary requires `MAJOR`
  even if its source still compiles.
- **Header-only modules.** Check whether code built with previous and current versions
  of inline functions and templates can safely coexist in the same program.

## Writing and comparing versions

Each component is a nonnegative integer. Compare components numerically from left to
right. For example, `2.3.4.9 < 2.3.4.10 < 2.3.5.0`.

Set the version in `project(LumexLib VERSION ...)` in [CMakeLists.txt](CMakeLists.txt).
At release time, date the section in [CHANGELOG.md](CHANGELOG.md), tag the commit
`vMAJOR.MINOR.PATCH.TWEAK` and publish the GitHub release.

On Windows the [build rules](cmake/LibraryVersioning.cmake) put all four components in
`FILEVERSION` and `PRODUCTVERSION` of each DLL. On Linux each shared library's SONAME
includes `MAJOR.MINOR`. Before a `MINOR` release, verify that the loader can still resolve
the dependencies of existing clients wherever that compatibility is guaranteed.
Breaking the guarantee requires `MAJOR`.

Releases from `v1.0.2.0` through `v2.0.4.1` used an earlier policy. For example, adding
modules in `v2.0.3.0` incremented `PATCH`, and an ABI break that preserved the API would
have incremented `MINOR`. Keep those tags and release notes as published.

In three-component SemVer, a prerelease follows a hyphen and precedes the corresponding
release in version order, as in `2.4.0-rc.1 < 2.4.0`. Build metadata follows a plus sign,
as in `2.4.0+build.17`, and does not affect precedence. In the four-component scheme,
`TWEAK` counts when comparing versions.

Keep published versions and their contents unchanged. Publish any correction under a new
version number.
