# Linux test prerequisites

Configure with `-DLUMEX_BUILD_TESTS=ON`. Use a fresh build directory when switching compilers, standard libraries or HID backends. Run CTest with `-V` to see why an optional check was skipped.

## Build report

`LumexLib-build-info.json` needs Python 3.8 or newer. Set `-DPython3_EXECUTABLE=/path/to/python3` when CMake selects an older interpreter. With `LUMEX_GENERATE_BUILD_INFO=ON`, configuration reports an unavailable interpreter. A Python 3 interpreter older than 3.8 causes CTest to skip `cmake.build_info_report`. With no Python interpreter, the report test is absent.

`cmake.source_revision_roots` uses Python 3.8 or newer and local Git repositories. It checks the revision and build report from a checkout, linked worktree, submodule and source archive. An archive inside another repository must report `superproject unavailable` in `LumexLib-source-revision.rev` and `git.available` set to `false` in the JSON report. The test skips when Git is missing.

For a shared build with both modules enabled, build the two libraries whose metadata the tests read. Use CMake 3.19 or newer for the JSON checks.

```sh
cmake --build build --parallel 2 --target LumexCore_utility LumexCore_contracts
(cd build && ctest -V -R '^cmake[.](configure_build_info_python|build_info_report|source_revision_listing|source_revision_roots)$')
```

## Linux device support

The two hidapi fixtures each need a C compiler and the development files for their backend. Use `pkg-config --exists libudev` for the default `hidraw` backend and `pkg-config --exists libusb-1.0` for `-DLUMEX_HIDAPI_BACKEND=libusb`. A missing development package skips only the corresponding fixture. To require the chosen backend when building transport, configure with `-DLUMEX_TRANSPORT_WITH_HID=ON`.

`cmake.wiring_transport_udev_install` checks the installation rules and selected text in both udev templates. Where [udevadm verify](https://www.freedesktop.org/software/systemd/man/latest/udevadm.html) is available, `cmake.transport_udev_verify` also parses both files. It skips group lookup because the destination host decides which device groups to use. Neither check installs rules or triggers devices.

```sh
(cd build && ctest -V -R '^cmake[.](consumer_third_party_hidapi(_libusb)?|wiring_transport_udev_install|transport_udev_verify)$')
```

## ThreadSanitizer

Use a separate Debug build with `-DLUMEX_USE_TSAN=ON`. With Clang on Linux, use a toolchain that defaults to libstdc++ and select `-DLUMEX_CLANG_STDLIB=DEFAULT`, or use a libc++ built with ThreadSanitizer. Clang 23 with an uninstrumented libc++ can report apparent races in shared ownership code because the sanitizer misses synchronization inside the shared library. The test support covers specific `shared_ptr` operations on libc++ ABI version 1. Reproduce any report with a suitable runtime before drawing conclusions.

## Logger

Link the CMake target `lumex::logger` to inherit `Threads::Threads`. The Conan component `applied_logger` includes `pthread` on non-Windows platforms and `dl` on Linux. Run `cmake.wiring_posix_system_libraries` to check the CMake and Conan dependencies together.
