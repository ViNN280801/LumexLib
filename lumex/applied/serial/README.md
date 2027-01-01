# LumexSerialPort for port names, discovery and device probes {#lumex_serial}

Choose the operation by how much access you need. Resolving a saved name only builds a string. Discovery reads device information and can open ports. A protocol probe can also send bytes to a device.

## Convert a saved name to a device path

This program converts a fictional name and checks the result. It works even on a machine with no serial devices.

```cpp
#include <iostream>
#include <string>

#include "lumex/applied/serial/LumexSerialPort"

namespace port = lumex::applied::serial::port;

int
main ()
{
  std::string const path = port::resolve_serial_port_path (
      "ttyDemo0", port::Constants::KSERIAL_PORT_CHANNEL_TYPE);
  std::cout << path << '\n';
  return path == "/dev/ttyDemo0" ? 0 : 1;
}
```

The program prints `/dev/ttyDemo0` and exits with code 0, including on Windows. The resolver checks the case-sensitive `tty` and `COM` prefixes on every platform. For instance, `COM12` becomes `\\.\COM12`. It never checks whether the resulting path exists or the caller can open it.

On Linux, an absolute path passes through unchanged. A serial name such as `usb-FTDI_123` maps under `/dev/serial/by-id/`. A slot label such as `USB2` only gives a guess of `/dev/ttyUSB2` on Linux and stays `USB2` on Windows. An optional warning callback receives the guessed path in its message. Keep callbacks nonthrowing because the resolver is `noexcept`.

## Build and choose a discovery mode

The compiled target supports C++11 on Windows and Linux. For an installed package, call `find_package(LumexLib REQUIRED)` and `target_link_libraries(app PRIVATE lumex::serial)`. For a selective source build, enable `LUMEX_BUILD_CORE`, `LUMEX_BUILD_APPLIED` and `LUMEX_BUILD_SERIAL`. Keep utility, unicode and their dependencies enabled.

Use the functions in `lumex::applied::serial::enumeration` only when the application may inspect the host. Windows uses SetupAPI and the registry. Linux scans `/sys/class/tty` with a fallback to `/dev`. The default result uses short names. Set the final `need_full_path` argument to `true` to pass the path directly to an open operation.

| Function | What it does | When to use it |
| --- | --- | --- |
| `enumerate_serial_ports_without_probe` | Reads device metadata without opening ports. Every listed port has state `available`, meaning present. | Refresh a device picker without disturbing a session. |
| `enumerate_serial_ports_detailed` | Can briefly open each port to classify its state. Windows skips the open for recognized Bluetooth entries and marks them `available` on presence alone. | Check access when opening the listed devices is acceptable. |
| `enumerate_serial_port_names` | Calls detailed enumeration and keeps only the names or paths. | Use when the same probes are acceptable and the caller needs only strings. |

An empty list can also mean that discovery failed. For a probed port, `available` means the open succeeded and the handle was released. The next open can still fail. Windows maps access denied and sharing violations to `busy`. Linux reports `busy` for `EBUSY` and `denied` for `EACCES` or `EPERM`. Check device permissions on a denial. A timeout gives `unresponsive`. The state `free` covers absence and other open failures. Inspect `system_error` when present.

For busy ports, `holder_process_info` can be empty or contain only a hint. A separate lookup through `lumex::applied::serial::resolver::port_process_resolver::get_process_holding_port` can return an empty optional if permissions are insufficient. On Windows, skip this lookup for a port your process already holds because the query can deadlock.

## Probe one authorized device

Use `lumex::applied::serial::probe::SerialProber` only with a known device and a request its protocol accepts. The [serial workflow](https://github.com/ViNN280801/LumexLib/blob/f509a52b9c77f0b01f2ea57857d157f318224619/lumex/examples/serial/example_serial_workflow.cpp) can open real ports during discovery before it tries its sample path.

1. Construct one session with the device path and `serial_port_settings_t`. The defaults are 9600 baud, 8 data bits, no parity, one stop bit and no flow control. Construction leaves the port closed.
2. Call `probe` with the request and a predicate that recognizes a complete response. The call opens the port if needed, attempts to purge both buffers and sends the request. An empty request skips the write. The default response cap is 8192 bytes.
3. Check `status` before consuming `response`. The predicate sees the accumulated bytes after each nonempty read. Its exceptions propagate.
4. A successful open persists across probes. Serialize calls on the move-only session and release the port with `close ()` or destruction. On Windows an open worker can outlive a timeout and closes a handle that arrives late.

By default, the open, write and all reads share a 500 ms wait budget. Each operation receives the time left since the probe started. The call can take longer because the deadline cannot interrupt a buffer purge or your predicate.

| Phase | Outcome | Probe status |
| --- | --- | --- |
| Open | The open timed out. | `open_timeout` |
| Open | The system refused the open or configuration failed. | `open_failed` |
| Write | The request was not written in full, including when the write timed out. | `io_error` |
| Read | The read failed. | `io_error` |
| Read | A read timed out or made no progress before any bytes arrived. | `no_response` |
| Read | Some bytes arrived without acceptance. The response reached the cap or a later read timed out or made no progress. | `incomplete` |
| Read | The predicate accepted the accumulated response. | `responded` |

## Comparison with existing solutions

Native Windows communication APIs and POSIX `termios` give applications control over platform-specific settings. LumexSerialPort combines name conversion, discovery and a request-response loop with one deadline. Choose the native interface when a device requires controls outside `serial_port_settings_t`.

## Strengths and weaknesses

The separate discovery modes let a device picker avoid opening ports. A probe limits how much data it collects. Even with an empty request, it attempts to discard pending data and ignores errors from `PurgeComm` or `tcflush`. Use an open session's `read` to consume queued bytes without requesting a purge.
