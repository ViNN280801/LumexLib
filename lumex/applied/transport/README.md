\page Transport Transport for byte streams and messages

## Overview

Choose the interface by the boundary the caller must preserve.

| Data | Interface | Physical or network endpoint | In-memory endpoint |
| --- | --- | --- | --- |
| A sequence of bytes | `stream::byte_stream` | `serial::make_serial_stream`, `net::make_tcp_stream` | `testing::make_mock_stream` |
| One complete message per operation | `datagram::message_transport` | `net::make_udp_socket`, `hid::make_hid_device` | `testing::make_mock_datagram` |

Link `lumex::transport` and include the umbrella header. The module wraps standalone Asio and supports synchronous deadlines and asynchronous completion tokens from C++11.

```cpp
#include "lumex/applied/transport/LumexTransport"
```

The independent `lumex/core/framing` codecs split a stream or decode a message. Enable framing to use `framed_stream` or `framed_datagram`. Add the protocol module to exchange typed requests and replies with a generated client. Start with a simulated device to check command semantics before choosing a physical endpoint.

## First run with an installed package

Run two `MEASURE` requests entirely in memory. The simulated sensor answers the first and ignores the second. This example needs no attached device, external service or wall-clock delay.

Use CMake 3.18 or later, Ninja and a C++11 compiler matching the installed package and architecture. The library must have `LUMEX_BUILD_TRANSPORT`, `LUMEX_BUILD_FRAMING`, `LUMEX_BUILD_PROTOCOL` and `LUMEX_TRANSPORT_WITH_TESTING` enabled. If configuration reports a missing option, enable it in the library build and reinstall the package.

Start in an empty working directory and adjust the installation prefix. The commands below use the example installed in `share/examples/transport/sensor` with `LUMEX_INSTALL_EXAMPLES=ON`.

If you skipped the examples, create a `sensor` directory and copy [CMakeLists.txt](../../examples/transport/sensor/CMakeLists.txt) and [main.cpp](../../examples/transport/sensor/main.cpp) into it. Both files are available in `share/doc/html` with the HTML manual and in `lumex/examples/transport/sensor` in the source tree. Use `-S sensor` in place of the installed example path.

### Linux

```sh
prefix=/opt/LumexLib
cmake -S "$prefix/share/examples/transport/sensor" -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$prefix"
cmake --build build --parallel --target sensor
./build/sensor
```

### Windows

Use Developer PowerShell for the target architecture. The second line adds the runtime DLLs to this session's search path.

```powershell
$prefix = 'C:\LumexLib'
$env:PATH = "$prefix\bin;$env:PATH"
cmake -S "$prefix/share/examples/transport/sensor" -B build -G Ninja -DCMAKE_BUILD_TYPE=Release "-DCMAKE_PREFIX_PATH=$prefix"
cmake --build build --parallel --target sensor
.\build\sensor.exe
```

### Check the result

Expect exit code 0 and two lines of output.

```text
MEASURE: 42
MEASURE: timeout
```

If CMake cannot find the package, replace the prefix argument with `-DLumexLib_DIR=...` pointing to the directory containing `LumexLibConfig.cmake`.

### How the exchange works

The project uses `find_package(LumexLib CONFIG REQUIRED)`. The imported target supplies headers and transitive dependencies. The protocol table describes a command and a one-byte answer. A SLIP codec delimits frames.

1. `make_mock_stream(context.get_executor(), mock_options)` creates two ends. The client takes the opened `mock.stream`. A `device_simulator` uses `mock.control` to receive requests and send replies.
2. Give both the transport and the dialogue timers the same `clock.source()`. Give the simulator the same clock. `run_until` polls ready handlers and advances to the next event.
3. `set_reply` supplies 42. Before the second call, `set_behavior(behavior::silent())` suppresses the reply. The program checks the skipped request and `protocol_errc::timeout` at 100 ms. Each call has 200 ms of virtual time to finish. A missing callback fails the example.

### Run the simulator

To try custom handlers, device state, retries and datagrams, make a local copy of the sensor project. Place [example_protocol_simulator.cpp](../../examples/protocol/example_protocol_simulator.cpp) and [example_protocol_lamp.hpp](../../examples/protocol/example_protocol_lamp.hpp) beside `main.cpp`. Both files are in `share/doc/html` with the manual and in `lumex/examples/protocol` in the source tree. Add these lines to the copy of `CMakeLists.txt`.

```cmake
add_executable(simulator example_protocol_simulator.cpp)
target_link_libraries(simulator PRIVATE lumex::protocol lumex::transport)
target_compile_features(simulator PRIVATE cxx_std_11)
```

Repeat the configure command for your platform with `-S sensor -B build-simulator` from the parent of the local `sensor` directory. Run `cmake --build build-simulator --parallel --target simulator`, then run `./build-simulator/simulator` on Linux or `.\build-simulator\simulator.exe` on Windows. Expect the last line to read `all as expected`. If the program reports `nothing to show`, check the protocol, framing and testing options in the installed library.

## Build and installation

| Library option | Default | Effect |
| --- | --- | --- |
| `LUMEX_BUILD_TRANSPORT` | ON | Requires serial, expected, span, contracts and utility |
| `LUMEX_TRANSPORT_WITH_SPAWN` | ON | Builds the bundled Boost.Context for `asio::yield_context` |
| `LUMEX_TRANSPORT_WITH_TESTING` | ON | Includes public testing headers, mocks, virtual time and exchange tools |
| `LUMEX_TRANSPORT_LOG_MIN_LEVEL` | TRACE | Lowest severity compiled into the module |
| `LUMEX_TRANSPORT_WITH_HID` | ON where supported | Enables the USB HID adapter using bundled hidapi 0.16.0 |
| `LUMEX_HIDAPI_BACKEND` | hidraw | Linux backend. Use libudev for hidraw or libusb-1.0 for libusb |
| `LUMEX_BUILD_FUZZERS` | OFF | Enables Clang libFuzzer targets and the `fuzz` CTest label with tests enabled |

The protocol module installs the header-only `protocol/dsl` vocabulary. Framing adds `lumex::framing`, `framed/` and `LUMEX_TRANSPORT_WITH_FRAMING=1`. With both modules, the transport links `lumex::protocol`, advertises `LUMEX_TRANSPORT_WITH_PROTOCOL=1` and provides the frame link and dialogue engine through `protocol/LumexTransportProtocol.hpp`. The umbrella exposes the configured set. A package built without testing excludes the optional testing interfaces. Configure and test a consumer against the same package that will be deployed.

Transport links statically even with `LUMEX_BUILD_SHARED_LIBS=ON`. Every executable and shared library has its own error category, shutdown service and log sink. On ELF, transport and hidapi use hidden visibility. Keep consumer implementation symbols hidden with `CMAKE_CXX_VISIBILITY_PRESET hidden`, but retain Asio's own default visibility. Defining `ASIO_DISABLE_VISIBILITY` splits thread-local state needed by Asio's epoll reactor and scheduler across binaries. Windows DLLs each have their own copy. Use matching Asio versions and configuration in every module sharing an `io_context`. The package ships Asio 1.36 with `ASIO_STANDALONE` and `ASIO_NO_DEPRECATED`. `LUMEX_ASIO_DIR` accepts a consumer copy of the same version.

Before packaging on Windows, check the public headers in Developer PowerShell with the same toolchain you use for the application. From a source checkout with tests enabled in `build`, run the following once for the MSVC build and once for the clang-cl build, substituting each build directory.

```powershell
cmake -E chdir build ctest -C Release --output-on-failure --no-tests=error -R '^cmake[.](consumer_transport_warnings(_debug)?|dialogue_compile_checks)$'
```

Expect three passing checks. The two consumer builds exercise completion tokens under `/WX` in Release and Debug. The dialogue check compiles valid calls and verifies the diagnostics for invalid calls. If a check is skipped, verify that the compiler environment is active. After installation, run the [sensor example](#first-run-with-an-installed-package) against the installed prefix to check the package and runtime paths.

## Threads and lifetime

- Construct the transport on an executor, normally from `stream::io_runner`, which owns an `io_context` and worker threads.
- Each transport serializes operations on its strand. You can call `cancel ()` and `close ()` from any thread. Pending operations end with `transport_errc::cancelled`.
- Completion handlers never run inside the initiating call. Handlers keep the implementation alive. Destroying a byte stream, even in its handler, starts a close and returns immediately.
- Destruction of the context discards queued handlers and the pending handlers held by implementations. This breaks ownership cycles involving a handler capturing its owner's `shared_ptr`. Keep every destination executor alive until the originating context has drained or been destroyed.

If a handler on another context holds the last reference to a client, drain that completion while the stream's context is still alive. Releasing the client can post a close back to the stream.

To check shutdown and cancellation during a pending TCP open, build `LumexTransportCxx11Tests` and `LumexTransportNetCxx11Tests` with transport testing enabled. Run these four cases from the source checkout.

```sh
cmake -E chdir build ctest -C Release --output-on-failure --no-tests=error -R '^transport[.](LumexTransportHandlerCycle[.]H[567]_.*|net[.]LumexTcpStreamTest[.]GivenAnOpenInProgress_WhenClosed_ThenItEndsCancelledAtOnce)[.]cxx11$'
```

The tests start a lookup for `127.0.0.1` and pause the stream's context before it processes the result. No listener or external route is needed. Shutdown must release the client without invoking its handler. An explicit `close ()` must deliver `cancelled` exactly once, even after the context processes the late lookup result.

## Synchronous calls

```cpp
namespace tr = lumex::applied::transport;

tr::stream::io_runner runner;  // Share one worker between transports.
tr::net::tcp_options_t options;
options.host = "192.0.2.10";
options.port = 4001;
tr::stream::byte_stream tcp = tr::net::make_tcp_stream (runner.get_executor (), options);

tr::status_result_t opened = tcp.open (tr::deadline_t (3000));
std::vector<std::uint8_t> reply (64);
tr::io_result_t got = tcp.read_some (tr::mutable_bytes_t (reply), tr::deadline_t (500));
if (!got.has_value () && got.error () == tr::error::transport_errc::timeout)
  ;  // The peer has not replied. The stream remains open.
```

A synchronous call starts an asynchronous operation and waits. When the deadline expires it requests cancellation, waits for completion and returns `timeout`. Reserve time for cancellation and completion to cross the strand. The executor needs a running thread. Calling synchronously from that executor returns `would_deadlock` for supported contexts, thread pools and their strands.

A blocking OS open can outlive cancellation. A late success cannot change the completed result. The worker closes any late handle. A subsequent open may have to wait for that worker.

## Asynchronous calls

Pass a completion token to `async_open`, `async_read_some`, `async_write_some`, `async_write_all`, `async_receive` or `async_send`. Keep buffer storage alive until completion.

| Style | Example | Requirement |
| --- | --- | --- |
| Callback | `stream.async_read_some (buffer, [] (std::error_code e, std::size_t n) { ... })` | C++11 |
| Future | `stream.async_open (asio::use_future).get ()` | C++11 |
| Deferred | `auto op = stream.async_read_some (buffer, asio::deferred);` then `std::move (op) (token)` | C++11 |
| Stackful coroutine | `stream.async_read_some (buffer, yield[error])` in `asio::spawn` | Spawn feature |
| Coroutine | `co_await stream.async_read_some (buffer, asio::use_awaitable)` | C++20 |

Bind a cancellation slot with `asio::bind_cancellation_slot`, use `asio::cancel_after` or a coroutine. A terminal signal for a pending operation cancels **every pending operation on that transport**, including a concurrent read during a write. Partial and total cancellation alone have no effect. The transport remains usable.

Serialize the cancellation signal with completion on the handler executor. Once the transport hands off the result, a later signal has no effect even while the handler waits in its executor queue. An earlier signal can still affect other pending operations while the original completes. Initiate `cancel_after` on the transport strand. Bind its handler to a strand rather than an unsequenced multithreaded runner. A serial or HID open and path resolution use workers that may finish after cancellation.

A transport holds no outstanding work on a separate completion executor. If `run ()` there must wait for a completion, keep an `executor_work_guard` or use an `io_runner`. Declare the destination context first so it outlives pending operations.

```cpp
asio::io_context ui;  // The completion context must outlive
tr::stream::io_runner runner;  // the runner and its pending operations.

tr::stream::byte_stream stream = make_stream (runner.get_executor ());

auto guard = asio::make_work_guard (ui);  // Keep run() alive until completion.
stream.async_read_some (buffer, asio::bind_executor (ui,
    [&guard] (std::error_code error, std::size_t bytes)
      {
        guard.reset ();  // Release the work guard.
        // ...
      }));
ui.run ();

// Destroying ui first would leave a pending completion
// with a destination that no longer exists.
```

## Errors

Compare `error::transport_errc` values within one binary. Across DLL boundaries use `error::is_transport_error (code, transport_errc::disconnected)`, which also recognizes the category name `"lumex.transport"`.

| Error | Handling |
| --- | --- |
| `timeout`, `cancelled` | Check deadlines and explicit cancellation. Portable equivalents are `std::errc::timed_out` and `std::errc::operation_canceled`. |
| `closed`, `not_open`, `disconnected` | Check the link state. EOF and TCP reset map to disconnection. |
| `would_deadlock` | Move the synchronous caller off the executor thread. |
| `invalid_endpoint` | Check address and name resolution. |
| `report_too_large`, `bad_report_descriptor`, `unknown_report_id` | Check the HID descriptor, ID and payload length. |
| `permission_denied` | Check device permissions. The portable equivalent is `std::errc::permission_denied`. |

Asio's `operation_aborted` maps to cancellation. Other OS failures generally preserve `std::system_category`. POSIX serial open maps `EACCES` and `EPERM` to permission denial. Windows COM open preserves `ERROR_ACCESS_DENIED`, which can mean the port is busy.

## Logging

The default sink sends warnings and errors to `std::cerr`. `log::log_record_t` carries severity, component, instance, message and bytes. Select a sink, threshold and component filter with `log::set_log_sink`, `log::set_log_level` and `log::set_component_filter`. Components include `transport.serial`, `transport.tcp`, `transport.udp` and `transport.hid`. At trace level every transferred chunk can appear in logs. `log::format_dump` shows hex and control names, up to 256 bytes by default. Use synthetic traffic when sharing logs.

With `LUMEX_BUILD_LOGGER` the target advertises `LUMEX_TRANSPORT_WITH_LOGGER`. Call `log::install_lumex_logger_sink ()` in each binary that sends records to LumexLogger. The threshold follows changes to `enable_logs` and becomes `off` while logging is disabled. If all eight notification slots are taken the call returns false and sets the threshold once. Restore the default sink with `log::uninstall_lumex_logger_sink ()`. A transport-only application needs the logger's `trigger_file_watcher` or a `log::lumex_logger_watch_timer` to detect changes while logging is off. Destroy the timer before its runner.

## Statistics

Use `byte_stream::statistics ()` or `message_transport::statistics ()` for a `statistics::statistics_t` snapshot. Atomic counters cover incoming and outgoing bytes, operations, messages, successful opens, errors by category, timeouts, cancellations and last activity. Read a baseline or call `reset_statistics ()` before measuring a new interval.

## Linux device access

A denied open of a serial or hidraw device returns `permission_denied`. With error logging enabled the opening worker reports the node, owner, group, mode and suggested correction. The I/O thread avoids user database lookups. Review the [udev examples](../../examples/transport/udev/README.md) in `share/LumexLib/udev`, including `99-lumex-serial.rules` and `70-lumex-uaccess.rules`. Restrict rules to the intended device and users.

## Sessions and reconnection

Use `session::stream_session` or `session::message_session` to reopen a device after link loss. Supply a factory that creates a fresh transport per attempt. Recheck device identity after a reconnect if your protocol requires it.

```cpp
namespace ss = tr::session;

ss::serial_selector_t selector;  // Select the USB adapter by identity.
selector.vid = "16E0";
selector.serial_number = "B71946KX";
selector.settings.baud_rate = 115200;

ss::session_options_t options;
options.name = "device";
options.policy.max_attempts = 0;  // Retry without a count limit.
ss::stream_session link (runner.get_executor (), ss::make_serial_factory (selector), options);

ss::device_watcher watcher (runner.get_executor ());  // Poll once a second.
watcher.watch_presence (selector, link.presence_sink ());

link.open (tr::deadline_t (5000));
link.async_read_some (buffer, handler);  // A lost link starts recovery.
```

- Watch `channel_state` with `state_snapshot ()`, `async_wait_state_change` or `on_state_change`. A session starts `closed`, becomes `connecting`, then `open`. Link loss takes it to `reconnecting`. Exhausting `max_attempts` enters `faulted`. Start a new cycle with `start ()`, or call `close ()` to return to `closed`.
- Set `reconnect_policy_t` to control retries. The first attempt normally starts immediately. Subsequent delays follow `initial_delay * multiplier^(n - 1)` up to `max_delay`, with jitter and at least 1 ms between attempts. A short-lived link without traffic counts as a failed attempt. A session that transferred data and immediately disconnected must still wait before retrying. A watchdog calling `drop_connection ()` needs received data to count the previous link as useful. Use `reject_connection ()` to reject a bad peer and `open_timeout` to bound each attempt.
- A session I/O failure classified by `is_link_lost` starts recovery before invoking the handler. Cancellation, timeout, potential deadlock and an oversized report do not trigger recovery. If the session is idle, feed device presence through `presence_sink ()` from `device_watcher`. `set_device_present (false)` suspends retries and `true` resumes them immediately. An operation started while disconnected returns `not_open`. The session never resends application commands on its own.
- Choose `make_serial_factory` by path or USB adapter VID, PID and serial number. Resolution runs at each open, so the adapter can return on a different COM number. POSIX by-id links are compared by resolved path. The watcher can enumerate serial nodes without actively probing them. Other factories include `make_tcp_factory`, `make_udp_factory` and `hid::make_hid_factory`.
- Both `cancel ()` and `close ()` end connection attempts and complete pending opens and state waits with `cancelled`. Use close when the transport must also close. Terminal cancellation on a pending open or state wait acts like session cancellation. Use the same strand rules as for direct transport operations.
- Inspect `last_error ()` and `last_error_text ()` after a factory exception. System exceptions preserve their error code. Other factory failures become `invalid_endpoint`. Compare `statistics ()` for the most recent attempt with `session_statistics ()` for attempts, failures and reconnects.
- Present a session to upper layers with `as_byte_stream ()` or `as_message_transport ()`. The adapter's `connection_epoch` separates link generations. Release the session even inside a callback if needed. Destruction closes asynchronously.

Supply `session_options_t::timers` and the watcher's timer source to share time with the tested client. The steady source reads the steady clock. Its public `timing::time_point_t` uses the library's `timer_clock`. Build absolute expirations from the source's own `now ()`. In deterministic tests set `policy.jitter = 0` or supply `options.random`. Synchronous deadlines still need a running executor.

## Mock devices and virtual time

Enable `LUMEX_TRANSPORT_WITH_TESTING` and include the transport umbrella. Choose `testing::make_mock_stream` for byte sequences or `testing::make_mock_datagram` for messages. A mock owns a working client side and a control handle for the test. Destroy it before its context.

| Action | Stream | Datagram |
| --- | --- | --- |
| Deliver a reply | `feed` | `deliver` |
| Inspect output | `written` | `sent` |
| React to outgoing traffic | `on_write` | `on_send` |
| Delay an arrival | `feed_after` | `deliver_after` |
| Bind an arrival to the current link | `feed_after_on_link` | `deliver_after_on_link` |
| Fail the next input | `fail_next_read` | `fail_next_receive` |
| Hold and resume output | `hold_writes`, `release_writes` | `hold_sends`, `release_sends` |

An `on_write` or `on_send` observer runs on the mock strand. Keep it nonthrowing. Capturing an owning handle to the same mock creates a cycle. Clear the observer with an empty callback before releasing the handles. Closing the connection preserves the observer.

Use `set_read_chunk` and `set_write_chunk` to split a stream. `complete_next_read_empty` and `empty_read_after` exercise zero-byte reads. `hold_next_open` simulates an unresponsive open until cancellation. `fail_opens_for` refuses new opens for a specified period. `fail_write_after` and `fail_send_after` select failures by count. A disconnect ends pending operations with `disconnected` after buffered input is consumed. Use `disconnect_after` to schedule it. A scripted delay can survive close and reopen. Use the link-bound methods for traffic that belongs to only one connection.

### Control the clock

Set `mock_options_t::timers` to `testing::virtual_clock::source ()` on the same clock instance as the session, client and simulator. Use `advance (0)` for already due events, `advance` for a fixed interval or `advance_to_next ()` to reach the earliest expiry. Check `next_expiry ()` and `pending ()` before and after shutdown. A virtual timer holds no outstanding work on the context. Its callback runs when the executor processes the posted completion.

```cpp
asio::io_context context;
tr::testing::virtual_clock clock;

ss::session_options_t options;
options.policy.initial_delay = std::chrono::milliseconds (100);
options.policy.jitter = 0.0;
options.timers = clock.source ();  // Use virtual delays.
ss::stream_session link (context.get_executor (), factory, options);
link.start ();

// Attempts follow after 100, 200 and 400 ms of virtual time.
bool const opened = tr::testing::run_until (
    context, clock, [&link] { return link.is_open (); }, std::chrono::seconds (60));
```

`testing::run_until (context, clock, done, budget)` polls handlers and advances from wait to wait until the predicate succeeds or the virtual budget expires. Check its return value. Run it on a single driver with no competing context thread. A self-rearming zero-delay wait can exhaust the guard on passes at one instant. A handler that blocks needs a separate wall-clock watchdog.

Use `source.make_timer (strand)` for a one-shot `timing::timer`. `async_wait_for` accepts a duration and `async_wait_until` a time from that source. Rearming or cancelling ends a pending wait with `cancelled`. Once the completion is posted a later cancel cannot retract it. Destroying the virtual clock cancels its waits. A timer surviving its clock cancels new waits. Destruction of the context drops pending handlers and clears the executor. Do not initiate `cancel_after` on a timer with an expired executor.

### Model a device or a fault

Use `testing::behavior_applier` to apply a `behavior` plan to a mock. Compose stages with `then`. Order matters when changing data before fragmentation. The available behaviors include `perfect`, `echo`, `silent`, `frozen`, `partial_then_frozen`, `slow_trickle`, `fragmented`, `flood`, `repeating`, `garbage`, `corrupted_crc`, `oversized`, `zero_read`, `intermittent`, `disconnecting`, `works_then_disconnects`, `cable_unplugged` and `malicious`. Check `applies_to_datagrams ()` before using a stream-specific behavior. Reset stateful counters between independent runs. Use `expected_outcome (kind, row_shape_t)` to distinguish simulated outcomes from assertion failures. Observe whether a request actually reached its handler before inferring a physical effect from a missing reply.

With both protocol and framing enabled, `testing::device_simulator<P>` uses a protocol table to interpret the mock's outgoing traffic. Pass the control and the virtual clock for a table-defined codec, or supply a codec and, for datagrams, a report ID. Check the table index before use. Ambiguous keys prevent dispatch.

1. Use `set_reply<Row>` for fixed data and `on<Row>` for stateful calculations. The simulator can derive sample fields and handle registry values, acknowledgements, two-phase replies, echoes and separate reply rows. Check the declared field constraints and the device state before accepting an operation.
2. Change state with `set_state`. Test `accepted_in` and state updates from replies. For an `ack_nak` row, use `refuse<Row> ()` to toggle refusal, `set_nak<Row>` to configure a typed negative reply, `refuse_with<Row>` to set and enable it and `reset_nak<Row> ()` to clear it. Pass a typed value even when the negative payload is a Boolean. When a synchronous call fails with `protocol_errc::nak`, compare `result.error ().nak ()` with the configured refusal. Rows without `ack_nak` return a plain `std::error_code`. Calling `nak ()` on it causes MSVC C2039 or a missing-member diagnostic from Clang.
3. Use `start_stream<Row>`, `start_stream_with<Row>` or `start_streams ()` for unsolicited messages. Stop streams before teardown. Schedule explicit actions with `after`. Retain the simulator while timers and replies should remain active.
4. Use `play<Scenario> ()` for ordered `send`, `expect`, `set_reply` and `wait_state` steps from a `LUMEX_PROTOCOL_SCENARIO`. Read `playback ()` for progress, failure, scripted messages and the error code. Check the expected row, state source and supported reply shape when playback rejects a scenario.
5. Inspect `statistics ()` for unknown or malformed requests, handler exceptions, framing errors, unprocessed commands, replies, stream messages and registry writes. Configure `simulator_options_t::answer_unknown` explicitly when exercising unsupported commands. Keep callbacks on the configured strand and drain the context after the last action.
6. To [drop or delay one reply phase](../../examples/transport/faults.md), register `drop_reply<Row>` or `delay_reply<Row>` before dispatch. After the exchange, `rule.verify ()` succeeds for exactly one match. Check for `std::errc::invalid_argument` first if it fails. An invalid registration and an unused rule both have zero matches. For an unused rule, check the connection, request number and phase. The error belongs to `std::generic_category ()` and has the platform's `ENODATA` value where available.

When a second thread configures a running simulator, confirm that the device served the first request. Have the worker signal a promise after a full set of updates. Wait for it with a real-time limit before sending the next request. Stop and join the worker before destroying the simulator. Advancing the virtual clock alone cannot guarantee that the operating system scheduled the worker.

## Frames

With `LUMEX_BUILD_FRAMING`, use `framed::framed_stream<Codec>` or `framed::framed_datagram<Codec>` to read and write payloads as complete frames.

```cpp
namespace fr = lumex::core::framing;

tr::stream::byte_stream stream = tr::net::make_tcp_stream (runner.get_executor (), options);
stream.open (tr::deadline_t (2000));

framed::framed_options_t limits;
limits.queue_bound = 32;  // Number of buffered frames.
framed::framed_stream<fr::slip::slip_codec> link (std::move (stream), fr::slip::slip_codec (), limits);

link.write_frame (payload, tr::deadline_t (500));  // Synchronous, with a deadline.
link.async_read_frame ([] (std::error_code error, framed::frame_t frame) { /* ... */ });
framed::frame_result_t reply = link.read_frame (tr::deadline_t (500));
```

The adapter takes ownership by move. Open the underlying transport through `transport ()`. The first read or `start ()` starts continuous decoding on the strand. Configure `read_chunk_size` for stream reads and `queue_bound` for decoded frames. A full queue discards the oldest frame and increments `dropped_frames`. The log reports one warning per burst. A real outstanding read can keep `io_context::run ()` alive. Close the adapter before joining workers or use a bounded run.

- Codec errors such as `bad_checksum`, `frame_too_large`, `truncated`, `bad_header`, `bad_escape` and `noise` update counters while decoding resynchronizes. A reader keeps waiting for a valid frame. Use deadlines to detect persistent corruption. Transport failures end the decoder and complete pending reads with an error.
- Writes encode on the strand and serialize complete frames. An oversized payload fails with `framing_errc::payload_too_large` before writing. Datagram decoding starts afresh for each message. A truncated frame cannot borrow its tail from the next message. Keep the report ID from `datagram::message_t` and supply it to `write_frame (report_id, payload, deadline)`.
- The completion tokens and synchronous deadlock rules apply here too. Cancellation ends pending requests. Close ends the decoder. On reconnect, queued frames from the old connection no longer belong to the new stream.
- Check `queued_frames ()`, `statistics ()` and `transport_statistics ()` separately. `framed_statistics_t` counts frames, encoded bytes, dropped frames, codec errors by value and timeouts. Reset counters with `reset_statistics ()`.

## Protocol tables and wire formats

Enable both `LUMEX_BUILD_PROTOCOL` and `LUMEX_BUILD_FRAMING`. The table describes requests, replies, constraints and the wire format. A `frame_link` adapts a framed stream or datagram to the dialogue engine. The generated client exposes a method per row, can identify a peer and can use a reconnecting session.

```cpp
namespace pr = lumex::applied::transport::protocol;

tr::stream::io_runner runner (1);
auto lamp = pr::connect<lamp_text> (runner, pr::tcp ("127.0.0.1", 5000));  // Open, frame and identify.
if (!lamp)  // A different transport only changes the endpoint.
  return report (lamp.error ());
auto status = lamp->STATUS ();  // Use the row timeout and retries.
lamp->START (1, [] (std::error_code error, pr::reply_of<lamp_text::START_t> ack) { /* ... */ });
```

To run the same protocol offline, pass the other end of a mock to a simulator and use one virtual clock for the whole exchange.

```cpp
asio::io_context context;
tr::testing::virtual_clock clock;
tr::testing::mock_options_t mock_options;
mock_options.timers = clock.source ();
tr::testing::mock_stream mock = tr::testing::make_mock_stream (context.get_executor (), mock_options);
mock.stream.async_open ([] (std::error_code) {});
context.poll ();

tr::testing::device_simulator<lamp_text> device (mock.control, clock);  // Use the table codec.
device.set_behavior (tr::testing::behavior::intermittent (1, 1000, 1));  // Lose the first response.
pr::client_options_t options = pr::client_options_for<lamp_text> ();
options.dialogue.timers = clock.source ();  // Share the mock clock.
pr::client<lamp_text> client (pr::wire_of_t<lamp_text>::link (pr::endpoint_t (), std::move (mock.stream)), options);
bool finished = false;
client.STATUS ([&finished] (std::error_code, pr::reply_of<lamp_text::STATUS_t>) { finished = true; });
tr::testing::run_until (context, clock, [&finished] { return finished; }, std::chrono::seconds (5));
```

The `lumex/examples/protocol/` directory contains a synthetic stage-light controller. Try `example_protocol_client.cpp` for TCP loopback and futures, `example_protocol_simulator.cpp` for in-memory commands and faults, and `example_protocol_reconnect.cpp` for link loss and discovery. For table design, start with `example_protocol_fields.cpp`, `example_protocol_registry.cpp` and `lumex/core/protocol/README.md`.

### Specify the wire

The `framing_` argument of `LUMEX_PROTOCOL_DEFINE` or `LUMEX_PROTOCOL_EXTEND_FRAMED` selects the wire. Use a codec directly when its default construction is sufficient. Otherwise provide a policy that supplies a factory and, if needed, a HID report number or auxiliary discovery data.

```cpp
struct lamp_wire_t
{
  using codec_type = framing::length::length_prefix_codec;
  static codec_type make_codec ();  // Construct a configured codec.
  static std::uint8_t report_id ();  // Optional HID report ID.
  static std::vector<std::uint8_t> out_of_band (pr::endpoint_t const &);  // Optional discovery bytes.
};
LUMEX_PROTOCOL_DEFINE (lamp_text, lamp_wire_t, lamp_header, LAMP_ROWS);  // Or supply a codec directly.
LUMEX_PROTOCOL_EXTEND_FRAMED (lamp_binary, lamp_text, binary_wire_t, binary_header, NO_ROWS);
```

`LUMEX_PROTOCOL_EXTEND` inherits the base wire. `LUMEX_PROTOCOL_EXTEND_FRAMED` replaces it. `protocol::wire_of_t<P>` resolves `codec_type`, `make_codec ()`, `report_id ()`, link construction and `out_of_band (endpoint)`. A layer can leave the wire unspecified. If `has_wire_t<P>::value` is false, pass a policy explicitly to `connect<P, Wire>` or `async_discover<P, Wire>`.

### Generate a table from JSON or XML

A version 1 device description can generate a C++ header during the consumer build. This works in the source tree and with the installed package. The generated types work with the same `client<P>`, `connect<P>` and discovery APIs as handwritten tables.

```cmake
find_package(LumexLib REQUIRED)  # Alternatively use add_subdirectory (LumexLib).
add_executable(lamp_app main.cpp)
target_link_libraries(lamp_app PRIVATE lumex::transport lumex::protocol)
lumex_protocol_generate(TARGET lamp_app DESCRIPTION lamp.protocol.json)  # Generate lamp.protocol.json.hpp in the build tree.
```

```cpp
#include "lamp.protocol.json.hpp"  // The description selects lamp_json::lamp_binary.
auto lamp = pr::connect<lamp_json::lamp_binary> (runner, pr::tcp ("127.0.0.1", 5000));
auto status = lamp->STATUS ();                     // status->brightness (), status->state ()
```

`lumex_protocol_generate` adds the generation dependency and include directory to the target. Use `OUTPUT` for an explicit path, `SCOPE` to select visibility and `PYTHON` for the interpreter. `CHECK_IN` verifies a committed copy using `--check`. Use the update target when a deliberate description change needs a new committed copy. For the example its name is `lumex_protocol_lamp_app_lamp_protocol_json_update`. Obtain exact names through `GENERATOR_TARGET` and `UPDATE_TARGET`. Give each description a distinct name within its target. If another target also includes the generated header, use `GENERATOR_TARGET generate_lamp` and `add_dependencies(other_target ${generate_lamp})` and provide the appropriate include directory.

The standalone entry point is `Scripts/ProtocolTools/lumex_protocol_gen.py`. Pass the description, `-o lamp.hpp` and optionally `--check` and `--lumex-include` with the directory containing `lumex/`. The installed tools include `lumex-protocol-1.schema.json` and `lumex-protocol-1.xsd` under `share/lumex/tools`.

A rejected description reports the filename, line, column and property path. XML locations refer to the containing element. XML descriptions cannot contain a `DOCTYPE` or entity declarations. Fix these diagnostics before debugging the generated C++.

```
lamp.protocol.json:19:36: error: layouts[1].fields[2].type: unknown type 'u32be' (did you mean 'u32_be'?)
lamp.protocol.json:37:49: error: rows[1].options: unknown member 'retry' (did you mean 'retries'?)
lamp.protocol.json:40:56: error: rows[2].options.accepted_in: 'warm' is no value of enum state
lamp.protocol.xml:32:5: error: dialogue.state_from.field: 'status' is no field of the reply of STATUS
```

| Description key | Meaning |
| --- | --- |
| `lumex_protocol`, `namespace` | Integer version 1 and the output namespace, including nested names |
| `enums[]` | Name, integer type, reflected flag and value map |
| `layouts[]` | Named ordered field lists. Define dependencies before use. |
| Field | Name and scalar type such as `u8`, `u16_be`, `i32_le`, `f32_be`, `char` or `token`. Also supports named layouts, text, hexadecimal, fixed decimals, arrays, scale, unit and enum. |
| `dialogue` | Identification row, state source and enum, timeout and retries, intervals, watchdog, late-reply window, concurrency, keepalive and layer set |
| `rows[]` | Method ID, optional specification name, numeric key or `key_text`, description, request fields, reply and options |
| `reply` | Scalar, layout, field or a reply kind such as `{"ack_nak": [A, N]}` |
| `options` | Idempotence, confirmation, deprecation, retries, timeout, stream, interval, log level, firmware range, models, accepted states, correlation, reply row and stream enablement |
| `identity` | Identification row, refusal condition, model, serial, layer and firmware extraction |
| `layers[]` | Name, earlier base, header, wire and row overrides. Binary, fixed-width and tokenized headers support key extraction. Wire choices include pipeline, length prefix, SLIP, COBS, delimiter and Modbus RTU. |

Keep these bounds when preparing descriptions.

| Value | Accepted range |
| --- | --- |
| Text size or array count | 1 to 65536 |
| ASCII hex width | 1 to 16 |
| Decimal text | At least one integer and one fractional digit, at most 18 combined |
| Scale numerator and denominator | 1 to 10^18 each |
| Maximum frame size | 1 to 1048576 |
| Numeric key offset and width | 0 to 65535 and 1 to 8 bytes |
| Digit key offset, digits and base | 0 to 65535, 1 to 16 digits, base 10 or 16 |
| Delimiter, suffix and start marker | At most 16 bytes each, values 0 to 255. Delimiter and suffix cannot be empty. |
| Nesting and numeric literals | Up to 64 levels and 40 digits |

Use numeric bytes such as `"rx_delimiter": [13, 10]` or `rx_delimiter="13 10"`. A layer inherits unspecified header properties. Values must fit their declared field widths. In XML use elements for objects, attributes for scalars and repeated elements for lists. For example, `accepted_in="off warming"` lists two states. Reserve `cpp` expressions for trusted project definitions. The compiler checks their types, wire contracts and generated static assertions. Exporting a runtime index to Markdown or JSON produces a reference for inspection. Keep the original description for regeneration.

For end-to-end examples compare `lamp.protocol.json` and `lamp.protocol.xml` with `example_protocol_json.cpp` and `example_protocol_xml.cpp`. The source tests cover `scripts.protocol_gen.*`, `cmake.consumer_protocol_generate` and `cmake.install_protocol_generate`.

## Dialogue vocabulary

The header `protocol/dsl/LumexDialogueVocabulary.hpp` adds transport options to a protocol table. Its traits include `row_traits_t`, `protocol_traits_t` and `reply_value_of_t`. The vocabulary alone only needs the protocol module. Running the dialogue also needs framing.

```cpp
namespace dialogue = lumex::applied::transport::protocol::dialogue;

struct pump_header_t
{
  using lumex_vocabulary = dialogue::vocabulary_t;  // Includes registry options.
  static constexpr std::size_t key_width = 1;
  // Refer to rows through P because the header precedes the table.
  template <typename P>
  using dialogue_options = dialogue::options<
      dialogue::keepalive<typename P::CLOCK_t, 1000>, dialogue::watchdog_ms<3000>,
      dialogue::state_from<typename P::STATUS_t, 1>, dialogue::identify_with<typename P::INFO_t> >;
};

#define PUMP_ROWS(X, X_AS)                                                    \
  X (ACK, 0x06, "Accepted", (), (), (), ())                                    \
  X (NAK, 0x15, "Refused", (), (), (u8_), ())                                   \
  X (CHANGE, 0x30, "Parameter changed", (), (), (change_t), ())                \
  X (STOP, 0x02, "Stop", (), (), (ack_nak<ACK_t, NAK_t>), ())                 \
  X (START, 0x01, "Start", (u8_), (channel), (ack_nak<u8_, refusal_t>),      \
     (min_interval (50)))                                                     \
  X (WRITE, 0x08, "Write", (u8_, u16_le_), (parameter, value), (),       \
     (reply_row<CHANGE_t> ()))
LUMEX_PROTOCOL_DEFINE (pump_t, codec_t, pump_header_t, PUMP_ROWS);
```

| Reply kind | How the client interprets it |
| --- | --- |
| `ack_nak<Ack, Nak>` | Return the acknowledgement value or report `nak` and preserve the typed negative reply. |
| `two_phase<Ack, Completion>` | Await completion after the initial acknowledgement and return the completion value. |
| `echo_set<T>` | Compare the echo with the requested value. A mismatch gives `not_confirmed`. |
| `echo_zero_on_error<T>` | Zero in response to a nonzero value means `refused`. Zero can still confirm a write of zero. |
| `state_instead_of_refusal<T>` | A refusal can report the current state in place of the echo. Inspect both values. |

A reply part can describe fields or a layout, or name a separate row when supported. When replacing a referenced row in a derived layer, list the referring row in that layer too. The index resolves rows within the active layer.

| Row option | Purpose |
| --- | --- |
| `correlate` | Match by key, reply key, order or custom predicate. |
| `reply_row<R> ()` | Expect a distinct report row as the answer. Leave the request row's own reply group empty. |
| `min_interval (ms)` | Space successive requests for this row. |
| `edge_event<Field, From, To> ()` | Detect a transition in a stream field. |
| `match_with` | Supply a custom reply matcher. |
| `enables_stream<R> ()` | Mark a safe, argument-free start command for `async_enable_streams`. |

Define protocol options as `dialogue_options` on the header. Use a template on the layer when options refer to its rows. `identify_with<Row>` selects the identity request. `layer_set<L...>` lists possible layer names. `state_from<Row, Field>` supplies the state for `accepted_in`. Use `keepalive<Row, PeriodMs>`, `watchdog_ms<Ms>` and `min_interval_ms<Ms>` for periodic traffic, silence detection and global rate limiting.

The default `max_in_flight` is one. `default_timeout_ms` and `default_retries` supply row defaults. Marking a row idempotent alone adds no retries. `late_reply_window_ms` protects order-based requests after a timeout. Build the layer index to check row references, option combinations and field types. Check diagnostics for missing reply rows, a custom matcher without a function, invalid stream edges, zero concurrency, and inconsistent keepalive and watchdog timings.

Descriptions of received messages distinguish acknowledgements, negative replies, completions and refusals.

```text
RX pump_t.START (Start) ACK value=7
RX pump_t.START (Start) NAK code=5 detail=4660
RX pump_t.PRIME (Prime) COMPLETION value=1000
RX pump_t.SET_LIMIT (Set the limit) REFUSED value=0
```

Use `dialogue::decode_reply_kind<P, Row> (message, context)` for the reply part and `decode_reply_fields<P, Row>` for the fields. Check `unexpected_reply` before reading a decoded value. The runtime index also carries row options in `options.extra`.

## Dialogue engine

`protocol::dialogue_engine` schedules exchanges over a `protocol::frame_link`. Construct the link from a framed stream or framed datagram. Use a generated client for normal typed calls. Use `exchange_t` directly when the application controls the encoded request, matcher and policy.

```cpp
namespace pr = lumex::applied::transport::protocol;
namespace dialogue = pr::dialogue;

framed::framed_stream<fr::slip::slip_codec> framed (std::move (stream), fr::slip::slip_codec ());
pr::dialogue_options_t options;
options.name = "pump";
options.defaults.timeout_ms = 400;
options.defaults.retries = 1;
pr::dialogue_engine engine (pr::frame_link (std::move (framed)), *index::protocol_index<pump_t> (), options);

pr::exchange_t request;  // The generated client builds this request.
layout::encode_message<pump_t, pump_t::START_t> (request.message, std::uint8_t (2));
request.row = engine.index ().find_name ("START");
request.how = dialogue::row_traits_t<pump_t, pump_t::START_t>::how ();
request.reader = dialogue::reply_reader_of<pump_t, pump_t::START_t> ();
engine.async_exchange (request, [] (std::error_code error, pr::reply_frame_t frame) { /* ... */ });
```

### Matching and ordering

For a low-level engine, use `dialogue::options_for<P> ()` to apply table defaults. When constructing options manually, set `options.features = dialogue::features_of<P> ()` to supply the table features.

- `by_key` expects the request row. `by_reply_key` uses the configured reply row. `custom` calls the matcher. `by_order` serializes the exchange with respect to all other requests. Exact keyed matches take priority over custom and ordered matches.
- Supply a compatible `exchange_t::reader` for structured replies. A reader can accept an acknowledgement and continue waiting for completion. An unrelated frame can go to a subscriber or `on_unknown` while the request keeps waiting. Distinguish malformed data, `unexpected_reply`, `nak`, `refused` and `not_confirmed` from a timeout.
- Requests beyond `max_in_flight` wait in order. Exceeding `queue_bound` returns `protocol_errc::queue_full` and increments `queue_refusals`. Row and global minimum intervals defer transmission. Inspect `rate_limited` when queueing increases latency.
- A timeout starts with each write attempt. Zero allows an indefinite wait. The row policy, or `options.defaults`, supplies timeout and retries. An unanswered request or a negative acknowledgement can retry within policy. An unanswered single attempt ends in `timeout`, repeated unanswered attempts in `retries_exhausted`, and a final negative acknowledgement in `nak`. A two-phase acknowledgement starts the completion timeout only once. Duplicate acknowledgements do not extend that wait. `extra_retries` can grant additional attempts. Synchronize state shared between policies running on different strands. Inspect the final error before deciding whether another physical action is safe.
- Late, unmatched keyed replies increment `late_replies`. For ordered exchanges use the late-reply window. `subscribe (row, handler)` receives unsolicited frames. Remove subscriptions with `unsubscribe`. `on_unknown` helps diagnose unrecognized frames. Watch `events`, `unexpected_replies` and `unknown_frames`. Debug logging uses the protocol index to describe TX and RX frames.

### Cancellation and recovery

The engine runs on the link strand, available as `get_strand ()`. Terminal or partial cancellation on an individual exchange ends that exchange in the queue or in flight. Total cancellation applies while queued. Start `cancel_after` on the strand. Engine-wide `cancel ()` completes pending exchanges with `cancelled`. Use `close ()` for final shutdown.

A read failure reports `link_lost` to active requests. Configure `read_restart_ms` and `read_restart_max_ms` for restarting reads. Observe `on_link_state` and `link_is_up ()` to distinguish lost and restored links. The watchdog counts silent periods in `watchdog_expiries` and can ask the link to drop a connection. Bound reconnection attempts for a peer that opens but never answers.

### Streams, state and scenarios

Call `async_enable_streams` for rows marked `enables_stream`. Check both the error and the step reported by the completion. A monitored stream starts with its first frame or a successful enabling reply. Missing periods increment `stream_gaps`. Subscribe to transitions with `on_edge`. A keepalive queues periodic exchanges. Supply arguments when the row requires them.

Use `state_from` or an explicit state update for state-dependent commands. A known rejected state produces `protocol_errc::not_accepted_in_state` and increments `state_refusals`. Clear obsolete state with `clear_state ()`. The engine logs dangerous attempts at info level. The typed client requires explicit confirmation.

`async_run_scenario<Scenario> (engine, token)` executes a `LUMEX_PROTOCOL_SCENARIO`. Each `send` follows row policy and acceptance rules. Check `expect`, `wait_state` and `branch_on_reply` steps for timeouts, mismatched replies and interruption. Matchers, retry policies, subscriptions, state observers and scenario predicates run on the strand. If a callback throws, the engine finishes its current step before the exception leaves the executor's `run ()`. Handle exceptions at that boundary and keep running the executor if more work is expected.

## Generated client

`protocol::client<P>` turns the rows of a layer into methods over the dialogue engine. Supply one argument per request field. End the argument list with a deadline for a bounded synchronous call or a completion token for an asynchronous call.

```cpp
namespace pr = lumex::applied::transport::protocol;

pr::client_options_t options = pr::client_options_for<pump_t> ();  // Take defaults from the table.
options.dialogue.name = "pump";
pr::client<pump_t> client (pr::frame_link (std::move (framed)), options);

pr::call_result_t<pump_t::STATUS_t> status = client.STATUS ();  // Use the row timeout.
status = client.STATUS (tr::deadline_t (500));  // Bound the caller's wait.
client.START (std::uint8_t (2), [] (std::error_code error, std::uint8_t ack) { /* ... */ });
std::future<std::uint8_t> ack = client.START (std::uint8_t (2), asio::use_future);
client.ERASE (pr::confirm, std::uint8_t (7), handler);  // All forms require confirmation.
```

- The synchronous result is `call_result_t<Row>`, an expected reply or `call_error_t<Row>`. Check it before reading the decoded field, layout, other-row report, acknowledgement, completion or echo. A field outside the permitted domain can fail with `invalid_value`. Use another thread to service the executor. Synchronous calls from its own thread return `would_deadlock`.
- Asynchronous calls deliver one completion through the associated executor. An ordinary callback receives an error code and the reply. For `ack_nak`, a callback can also accept the typed negative payload. On a synchronous `protocol_errc::nak`, inspect the error's `nak ()`. Code using only a plain `std::error_code` loses the typed detail.
- Timeouts and retries on a row override layer defaults. A caller deadline can limit the entire wait. Use `extra_retries` only when repeating the command is appropriate.
- A dangerous row requires `confirm`. Use `X_AS` to separate a specification name from the generated C++ method identifier. For example, `X_AS (SHUT, "close", ...)` keeps `client.close ()` available for shutdown. Avoid reserved names, duplicate keys and implementation prefixes.
- Subscribe with `client.on<Row> (handler)`. Check `on_unknown` for unsupported messages and unsubscribe when done. Inspect `client.engine ()` for lower-level events and statistics.
- A client is movable and noncopyable. Move assignment closes the receiving client's previous dialogue. A default or moved-from client has no engine. Calls on rows complete with `cancelled`, identification is unsupported, statistics are zero and closing is harmless. Use `engine ()` and `get_strand ()` only while the client owns a dialogue.

### Connect from an endpoint

`protocol::connect<P>` takes an executor or runner, an endpoint and options. It opens the transport, constructs the frame link and identifies the peer when configured. Inspect the returned `expected<client<P>, std::error_code>` before use.

```cpp
auto lamp = pr::connect<lamp_text> (runner, pr::tcp ("192.0.2.10", 5000));
auto serial_lamp = pr::connect<lamp_text> (runner, pr::serial ("/dev/ttyUSB0", settings));
auto usb = pr::connect<lamp_text> (runner, pr::serial_usb ("16E0", "0001", "SN1"));

pr::connect_options_t options = pr::connect_options_for<lamp_text> ();
options.reconnect = true;  // The client owns the session.
auto steady = pr::connect<lamp_text> (runner, pr::tcp (host, port), options);

pr::async_connect<lamp_text> (executor, pr::tcp (host, port), options,
                              [] (std::error_code error, pr::client<lamp_text> lamp) { /* ... */ });
```

Choose `tcp`, `udp`, `serial`, `serial_usb`, `hid` where supported, or a `stream_factory` or `message_factory` endpoint. Use the USB selector when the OS port name can change. Start from `connect_options_for<P> ()`. The first `open_deadline` defaults to 3000 ms. Zero removes that limit. Identification defaults to enabled when the table supplies an identity reader. Reconnection defaults to disabled. Set `session`, `framing`, `out_of_band_pause` and `client.dialogue.timers` as needed.

Use `async_connect` from an executor thread. A synchronous connect there can return `would_deadlock`. The asynchronous completion carries an error code and a movable client. For a custom wire, pass a type to `connect<P, Wire>` or `async_connect<P, Wire>` that can construct the link for the selected transport. An unsupported combination fails with `not_supported`. Inspect `transport.connect` diagnostics if open succeeds but framing or identification fails.

### Layers and identification

Define an identification row with `identify_with` and the accepted layers with `layer_set`. Supply an `identity_of_t<P>` specialization or a reader alongside the row.

```cpp
struct mixer_v1; struct mixer_v2;  // The table follows the header.
struct mixer_header
{
  using lumex_vocabulary = dialogue::vocabulary_t;
  template <typename P>
  using dialogue_options = dialogue::options<dialogue::identify_with<typename P::INFO_t>,
                                             dialogue::layer_set<mixer_v1, mixer_v2>>;
};

template <> struct pr::identity_of_t<mixer>
{
  static std::error_code
  read (pr::reply_of<mixer::INFO_t> const &reply, pr::identity_t &identity)
  {
    identity.firmware = field::get<1> (reply);
    identity.layer = field::get<2> (reply) == 2 ? "mixer_v2" : "mixer_v1";  // Match the layer's protocol_name().
    identity.values.push_back ({ "form", field::get<3> (reply) });  // For union_by_context_.
    return std::error_code ();
  }
};

pr::identity_result_t who = client.identify ();  // Or async_identify (token).
client.as<mixer_v2> ().ONLY_V2 (std::uint8_t (1), token);  // A method from the second layer.
```

A reader templated on the reply type can be declared before the table.

```cpp
struct mixer_identity_t
{
  template <typename Reply>
  static std::error_code read (Reply const &info, pr::identity_t &identity);  // Same contract as identity_of_t<mixer>::read.
};
// In the header use dialogue::identify_with<typename P::INFO_t, mixer_identity_t>.
```

`identify ()` updates model, firmware, layer and named values in the session. An inherited layer keeps its parent's reader unless it supplies its own options. Inspect the selected layer and use `client.template as<L> ()` for its methods. A row missing from the active layer, replaced by another row, or unavailable for the known model or firmware gives `not_supported`. The same applies to a layer view whose identity check has yet to succeed.

`session ()` returns a copy. Use `set_session` for additional application knowledge. Layer selection changes the active index and dialogue features. The frame link retains its codec. If the wire changes, construct a client over a compatible link.

### Reconnection

Let the client own the reconnecting session by enabling the connection option.

```cpp
pr::connect_options_t options = pr::connect_options_for<mixer> ();
options.reconnect = true;  // The client owns the session.
auto client = pr::connect<mixer> (runner, pr::serial_usb ("16E0", "0001"), options);
client->on_reconnect ([] (std::error_code const &error, pr::identity_t const &who) { /* ... */ });
```

For a custom link, declare the session before the client so it outlives the borrowed view.

```cpp
ss::stream_session link (runner.get_executor (), ss::make_serial_factory (selector), options);
link.open (tr::deadline_t (5000));
pr::client<mixer> client (pr::frame_link (tr::framed::framed_stream<slip_codec> (
    link.as_byte_stream (), slip_codec ())));
client.on_reconnect ([] (std::error_code const &error, pr::identity_t const &who) { /* ... */ });
client.identify ();
```

1. Link loss clears the checked identity, model, firmware and layer. Named session values survive. New requests during recovery receive `link_lost`.
2. In-flight idempotent requests can return to the queue and restart their attempt count. A dangerous request never repeats automatically, even if marked idempotent. Other active requests and scenarios finish with `link_lost`. Queued requests can wait for recovery.
3. `dialogue_options_t::reconnect_wait_ms` bounds that wait from the first loss for each exchange. The default is 30000 ms and zero ends the wait immediately. Further disconnects cannot renew this budget. Closing the session or exhausting its retry policy ends pending recovery.
4. On a new connection, identify the device before restoring enabled streams and advancing the queue. The same model, firmware, serial and layer permit waiting traffic to resume. A different device replaces the identity, ends old waiting calls with `link_lost` and starts without the previous streams. Check the identity even when `on_reconnect` reports success. Explicitly disable unwanted restored streams in that callback.
5. An identification timeout or exhausted retries can trigger another attempt. Reject an incompatible connection using the session policy. Without a usable argument-free identity request and reader, the client assumes the same peer and cannot verify its identity. In that case `identity ()` is unsupported and the callback receives an empty identity.

The initial open does not count as a reconnect. Compare `session_statistics ()` with the dialogue counters. A custom `frame_link_impl` can provide `reconnects ()`, `watch_connection ()`, `drop_connection ()` and `reject_connection ()`. Review the checks and hooks in `reconnect_steps_t` before overriding the default sequence.

## Device discovery

Use `protocol::async_discover<P, Wire>` with an explicit list of known candidate endpoints and a table that can identify the device. Set `discovery_options_t::parallel` and `per_candidate` to bound concurrency and time. Inject a virtual timer source for offline checks.

```cpp
std::vector<pr::endpoint_t> candidates;
candidates.push_back (pr::serial ("/dev/ttyUSB0"));
candidates.push_back (pr::tcp ("10.0.0.5", 5000));
pr::async_discover<mixer> (  // Use the table wire.
    runner.get_executor (), candidates, pr::discovery_options_t (),
    [] (std::error_code error, std::vector<pr::discovery_result_t> results) { /* ... */ });

struct my_wire_t  // Override it for another wire.
{
  static pr::frame_link
  link (pr::endpoint_t const &, tr::stream::byte_stream opened)
  {
    return pr::frame_link (tr::framed::framed_stream<slip_codec> (std::move (opened), slip_codec ()));
  }
};
pr::async_discover<mixer, my_wire_t> (runner.get_executor (), candidates, pr::discovery_options_t (), handler);
```

Results follow input order. Each candidate has an identity on success or a reason. `discovery_errc::open_timeout` means open exceeded its budget, `busy` includes a busy port, `no_response` covers silence or a lost link, and `wrong_device` preserves information about the peer that replied. Other factory and wire failures retain their codes. An overall successful completion means the probes finished. Inspect each individual result. Cancellation completes through the associated executor. The second part of `example_protocol_reconnect.cpp` demonstrates loopback candidates and failures.

## Serial, TCP and UDP

| Transport | Behavior to check |
| --- | --- |
| Serial | Bound open with `open_deadline`. Windows uses a worker and `CancelSynchronousIo`. POSIX opens with `O_NONBLOCK`. Check `serial_settings_t` against platform support when a setting returns `std::errc::not_supported`. |
| TCP | Opening includes resolution and connection. Configure `no_delay` (on by default) and `keep_alive`. Handle cancellation during open as well as during traffic. |
| UDP | The socket talks to one peer. One send or receive corresponds to one datagram. A payload beyond `max_datagram_size` is truncated with a warning. A nonzero outgoing report ID gives `std::errc::invalid_argument`. |

## USB HID

With `LUMEX_TRANSPORT_WITH_HID` use `hid::make_hid_device` to obtain a message transport. Confirm the intended device, collection and report layout before any physical write. The IDs below are illustrative.

```cpp
namespace hid = tr::hid;

hid::hid_runtime runtime;  // Declare in main to join HID workers before exit.
hid::hid_options_t options;
options.vendor_id = 0x1234;  // Or use options.path from enumerate_hid_devices.
options.product_id = 0x5678;
hid::hid_device device = hid::make_hid_device (runner.get_executor (), options);
device.open (tr::deadline_t (2000));

tr::datagram::message_t request;
request.report_id = 1;  // Use zero for unnumbered reports.
request.payload = { 0x01, 0x02 };  // The adapter pads to the declared size.
device.send (request, tr::deadline_t (500));
tr::datagram::message_result_t reply = device.receive (tr::deadline_t (500));
```

### Pick a collection and check the reports

Filter `hid::enumerate_hid_devices` by VID, PID, serial or path. Pass a chosen path in `hid_options_t::path`. An absent matching device can yield `std::errc::no_such_device`. Open reads the report descriptor. Inspect `hid::opened_report_layout (device)` or use `hid::analyze_report_descriptor` offline. A malformed descriptor or inconsistent Report ID declarations can yield `bad_report_descriptor`.

Supply a report number separately in `message_t::report_id`. Use zero for an unnumbered device. A missing declared ID yields `unknown_report_id`. The outgoing payload is zero-padded to the output report length. An oversized payload returns `report_too_large` without sending. Incoming payloads omit the ID. Statistics count useful bytes without report IDs or output padding.

A reconnecting `message_session` can use `hid::make_hid_factory` with a `hid_selector_t`. The opening worker resolves the current path. Choose a usage page for a composite device. The watcher can report presence to the session.

```cpp
hid::hid_selector_t selector;
selector.vendor_id = 0x1234;  // Illustrative IDs.
selector.product_id = 0x5678;
selector.usage_page = 0xFF00;  // Pick a collection on a composite device.

ss::message_session link (runner.get_executor (), hid::make_hid_factory (selector), options);
ss::device_watcher watcher (runner.get_executor ());  // Poll once a second.
watcher.watch_presence (selector, link.presence_sink ());
watcher.watch (selector, [] (ss::hid_device_event_t const &event) { /* arrived / removed */ });
```

### I/O workers and teardown

A read worker per open device calls `hid_read_timeout` in `read_slice` intervals (100 ms by default) and posts reports to the strand. Set `max_queued_reports` to bound the queue. The worker checks for stop around each slice and discards a late report. Failed reads leave receives disconnected until close and reopen.

Cancel and close are safe from other threads. A queued write can be cancelled. A write already inside hidapi must return its actual result. Reporting a timeout at that point could cause an accidental duplicate write. A synchronous HID send or framed write may exceed the caller's deadline. Windows uses `write_timeout_ms` (1000 ms by default), libusb uses a transfer timeout, hidraw depends on the kernel driver, and macOS has no library timeout for `IOHIDDeviceSetReport`. A blocked driver can delay shutdown indefinitely.

Keep the runner alive through device teardown. Place `hid_runtime` in the application's main scope. Close devices, inspect `stats ().open_devices` and allow worker threads to finish. Check `hid_runtime::shutdown (deadline)` for an incomplete shutdown. The library avoids a process-wide `hid_exit` because other modules can use hidapi.

The [adapter tests](../../examples/transport/adapters.md) use virtual endpoints. Validate both numbered and unnumbered reports separately on approved hardware.

### Choosing the Linux HID backend

When configuring LumexLib directly with CMake, the default backend is `hidraw`. Select libusb with `-DLUMEX_HIDAPI_BACKEND=libusb`. CMake disables HID by default if pkg-config cannot find the selected library. Pass `-DLUMEX_TRANSPORT_WITH_HID=ON` to require it and fail configuration if the dependency is missing.

The Conan 2 recipe uses a separate package ID for each Linux `hid_backend` value. Run one of these commands from the LumexLib source root with a Linux profile.

| Command | Requirements and result |
| --- | --- |
| `conan create .` | The default `hidraw` backend requires pkg-config and libudev development files (`libudev-dev` on Debian and Ubuntu). |
| `conan create . -o '&:hid_backend=libusb'` | The libusb backend requires pkg-config and libusb-1.0 development files (`libusb-1.0-0-dev` on Debian and Ubuntu). |
| `conan create . -o '&:hid_backend=off'` | Build without HID. The package omits the HID headers, hidapi library and `lumex::3rdparty_hidapi` target. |

If configuration fails, check that `pkg-config --exists libudev` or `pkg-config --exists libusb-1.0` succeeds for the target platform. Install the corresponding development files or choose `off`. Request the same option when installing the application dependencies, for example `conan install . -o 'lumex-core/*:hid_backend=off'`.

Link `lumex::transport` and guard HID calls with `#if defined(LUMEX_TRANSPORT_WITH_HID)`. Both enabled backends export `LUMEX_TRANSPORT_WITH_HID=1`. With `off` the macro is absent. The Conan test package checks this in a consumer build. On native Linux it also calls `hid_version()` for enabled backends without enumerating devices.

## Examples

The installed source examples live under `share/examples/transport` when `LUMEX_INSTALL_EXAMPLES=ON`. Configure that directory with `cmake -S <prefix>/share/examples/transport -B build -DLumexLib_DIR=<prefix>/lib/cmake/LumexLib` and run `cmake --build build`. Check enabled library features before selecting an example. In the source tree see `lumex/examples/transport/`, `examples.transport.*` and `examples.protocol.*`.

| Source | What to check |
| --- | --- |
| `example_transport_sync.cpp` | TCP echo and optional serial I/O with deadlines |
| `example_transport_async.cpp` | Chained callbacks and closing a read from another thread |
| `example_transport_framed.cpp` | SLIP and delimiter frames over TCP |
| `example_transport_hid.cpp` | Local HID enumeration and explicitly selected interfaces |
| `example_transport_session.cpp` | Session states, retry policy, exhausted attempts, restart and statistics |
| `example_transport_hotplug.cpp` | Serial selectors, adapter identity and simulated presence events |
| `example_transport_datagram.cpp` | UDP boundaries, truncation and framed messages |
| `example_transport_statistics.cpp` | Per-transport and per-frame counters with mocks |
| `example_transport_cancellation.cpp` | Slot cancellation, deferred operations, guards and deadlock detection |
| `example_transport_coroutines.cpp` | C++20 awaitables, grouped operations and timers when `ASIO_HAS_CO_AWAIT` is available |
| `example_transport_log.cpp` | Component filters, dumps, sinks and the optional logger watcher |
| `example_transport_errors.cpp` | Transport codes, system errors and permission diagnostics |
| `example_transport_workflow.cpp` | An application client over a reconnecting, line-oriented TCP session |

## Fuzz tests

With Clang, `LUMEX_BUILD_TESTS=ON` and `LUMEX_BUILD_FUZZERS=ON`, the source directory `lumex/tests/fuzz/transport` supplies short CTest checks under the `fuzz` label. `fuzz.transport.hid_descriptor` checks that a synthetic report descriptor yields a consistent layout or an error. `fuzz.transport.dialogue_receive` needs protocol and framing and checks dialogue events, reply counts and retries on a simulated link. Neither requires physical devices.

## Regression matrix

Use `LumexTransportMatrixCxx11Tests` with protocol and framing enabled for the device-table matrix. The `matrix` CTest label exercises the client, engine, session and codec together. For one cell, run `cmake -E chdir build ctest -V --no-tests=error -R '^transport[.]matrix[.]device_j[.]a[.]stream[.]garbage[.]'`.

A cell chooses supported requests from the table, checks state restrictions and applies a device behavior under virtual time. The expected outcome depends on the selected row and behavior. Inspect byte and frame counters, drops, late replies and queue bounds alongside the application result. Known differences recorded as `known_gap_t` in `LumexTransportMatrixSupport.cpp` are explicit expectations. A changed result needs review even if the symptom disappeared. A table without the necessary enabling row, stream, watchdog or dialogue type cannot cover that scenario.

For a ThreadSanitizer build, run `cmake -E chdir build ctest --output-on-failure --no-tests=error -R "^transport[.]matrix[.]threads[.]"`. The stream and datagram cases use a four-thread `io_runner`.

To check a repeated reply and concurrent configuration without hardware, use a Release test build with the simulator, protocol, framing and C++20 suites enabled. Run these commands from the source checkout.

```powershell
cmake --build build --config Release --parallel --target LumexTransportMatrixCxx11Tests LumexTransportTestingSimulatorCxx11Tests LumexTransportTestingSimulatorCxx20Tests
cmake -E chdir build ctest -C Release --output-on-failure --no-tests=error -R '^transport[.]matrix[.](threads[.]device_j[.]a[.]stream[.]repeating|LumexTransportMatrix[.]ThreadedDriver_(DrainsRepliesBeforeTimeout|StopsBetweenFractionalExpiries|SaturatesAtClockMaximum))[.]cxx11$'
cmake -E chdir build ctest -C Release --output-on-failure --no-tests=error -R '^transport[.]testing[.]simulator[.]LumexDeviceSimulatorLifetime[.]Simulator_(Nak)?ConfiguredFromAnotherThreadWhileServing[.]cxx(11|20)$'
```

Expect four matrix checks and four simulator checks to pass. The threaded driver waits for all four polls to finish and repeats until a whole pass handles nothing. A delayed handler can then post its reply before the virtual timeout. The repeated reply should complete the query once and count the duplicate as dropped. If the query needs a retry, compare `clock.now ()` with the request deadline and inspect the changes in `retries`, `timeouts`, `reconnects`, `late_replies` and `unexpected_replies`. The five-second limit on the cell measures elapsed real time, including shutdown.

For timers due after 500 and 1250 microseconds, a 1 ms budget leaves the second timer pending. The virtual clock stops exactly at the deadline, even if the last step takes less than a millisecond. A budget that would overflow stops at `timing::time_point_t::max ()`. At that time, check `clock.pending ()` to distinguish a due timer from an empty queue. Both give the same `clock.next_expiry ()`.

The simulator tests change settings on another thread in batches of up to ten rounds. Each batch starts after a request has been served. The threads meet after the first round, then further changes can race with incoming requests. Each rendezvous has a five-second timeout. If the configuration test stalls, check for a stream of timer cancellations that keeps `poll ()` busy. In the refusal test, expect 900 complete replies, including 299 MOVE refusals. Only the first MOVE precedes `refuse_with`. Calling `reset_nak` restores the default refusal payload and leaves the refusal in effect.

Run the [Quick and Stress matrix](../../examples/transport/matrix.md) for the smaller two-device checks on streams and datagrams. Use the separate endurance run for long-lived resource measurements.

## From a device exchange to an offline regression

Use `LUMEX_TRANSPORT_WITH_TESTING=ON` for the recipes below. Build your consumer against matching headers and libraries. The optional simulator and operation examples also need protocol and framing. Include the indicated testing header explicitly when using the standalone helpers.

To run a recipe that refers to `lumex/tests`, use the matching LumexLib source tree and enable `LUMEX_BUILD_TESTS`. The HTML manual gives paths to test fixtures relative to the source root. The installed package omits those fixtures.

| Starting point | Next step | Expected evidence |
| --- | --- | --- |
| One device | [Attach a capture](../../examples/transport/capture.md) or [record selected events](../../examples/transport/record.md) | Link boundaries, event order, transfer counts and any drops |
| One saved exchange | [Inspect before replay](../../examples/transport/replay.md), [choose replay timing](../../examples/transport/timing.md), [diagnose mismatches](../../examples/transport/diagnostics.md) | The first incompatible operation, or a verified complete replay |
| Missing acknowledgement or completion | [Inject a fault by phase](../../examples/transport/faults.md), check the [deadline](../../examples/transport/deadline.md) and [reconnect](../../examples/transport/reconnect.md) | A bounded wait and a known number of device actions |
| A repeatable failure | [Reduce by connection](../../examples/transport/reduction.md) or [coordinate two devices](../../examples/transport/paired-replay.md) | Required links and a common time origin |
| A protocol table | [Check row coverage](../../examples/transport/coverage.md) and [model one operation](../../examples/transport/operation.md) | Named untested rows, phases and action counts |
| Two device revisions | [Define independent profiles](../../examples/transport/profiles.md) and [compare observations](../../examples/transport/revision-comparison.md) | First unapproved difference or an inconclusive result if evidence is incomplete |

Captures omit payloads by default. Strict replay needs every transferred byte. When retention is prohibited, construct a separately specified synthetic exchange. Avoid substituting invented bytes in a real capture.

If `exchange_replay` rejects a trace with `unknown bytes=4: invalid metadata`, check the operation code at the reported event number (starting at one). Here `unknown` refers to the operation. The recorded byte count is four. For a valid trace, `describe_exchange` reports the actual operation and mismatch status separately. For example, `actual=read(unknown)` identifies a read with an unrecognized status. Check the supplied result against `replay.result ()` for the same trace.

With transport testing and tests enabled, verify both diagnostics offline. Expect two passing tests.

```sh
cmake --build build --config Release --parallel --target LumexTransportTestingCxx11Tests
cmake -E chdir build ctest -C Release --output-on-failure --no-tests=error -R '^transport[.]testing[.](LumexExchangeDiagnostics[.]UnknownValuesPreserveTheOtherField|LumexReplayInspection[.]UnknownOperationIdentifiesTheRejectedEvent)[.]cxx11$'
```

For the [three-byte capture](../../examples/transport/capture.md), expect one write between open and close even when the mock accepts only a byte at a time. Inspect the write after the synchronous call returns or the asynchronous completion runs. Close is posted separately. Let the context process it before detaching the capture. If an event is missing, check the attachment lifetime and the drop count.

### Validate a revision and exercise the model

Start with the [operation model and dispatch recipe](../../examples/transport/operations.md). The synthetic Sensor table uses VERSION, READ and START. Keep its length-prefixed frames separate from the SLIP sensor in the first example.

1. Include `testing/simulator/LumexOperationModel.hpp`. Resolve `operation_rule_t` entries with `validate_operations` against the table index and revision. Specify ordered phases, inclusive time bounds in microseconds, permitted refusals, cancellation and duplicate handling. Reject bad rows or inconsistent timing before delivering any messages. Inspect `operation_model_t::gaps` for uncovered commands.
2. Use `testing/simulator/LumexOperationDispatch.hpp` to create an `operation_dispatch` per device. Supply the logical request ID, time, row and encoder to `submit`. Deliver due replies with `advance_to`. Check `actions ()` and `pending ()` when repeating a request, cancelling it or reconnecting. A stale completion must never cross to another link.
3. Use `testing/simulator/LumexOperationCases.hpp` to generate `operation_cases` and execute them with `run_operations`. Keep missing and failed cases distinct. Compare independent wire bytes and action counts to detect errors shared by a generated client and its simulator.

### Analyze a capture and preserve a failure

Use [offline analysis](../../examples/transport/analysis.md) with `testing/simulator/LumexOperationAnalysis.hpp`. Give `analyze_operations` a v1 trace or buffer, the validated model and a decoder for the corresponding wire. Check `issue`, `first_event`, `ambiguous` and `incomplete` before drawing conclusions. Event numbers start at one. A split frame spans several events, and several frames can share an event. Latency starts at the latest attempt. Ambiguity or missing bytes can leave the cause unknown.

If strict replay reproduces a client mismatch, follow the [regression export recipe](../../examples/transport/regression-export.md) using `testing/LumexRegressionExport.hpp`. Preserve prerequisite connections and original event numbers. Check the generated C++11 fixture against both the affected and corrected clients. Retain only approved data. The exporter returns source text to the caller.

### Check endurance, shutdown and revision comparisons

Use these focused checks in a source tree with the required features and tests enabled. For a multi-configuration generator choose a configuration during both build and test.

```sh
cmake --build build --parallel 1 --target LumexTransportFramedCxx11Tests LumexTransportTestingCxx11Tests LumexTransportTestingSimulatorCxx11Tests
cmake -E chdir build ctest -V --no-tests=error -R '[.](LumexEndurance[.]Smoke|LumexFramedConcurrentShutdown[.](Stream|Datagram))[.]cxx11$'
cmake -E chdir build ctest --output-on-failure --no-tests=error -R '[.](OperationModel|OperationDispatch|OperationCases|LumexOperationAnalysis|LumexOperationExport|RegressionExport|OfflineBench)[.].*[.]cxx11$'
```

- [Endurance](../../examples/transport/endurance.md) uses a mock byte stream. Check increasing poll counts, latency percentiles, CPU time, memory after warm-up, handle counts and zero pending timers. The long run is opt-in. Record the seed and cycle on budget exhaustion or stalled progress.
- [Concurrent shutdown](../../examples/transport/concurrent-shutdown.md) exercises two executor threads. Check both media, exactly one terminal callback per request, isolation of the peer and an empty timer queue. Preserve the seed and observed order on failure.
- [Offline bench preparation](../../examples/transport/bench.md) rehearses explicit selection, read-only identification and status queries, disconnect and cleanup. Separate synthetic comparisons check two firmware profiles. An incompatible observation window or missing data cannot establish agreement. A passing synthetic test provides no measurements from a physical device.
