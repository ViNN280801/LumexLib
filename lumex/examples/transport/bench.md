# Check the Sensor procedure without a device

Use the [OfflineBench tests](../../tests/applied/transport/testing/simulator/LumexOfflineBench.cxx11.tests.cpp) before planning any read-only bench work. They create private mock datagram endpoints in memory. They never enumerate devices, contact an endpoint or submit a recorded command to a device. All reported differences refer to synthetic data.

## Run the checks

Configure a build with `LUMEX_BUILD_TESTS`, `LUMEX_BUILD_TRANSPORT`, `LUMEX_TRANSPORT_WITH_TESTING`, `LUMEX_BUILD_PROTOCOL` and `LUMEX_BUILD_FRAMING` enabled. From the source root run

```sh
cmake --build build --target LumexTransportTestingSimulatorCxx11Tests --parallel 1
cmake -E chdir build ctest -R '^transport[.]testing[.]simulator[.]OfflineBench[.].*[.]cxx11$' --no-tests=error --output-on-failure
```

For a multi-configuration build add `--config Release` to the build command and `-C Release` to CTest. The seven tests include cases in which rejecting the input is the correct outcome.

## Rehearse a read-only connection

The mock preflight selects the alias `fixture-1`, adapter `mock-datagram`, model Sensor and firmware 2. It accepts no external packets. Its only requests are VERSION followed by READ after a successful identity check. Each open, send and receive has a four-tick budget. A missing device ends the attempt before any send. A disconnect, timeout or unexpected identity during VERSION stops the run before READ. Closing the transport, draining its executor and detaching the recorder also apply after failure.

The returned report pairs the selection, host OS family and procedure revision `sensor-bench-v1` with the stop reason and a payload-free v1 snapshot. Check for an open, two write/read pairs and a close, zero dropped events and no retained bytes on success. This snapshot supports lifecycle diagnostics only. Strict replay requires a separately approved complete capture.

## Compare the independent synthetic recordings

See the [reference datagrams](profiles.md) and the [original timing experiment](revision-comparison.md). A fresh mock encodes its own replies, and a recorder observes the actual outgoing packets and returned messages on a virtual clock. One mock millisecond represents one Sensor tick, recorded as one logical microsecond. No wall-clock measurements or real device tolerances follow from that scale.

Each profile gets two fresh runs. Compare each to the hand-authored reference and the two runs to each other. All three comparisons must return `baseline` for each firmware. The [comparison helper](../../tests/applied/transport/testing/simulator/LumexOfflineBench.hpp) checks these rules in wire order.

| Field or phase | Accepted observation | Reason |
| --- | --- | --- |
| Requests | VERSION, READ and START at ticks 1, 3 and 5 from open | The same stimulus makes the two profiles comparable |
| VERSION | The run's declared firmware, 2 or 4, after one tick | Device identity differs between profiles |
| READ | Unit 1, value 25 after one tick | Both synthetic runs use the same input |
| READ counter | Any one-byte value with a valid checksum | An independent device can start at another count |
| START acknowledgement | Exactly one, one tick after START | The command must be accepted before completion |
| Optional progress | Only firmware 4 may insert one BUSY datagram `4 3 4 0 7` at tick 2 after START | This extra phase belongs only to the extended synthetic case |
| START completion | Result 25 at tick 2 for firmware 2, tick 2 or 3 for firmware 4, tick 3 if BUSY was present | The extended profile allows one extra processing tick |

Length, command, phase, status and checksum remain mandatory. A valid pair across versions gives `documented_change`. A second BUSY, wrong value or missing completion after ten ticks of observation from START gives `difference`. The first discrepancy names the run, operation, phase and violated rule. A short observation window, dropped or masked data, different inputs, missing requests or incompatible origin gives `inconclusive`. The negative tests retain only fabricated examples of these cases. Refusal, cancellation, unsupported commands and actual hardware remain unverified.

## Prepare a separate physical check

1. Obtain authorization for one selected device and one named adapter. Record a nonidentifying alias, model, expected firmware, OS and driver version, adapter settings, test revision, initial state and input. Fix a monotonic time origin, resolution, response limits and observation window from the approved device procedure before opening. Stop if any requirement is missing.
2. Confirm from the device specification that the identification and status queries are read-only. Use only those queries in the approved client. Disable discovery, automatic retries and reconnect. Never transmit the example packets, START, a replay or commands inferred from a log.
3. Attach a bounded recorder with payload copying disabled. Open only the selected endpoint. Check identity before requesting status. On timeout, unexpected state, invalid reply, disconnect or capture loss, stop issuing queries. Cancel pending operations, close, drain, detach and record the reason. Inspect the sanitized report before retaining it.
4. Restore the starting conditions for each repeat. Keep each run separate. Compare only observed read-only fields under compatible conditions. Any additional payload collection requires explicit review and approval. A device result needs independent review of the evidence. Keep the START phases unobserved on this bench.
