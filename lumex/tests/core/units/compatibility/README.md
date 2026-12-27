# Checking both catalog editions on Linux

From the current source root, set `previous` to the absolute path of a local v2.0.4.1 source tree. Only its headers are used. The current tree needs its CMake submodule. Run this on the host architecture, including ARM64 when available.

```sh
cmake -S lumex/tests/core/units/compatibility -B build/catalog \
    -DCMAKE_BUILD_TYPE=Debug -DPREVIOUS_SOURCE_DIR="$previous"
cmake --build build/catalog --parallel 2 --target previous_first current_first
(cd build/catalog && ctest -R '^units[.]compatibility[.]' --output-on-failure)
```

The two C++11 objects check pressure spellings, lookup and formatting with their own catalog. Linking both ways makes either object eligible to provide a shared inline definition. Debug keeps calls visible that an optimizing compiler might inline.

Run the conversion suites separately to check the default arithmetic route, the two-product and exact routes, and compilation with unsafe floating-point optimizations.

```sh
cmake -S . -B build/units -DCMAKE_BUILD_TYPE=Debug -DLUMEX_BUILD_TESTS=ON \
    -DLUMEX_DEBUG_SYMBOLS=OFF -DCMAKE_CXX_FLAGS_DEBUG=-O2
cmake --build build/units --parallel 2 --target \
    LumexUnitsApiCxx11Tests LumexUnitsApiTwoProductCxx11Tests \
    LumexUnitsApiExactCxx11Tests LumexUnitsApiUnsafeMathCxx11Tests
(cd build/units && ctest --output-on-failure --timeout 180 -R '^units[.]api[.].*[.]cxx11$')
(cd build/units && ctest -V -R '^units[.]api[.].*GivenTheRouteMacro_.*[.]cxx11$')
```
