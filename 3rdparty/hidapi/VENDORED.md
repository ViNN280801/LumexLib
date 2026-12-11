# hidapi 0.16.0

- **Upstream:** https://github.com/libusb/hidapi, tag `hidapi-0.16.0`
- **Archive:** `https://github.com/libusb/hidapi/archive/refs/tags/hidapi-0.16.0.tar.gz`. SHA256 not recorded: the tag archive was unpacked before this vendoring, and the machine's proxy answers the archive endpoint with HTTP 407, so the archive could not be downloaded again to hash it. Compute it on the next download and record it here.
- **Vendored:** 11.12.2026, from a tree at tag `hidapi-0.16.0` (`VERSION` reads `0.16.0`)
- **License:** hidapi is offered under three licenses (`LICENSE.txt`); LumexLib uses it under the **BSD** license (`LICENSE-bsd.txt`). `LICENSE-gpl3.txt` and `LICENSE-orig.txt` are kept unchanged, as upstream requires.

## Taken

`hidapi/hidapi.h`; `windows/` sources and headers (`hid.c`, `hidapi_descriptor_reconstruct.c/.h`, `hidapi_cfgmgr32.h`, `hidapi_hidclass.h`, `hidapi_hidpi.h`, `hidapi_hidsdi.h`, `hidapi_winapi.h`); `linux/hid.c` (hidraw); `libusb/hid.c`, `hidapi_libusb.h`, `hidapi_libusb_report_descriptor.h` (new in 0.16.0), `hidapi_thread_pthread.h`; `mac/hid.c`, `hidapi_darwin.h`; `src/core/hidapi_input_ring.h` (new in 0.16.0: the libusb and macOS backends include it as `"../src/core/hidapi_input_ring.h"`, so the relative path has to stay); `udev/69-hid.rules` (template for the Linux permission rule); `LICENSE*.txt`, `AUTHORS.txt`, `VERSION`.

## Left out

Upstream build systems (CMake, autotools, meson, Visual Studio projects, makefiles), `hidapi.rc`, `android/`, `netbsd/`, `hidtest/`, `testgui/`, `documentation/`, `doxygen/`, `dist/`, `pc/`, `src/`, `subprojects/`, CI files. LumexLib builds the sources with its own CMake (`cmake/LumexHidapi.cmake`).

## Local changes

None. The 0.15.0 copy needed no patch either, but its Windows backend failed to compile when a consumer defined `WIN32_LEAN_AND_MEAN` (the macro takes `<wtypes.h>` and `<winioctl.h>` off the `windows.h` path); 0.16.0 undefines the macro at the top of `windows/hid.c`, so the backend compiles either way and `cmake/LumexHidapi.cmake` no longer forces a header in. Upstream answered on 11.12.2026 that no backport to 0.15.x is planned.

## Relation to other copies

Another library in the same process may carry its own hidapi copy, possibly built from **0.16.0 sources** with another header. This tree is the full 0.16.0 release, so both copies run the same hidapi code in one process (Linux symbol interposition, transport specification F3). LumexLib never calls `hid_exit`.
