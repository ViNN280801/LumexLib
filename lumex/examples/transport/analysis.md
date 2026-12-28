# Match an exchange to device operations

Use `lumex/applied/transport/testing/simulator/LumexOperationAnalysis.hpp` to inspect an existing v1 capture without opening a device. Enable testing, protocol and framing in the transport build. The C++11 helper accepts an `exchange_trace_t` or an `exchange_bytes_t` view of a serialized recording. The view must remain valid throughout the call. A failed decode returns the bounded diagnostic from `inspect_exchange`.

## Run the Sensor checks

From a source checkout with the CMakeRoutines submodule, a C++ compiler and Ninja, use a fresh build directory on Linux or in a Visual Studio Developer PowerShell.

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DLUMEX_BUILD_TESTS=ON -DLUMEX_BUILD_TRANSPORT=ON -DLUMEX_BUILD_PROTOCOL=ON -DLUMEX_BUILD_FRAMING=ON -DLUMEX_TRANSPORT_WITH_TESTING=ON
cmake --build build --parallel 1 --target LumexTransportTestingSimulatorCxx11Tests
cmake -E chdir build ctest -V --no-tests=error -R '^transport[.]testing[.]simulator[.]LumexOperationAnalysis[.].*[.]cxx11$'
```

The [tests](../../tests/applied/transport/testing/simulator/LumexOperationAnalysis.cxx11.tests.cpp) use [independent recordings](../../tests/applied/transport/testing/simulator/LumexProfileReference.hpp) and a [Sensor decoder](../../tests/applied/transport/testing/simulator/LumexSensorRecognition.hpp). Both are source-tree fixtures. The equivalent call in that test suite is

```cpp
auto const trace = lumex_profile_test::capture (lumex_profile_test::revision_a ());
auto const report = lumex::applied::transport::testing::analyze_operations (
    trace, lumex_sensor_test::model (2), lumex_sensor_test::sensor);
```

The report has an empty `issue` and nine entries. START at event 6 has an acknowledgement at event 7 and a completion at event 8. The completion has `request_event=6` and `latency_us=2`. Times are relative to the captured clock. The numbers in this example come from a synthetic device.

## Supply a decoder

Validate the rules against the protocol index for the selected revision. Give `analyze_operations` the resulting model and a callable taking `exchange_kind` and a borrowed byte span. Each invocation sees one more byte of the current prefix. The callback owns the envelope, checksum, command key, phase and field checks. Return an `operation_frame_t` with these values.

- For an incomplete prefix return `operation_frame_status::more` and a null row.
- For malformed input return `operation_frame_status::invalid` and a null row.
- For a complete frame return `operation_frame_status::ready`, the row pointer from the same index and the decoded reply phase. Use a null row for an unknown command. Writes ignore the phase.
- Supply a fourth argument only for an observed nonzero action identifier. A byte-identical write on the same report with the same active ID and a deduplication rule restarts the phase schedule. The retry keeps the original request event, and latency starts again at the latest attempt. Without a reliable ID two matching pending requests make a reply ambiguous.

Streams keep separate read and write prefixes. A complete frame records the inclusive source range and the timestamp of its final byte. A datagram must contain exactly one frame. An absent report ID differs from explicit report zero. Equal timestamps follow capture order. A local cancellation ends analysis without assuming the device stopped.

## Check the evidence

The first divergence ends the analysis. `first_event` is the one-based event proving it, including the first event past a mandatory deadline. A missing final close can point one past the recording. Zero means no reliable event number. Check `ambiguous` and `incomplete` before selecting any regression. A masked or missing payload, a truncated frame or a resource limit can prevent reconstruction. Use [regression export](regression-export.md) only with independent approval of retained bytes and a complete, unambiguous selection. A clean operation report alone cannot prove that a client replays successfully.

The result contains metadata and protocol row names. It omits wire payloads. Use trusted, non-sensitive labels and a bounded decoder without I/O. Keep at most 1024 indexed operations in the model, with row names up to 128 bytes. The helper limits the report to 1024 entries, pending requests to 64, frame size to 4096 bytes and the cumulative sizes of all prefixes passed to the decoder to 16 MiB. Narrow the recording to complete sessions if a limit is reached. Preserve original event numbers separately when creating a new input.
