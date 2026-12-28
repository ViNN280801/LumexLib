# Record a transport exchange

Build with `LUMEX_TRANSPORT_WITH_TESTING=ON`, link `lumex::transport` and include `lumex/applied/transport/testing/LumexExchangeRecorder.hpp` directly. C++11 is sufficient.

Create one recorder per device. Call `record` from the code that sees each completion. The transport log has a single sink, its byte view expires when the sink returns, and filters can remove records. The recorder leaves that sink and the mock observers alone. An application without a recorder makes no recording calls.

## A short write

This example captures two bytes accepted before a timeout. Its offsets are in microseconds. To capture a live `async_write_all` completion, use the byte count and error supplied to the handler in place of the two sample values.

```cpp
#include <cstddef>
#include <cstdint>
#include <vector>

#include "lumex/applied/transport/error/LumexTransportErrc.hpp"
#include "lumex/applied/transport/testing/LumexExchangeRecorder.hpp"

bool capture (std::vector<std::uint8_t> &output)
{
  namespace tr = lumex::applied::transport;
  namespace tx = tr::testing;
  tx::exchange_options_t options;
  options.copy_payload = true;
  tx::exchange_recorder recorder (tx::exchange_medium::stream, options);

  std::uint64_t const link = 1;
  std::vector<std::uint8_t> request = { 1, 2, 3, 4 };
  std::size_t const n = 2;
  auto const status = tr::error::transport_errc::timeout;
  if (!recorder.record (0, link, tx::exchange_kind::open)
      || !recorder.record (10, link, tx::exchange_kind::write,
                           tx::exchange_bytes_t (request).first (n), status,
                           n < request.size ())
      || !recorder.record (11, link, tx::exchange_kind::close))
    return false;
  return tx::encode_exchange (recorder.snapshot (), output);
}
```

- Use a common monotonic origin, such as the start of a test on a virtual clock. A sequence number breaks ties in lock acquisition order. Serialize sampling and recording on the same strand if several handlers can race.
- Count open attempts starting at one, including failed attempts. Capture the generation when submitting an operation. A late completion still carries the generation of that request. Record a close after closing and draining the link.
- A read is incoming. A write is outgoing. Pass only the transferred prefix, including on failure. Set `partial` when the operation ended short. A timeout or cancellation with no progress has an empty prefix and its original error code.
- For `exchange_medium::datagram`, record one event per message. Pass the payload without the report ID and supply its ID as the last argument. Use `-1` for absent and `0` for an explicit zero. An empty message with copied payload retains the `copied` tag.
- Keep the recorder and buffers alive through the handler. It is safe to reuse the buffer as soon as `record` returns. A snapshot owns a separate copy.

## Control what survives

By default the recorder retains metadata, including lengths and errors. To disable it entirely set `options.enabled = false` before construction. Disabled calls return false, take no lock and leave the trace empty.

Enable `copy_payload` only for data that may be retained. For example, `options.masks = { { 1, 2 } };` zeros offsets 1 and 2 of **each transfer** in both directions. Only unmasked bytes are copied. Ranges can overlap and extend beyond the buffer. A matching range sets the `redacted` tag. The constructor rejects more than 64 ranges. A field can move or span chunks in a stream. Keep metadata only if its position is uncertain. These masks apply to the recorder alone. Check any separately configured trace logging before enabling it.

The default limits are 4096 events and 1 MiB total stored payload. `max_events` bounds the event count and `max_payload_bytes` bounds the sum of payload sizes. Neither is an exact process memory budget. Allow for container capacity, snapshots and encoded buffers. The recorder caps configured limits at 65536 events and 16 MiB. A rejected completion freezes the retained prefix, including when a limit is reached, time moves backwards, an error category is unsupported or payload allocation fails. The recorder counts that event and each later attempt in `dropped`, saturating at the maximum unsigned 64-bit value.

For a capture with drops, `describe_exchange (trace, {}, 0)` from `LumexExchangeDiagnostics.hpp` reports the first rejected sequence and the number of missing completions. For example, after a complete two-event session and three rejected operations the result is

```text
Incomplete exchange: first_dropped=3 dropped=3
```

The counter includes the rejected event itself. A closed session at the end of the retained prefix can still hide a later session. Strict replay rejects the entire capture when the counter is nonzero.

`decode_exchange (buffer, trace)` checks the whole buffer before replacing the destination. Both codecs leave the destination unchanged on false. Check file writes and close errors separately. Discard incomplete files. A valid diagnostic trace may contain gaps, stale completions or omitted bytes. For an exact comparison, require all events, a consistent link lifecycle and unredacted bytes for every transfer. Wait for the final completion before taking the snapshot.

## Binary format v1

All multibyte integers are little-endian. No padding, string, device path or timestamp of day is stored. The header contains the four ASCII bytes `LMEX`, version 1 (u8), medium (u8, stream 1 or datagram 2), retained event count (u32) and dropped count (u64). Each retained event starts with 40 bytes.

| Offset | Type | Meaning |
| --- | --- | --- |
| 0 | u64 | Contiguous sequence starting at 1 |
| 8 | u64 | Nondecreasing elapsed microseconds |
| 16 | u64 | Nonzero generation of the link |
| 24 | u64 | Bytes transferred, even when omitted |
| 32 | u8 | Open 1, close 2, read 3, write 4 |
| 33 | u8 | Bits 0 and 1 encode omitted 0, copied 1 or redacted 2. Bit 2 means a report ID is present. Bit 3 marks a partial transfer. Other bits are zero |
| 34 | u8 | Report ID or zero when absent |
| 35 | u8 | Error domain |
| 36 | i32 | Signed two's complement error value |

Open and close carry no transfer data. Copied and redacted events append exactly the transferred count of bytes. Omitted events append none. Domain 0 and value 0 mean success. Domain 1 carries a `transport_errc` value. Native system and generic categories use domains 2 and 3 on Windows, 4 and 5 on Linux, 6 and 7 on Apple systems. Decode these codes only on a compatible platform. Foreign domain pairs are rejected. Prefer transport errors for portable fixtures.

A final u32 holds Adler-32 of all preceding bytes. It detects accidental damage and cannot establish authenticity. Limit an input file to 19398678 bytes before reading it into memory. The decoder rejects trailing data, unknown versions and counts or payload sizes over the format limits.
