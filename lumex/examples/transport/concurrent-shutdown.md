# Check concurrent completion and shutdown

Use the [two-worker tests](../../tests/applied/transport/framed/LumexFramedConcurrentShutdown.cxx11.tests.cpp) when changing cancellation, [capture](capture.md), or reconnect handling. They complement the [sequential matrix](matrix.md). They use synthetic byte streams and datagrams on one `asio::io_context`, with a shared virtual clock. They need no device, driver or network service.

## Run both cases

From the source root with `CMakeRoutines` present, run these commands on Linux or in a Visual Studio Developer PowerShell with Ninja on the path. Use a fresh build directory.

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DLUMEX_BUILD_TESTS=ON -DLUMEX_BUILD_TRANSPORT=ON -DLUMEX_TRANSPORT_WITH_TESTING=ON -DLUMEX_BUILD_FRAMING=ON
cmake --build build --parallel 1 --target LumexTransportFramedCxx11Tests
cmake -E chdir build ctest -j 1 -V --no-tests=error -R '^transport[.]framed[.]LumexFramedConcurrentShutdown[.](Stream|Datagram)[.]cxx11$'
```

CTest should find two cases, `Stream` and `Datagram`. Each runs all four orderings below for each of the seeds 17, 3907 and 5821. The seed sets the delay of a stale reply and the expected byte after reconnect. Independent callbacks may run in a different order on another run. Keep the complete output with the compiler and OS.

## Interpret an event line

```text
seed=17 close=0 completed=0 order= open.L(0) open.R(0) first.R(0) detach cancel first.L(2) queued.L(2) reopen.L(0) expire second.R(0) fresh.L(0)
```

The values in parentheses are error codes. Here both left reads finished with `transport_errc::cancelled` (2). The first right handler held the gate while another worker detached the left capture and issued cancellation. The second gate let the old left timer expire during the new open handler. The fresh read received only data from the new connection.

| Switch | 0 | 1 |
|---|---|---|
| `close` | Cancel, verify the link stays open, then close | Close directly |
| `completed` | Keep both left reads pending at shutdown | Hold the first successful left callback at shutdown |

Every operation must finish exactly once. The left capture ends at detach. The right device must receive both of its own replies and keep recording. After shutdown no virtual timer or ready handler may remain. A gate timeout means the two handlers did not reach the expected rendezvous within five seconds. Inspect the last recorded action and check that two workers can run. The timeout bounds a failed rendezvous and does not define the transport deadline.

On Linux with a supported compiler and runtime, repeat in a separate Debug build with `-DLUMEX_USE_TSAN=ON`. Keep the sanitizer result separate from the native Windows run. A runtime that cannot initialize ThreadSanitizer leaves race detection unverified.
