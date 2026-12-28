# Capture one device automatically

Build with `LUMEX_TRANSPORT_WITH_TESTING=ON` and link `lumex::transport`. Attach `testing::exchange_capture` to a byte stream or message transport before opening it. The capture follows the device if you move it. Existing log sinks, filters and mock observers keep working.

This C++11 example sends three synthetic bytes in separate chunks. The trace contains one open, one write and one close.

```cpp
#include <cstdint>
#include <system_error>
#include <vector>

#include "lumex/applied/transport/testing/LumexExchangeCapture.hpp"
#include "lumex/applied/transport/testing/LumexMockStream.hpp"

namespace tr = lumex::applied::transport;

tr::testing::exchange_trace_t
capture_request ()
{
  asio::io_context context;
  auto mock = tr::testing::make_mock_stream (context.get_executor ());
  mock.control.set_write_chunk (1);
  tr::testing::exchange_options_t options;
  options.copy_payload = true;
  tr::testing::exchange_capture capture (mock.stream, options);
  std::vector<std::uint8_t> const data = { 4, 5, 6 };
  mock.stream.async_open ([&] (std::error_code error)
    {
      if (error)
        return;
      mock.stream.async_write_all (tr::const_bytes_t (data),
        [&] (std::error_code, std::size_t) { mock.stream.close (); });
    });
  context.run ();
  capture.detach ();
  return capture.snapshot ();
}
```

## What the trace contains

- Each open attempt starts a new link number, including failed attempts. A transfer keeps the number it had when submitted. An attachment made after open cannot reconstruct that open. For devices that reconnect internally, attach to the underlying transport to see each explicit open.
- Stream operations record the transferred prefix, including on error. A count below the requested size sets `partial`. A composed `write_all` records its total once. A message records its report ID separately, including zero. A failed send retains the ID with zero transferred bytes.
- An async completion is recorded before its handler runs. A synchronous call records its final result, including `timeout` after deadline cancellation. A call rejected with `would_deadlock` never starts I/O and produces no event. Cancellation appears as the outcome of each affected operation.
- Close is posted. The trace records a close when the strand closes an open device. Repeated closes on a closed device add nothing. A cancelled handler can run after close. This order and a missing open are useful for diagnostics but prevent exact [replay](replay.md). For replay, finish or cancel pending work and drain its handlers before closing, then drain the posted close before taking the snapshot.

## Control retention

The default stores metadata only. Set `enabled = false` to leave the device unattached. Only one enabled capture can observe a device at a time. A second throws `std::logic_error`. Detaching or destroying the capture stops recording even for pending operations. Later attachments ignore those completions. Snapshots remain available after detach.

The [recorder limits, masks and v1 format](record.md) apply. With payload capture enabled, outgoing messages need temporary storage until the send completes or its handler is destroyed. Only unmasked bytes are copied. Pending sends share a separate staging budget equal to `max_payload_bytes`. If a successful send could not be staged, the retained prefix ends. Always check `dropped` before replay.
