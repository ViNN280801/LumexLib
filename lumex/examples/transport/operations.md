# Build an operation simulator from a protocol index

Use this recipe for a device that can acknowledge a command before its result is ready. It needs the transport testing, protocol and framing options. Include the optional headers directly from `lumex/applied/transport/testing/simulator/`. The example [Sensor table](../../tests/applied/transport/testing/simulator/LumexSensor.hpp) uses the length and sum8 format of the [firmware comparison](revision-comparison.md). The small installed-package example uses a different protocol.

## Describe a revision

Include `LumexOperationModel.hpp`. The index owns the command identifiers, keys, field descriptors and unit metadata. A rule adds a revision range, the ordered response phases with inclusive time bounds in microseconds, and support for refusal, cancellation and deduplication. Keep the protocol index alive for the entire simulation.

```cpp
namespace tt = lumex::applied::transport::testing;
using phase = tt::operation_phase;
tt::operation_rule_t rule{
  "START", 4, 4,
  {{phase::acknowledgement, 1, 1, false},
   {phase::busy, 2, 2, true},
   {phase::completion, 2, 3, false}},
  true, true, true
};
auto model = tt::validate_operations(index, 4, {rule});
```

This partial description reports VERSION and READ in `model.gaps` for the Sensor table. A missing row is a coverage gap. An unknown command, event used as a request, unavailable revision, overlap, invalid phase order or impossible timing throws `std::invalid_argument` before any mock opens. The diagnostic identifies the revision, row, state and rule. Keep all revisions of a row disjoint. The full table in the example lists operations in the same order as the exported index.

## Run a command

Include `LumexOperationDispatch.hpp`. Use one `operation_dispatch` per device on a serialized executor. Call `submit` with the time, logical action id, row name, encoder and optional fault settings. Call `advance_to` with the current virtual time and a sink that delivers each encoded frame. The [two mock adapters](../../tests/applied/transport/testing/simulator/LumexOperationDispatch.cxx11.tests.cpp) use complete request frames. A stream that can fragment a request needs a framing decoder before dispatch.

The [encoder](../../tests/applied/transport/testing/simulator/LumexSensorWire.hpp) calculates the reading, unit and counter. Match the incoming key to the index and supply the handler for that row. Do not reenter the dispatcher from an encoder. A missing operation throws before a reply is queued. Replies depend on the command and phase. For START on revision 2 the acknowledgement arrives at 1 us and the result at 2 us. Revision 4 can report BUSY at 2 us and complete at 3 us. The virtual times are synthetic.

Keep the same id when retrying a deduplicated action. A retry reschedules replies relative to the latest request and uses the cached bytes. A different command cannot reuse the id. `cancel` removes pending deliveries when the rule allows it. This does not undo the device action. Use `reconnect` when a connection closes to discard its timers and cached results. Use unique action ids until then. Cache size grows with the number of distinct ids on the connection.

## Measure coverage

Include `LumexOperationCases.hpp`. Pass the result of `operation_cases(model)` to `run_operations`. The runner receives a stable case name, row, kind and field index. Use the field descriptor to choose a legal minimum or maximum. For custom reply types supply separate checks for fields inside the completion, as in the [Sensor tests](../../tests/applied/transport/testing/simulator/LumexOperationCases.cxx11.tests.cpp). Return `operation_verdict::missing` when the runner lacks a handler. A missing case is excluded from the executed and passed counts. Inspect both `failed` and `missing` before accepting coverage.

From a configured source build with tests enabled, run

```sh
cmake --build build --target LumexTransportTestingSimulatorCxx11Tests --parallel 2
cmake -E chdir build ctest -R '^transport[.]testing[.]simulator[.]Operation(Model|Dispatch|Cases)[.].*[.]cxx11$' --output-on-failure --no-tests=error
```

Expect no failures. The [independent check](../../tests/applied/transport/testing/simulator/LumexOperationOracle.cxx11.tests.cpp) uses literal frames and an action counter. Swapping field offsets, reversing acknowledgement and completion, or executing START twice must break the comparison even when both generated endpoints agree.
