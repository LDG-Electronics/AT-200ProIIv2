---
type: domain
status: parked
summary: Redesign panel off and evaluate PIC low-power options after measuring the board and auditing timers.
keywords: [power, sleep, Doze, clocks, timers, IOC]
---
# Panel power and PIC low power

The [off-state startup fix and regression](../practices/power.md) are independent of this redesign. No low-power mode has been chosen. Most customers may never use the power button, so reducing consumption while on and waiting for RF is a separate decision.

## 1. Agree on power transitions

Preserve the physical off route, saved settings and RF interlock. Consider separating physical de-energization from `put_relays()` bookkeeping, and blocking in a dedicated off routine rather than running normal idle tasks. Decide whether to save flags immediately after successful shutdown instead of relying on the next idle save. Test DC removal during the animation and at the write boundary.

On a deliberate power-up, get fresh RF evidence before restoring the selected match. Decide how to indicate a blocked wake and whether to require another press; favor staying off rather than switching later without a fresh request. Check cold boot into **on** under RF separately. Verify the shift-register reset state on the board.

## 2. Audit clocks and measure before choosing a mode

Record whole-board supply current at the same supply voltage with the panel off, on in bypass, and on with a representative match. Separate relay, LED and regulator costs from what the PIC can save. Compare like-for-like after each change. Agree on worthwhile savings and acceptable wake latency before adding complexity.

For both [build targets](../../project.yaml) (18F26K42 release, 18LF57K42 development), check the device datasheets, configuration bits and actual initialization. For each consumer record its clock source and divider, behavior in Sleep/Idle/Doze or at reduced clock, wake or interrupt sources, and what must be stopped, cleared, restored or re-timed:

- System tick, button polling/debounce, elapsed-time comparisons, watchdog and oscillator readiness.
- RF counter and gate timing, ADC acquisition/conversion, RF history and measurement timestamps.
- Relay shift and settling delays, panel timing, compiler delay assumptions, EEPROM write completion, GPIO retention and development UART baud rate.

## 3. Prototype off-state wake only if justified

Start with the existing `shutdown()` sketch and IOC handler in [system.c](../../src/system.c); [pinmap.py](../../pinmap.py) assigns POWER to RA3. Verify polarity, pull, IOC support and the interrupt sequence rather than assuming the sketch works. Compare Sleep plus POWER wake against simpler alternatives using the audit.

Keep the off path outside normal idle work. Finish the shutdown animation, consume the initiating press through release, and ensure a new press between arming wake and sleeping cannot be lost. On wake, restore clocks before timing-dependent code, debounce POWER, discard stale RF/button state and prevent the same hold from toggling twice. Decide explicitly whether application time pauses.

Bench-test short, held and bouncing presses, POWER held at DC restoration, spurious wakes, RF already present, repeated cycles and long standby. Measure current, wake latency and relay outputs through reset and wake. Recheck button timing, RF frequency, power readings and relay timing after wake. Host tests cannot establish these properties.

## 4. Optional: on but idle

Only pursue this separately if the measured savings warrant it. Compare Doze, Idle and a slower system clock against normal operation. Unlike panel-off, the tuner must still notice RF and buttons promptly. Agree on response budgets and verify carrier detection, auto-tune startup, frequency accuracy and button feel against the full-speed baseline before adopting a change.
