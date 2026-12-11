/* cmake/hidapi_sdk_compat.h
 *
 * Forced into the vendored hidapi C target on Windows by cmake/LumexHidapi.cmake
 * (/FI for cl.exe and clang-cl, -include for GCC and clang), so that
 * 3rdparty/hidapi stays byte-identical to upstream.
 *
 * The Windows branch of hidapi's hidapi_cfgmgr32.h (the one taken without
 * HIDAPI_USE_DDK) defines PKEY_DeviceInterface_Bluetooth_* with
 * DEFINE_PROPERTYKEY, whose expansion starts with "const PROPERTYKEY". The
 * Windows SDK declares PROPERTYKEY in <wtypes.h>; its <propkeydef.h> carries
 * only the macro. windows.h reaches <wtypes.h> through ole2.h, and
 * WIN32_LEAN_AND_MEAN (Windows SDK 10.0.26100.0 and 10.0.28000.0 checked,
 * cl.exe 14.51, 11.12.2026) removes that include: the header then fails with
 * C2054/C2085/C2143 and windows/hid.c with C2065 for the three keys.
 */
#ifndef LUMEX_HIDAPI_SDK_COMPAT_H
#define LUMEX_HIDAPI_SDK_COMPAT_H

#include <wtypes.h>

#endif /* LUMEX_HIDAPI_SDK_COMPAT_H */
