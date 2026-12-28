# Export a reduced offline regression

Use `lumex/applied/transport/testing/LumexRegressionExport.hpp` when an approved capture reproduces a **client** mismatch on strict replay. A device refusal, a slow reply or a successful replay alone does not identify such a bug. Link `lumex::transport` built with `LUMEX_TRANSPORT_WITH_TESTING=ON`. The exporter returns a C++11 header as a string. It never writes a file or contacts a device.

## Reproduce the example

[The Sensor test](../../tests/applied/transport/testing/LumexRegressionExport.cxx11.tests.cpp) uses four synthetic connections. A VERSION reply on link 2 changes the client's behavior after reconnect. On link 4 the affected client writes a READ request with the wrong check byte. Removing link 2 makes the failure disappear. The [connection reducer](reduction.md) removes links 1 and 3, then the exporter checks the original and reduced executions independently on [virtual time](timing.md).

From a checkout with tests enabled run

```sh
cmake --build build --target LumexTransportTestingCxx11Tests --parallel 1
cmake -E chdir build ctest -R '^transport[.]testing[.]RegressionExport[.].*[.]cxx11$' --no-tests=error --output-on-failure
```

Expect four passing cases. The first emits the fixture twice, checks that the input bytes are unchanged, decodes the generated data and reproduces the mismatch. Original event 14 on link 4 at 41 microseconds becomes event 6 on link 2. Its byte offset stays 2 (zero-based).

## Prepare your own case

1. Inspect the entire original v1 recording. Check for missing bytes, ambiguous events and an incomplete observation window. Confirm the origin of each recording. For [interleaved clients](paired-replay.md), establish their common clock and which device failed first. This exporter handles one trace. Do not discard a second device if its traffic is a prerequisite.
2. Use the reducer with a fresh offline client on each attempt. Keep only a completed reduction or a verified irreducible trace. An exhausted search budget leaves a candidate whose minimality is unknown. Pass the kept **original** link numbers in increasing order. The exporter reconstructs those whole links without renumbering their timestamps.
3. Get explicit permission to retain the specified bytes and metadata in test source. Supply a predicate approving each original event on the selected links. Redaction prevents strict replay. If retention is unsafe, stop and prepare an independently specified synthetic reproduction.
4. Supply two copyable drivers, one for the affected client and one for its correction. Each takes a fresh `paced_replay &`, `virtual_clock &` and `std::vector<std::uint64_t> const &` of original links. Build a new client, drive bounded operations, close each link and drain its handlers before returning. Keep every client and executor local to the run.

The test's `emit_fixture` uses this call shape with its synthetic policy and drivers.

```cpp
namespace tt = lumex::applied::transport::testing;
tt::regression_review_t review{permission, complete, unambiguous};
auto header = tt::export_regression(trace, reduced.sample.links, review,
                                    retain, broken, corrected);
```

The review defaults to denial. Each input recording must pass strict replay validation. The selected trace can contain up to 1024 events and 64 KiB of payload. The original and reduced runs must fail at the same source event with the same direction, status, byte offset and time. The fixed run must reach `complete`. A rejected case throws `std::invalid_argument`. Treat driver, predicate and timer exceptions as a failed export and keep the previous fixture.

## Consume the fixture

Review the returned source before saving it as `fixture.hpp`. The numeric declarations compile without library headers. Include one fixture per translation unit. Verify the sample with this standalone check.

```cpp
#include "fixture.hpp"
namespace sample = lumex_replay_fixture;
static_assert(sample::events[sample::sequence - 1].source == 14, "event");
static_assert(sample::events[sample::sequence - 1].link == 4, "link");
static_assert(sample::events[sample::sequence - 1].elapsed_us == 41, "time");
static_assert(sample::offset == 2, "offset");
int main() {}
```

Use `decode_exchange(sample::v1, trace)` to load the byte array into an `exchange_trace_t` for another replay. Check its return value first. The `events` array maps each replay sequence to the original recording. `status` names the expected mismatch, and `expected` and `actual` are the numeric `exchange_kind` values. Keep the client logic with the test. The fixture contains wire evidence and the expected result, without application code.
