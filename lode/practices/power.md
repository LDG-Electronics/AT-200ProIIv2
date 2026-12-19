---
type: domain
summary: Check physical off routing independently of the EEPROM settings restored on power-up.
keywords: [startup, power, EEPROM, bypass, interlock]
---
# Panel-off DC cycle

[Panel off](../../src/events.c) and [startup with powerStatus zero](../../src/system.c) use the same operation. [put_relays](../../src/relays.c) substitutes the selected port and records a successful publication in RAM. Off therefore temporarily selects ANT2, then restores the selection and ANT2's settings and bypass flag. If switching is refused, the prior power flag must survive as well.

At `db5a86f`, tune ANT1 to C13 L27, turn off, allow [flags](../../src/flags.c) to save, then cycle DC. Startup restored C13 L27 and immediately replaced it with C0 L0, sending ANT1 bypass instead of ANT2 bypass. The next idle save persisted the damage. ANT2 also lost its match when selected. This did not touch the flash memories.

## Regression

1. Give both ports distinct current and pre-bypass settings. Select each port in turn and repeat with neither, either and both ports bypassed.
2. Simulate a 130 W interlock refusal on panel off: expect no publication, unchanged settings and power still on. Remove RF, switch off and save. Expect the all-zero hardware word; snapshot EEPROM.
3. Reset RAM and run startup from that EEPROM. With no RF expect one all-zero word. With a forced refusal expect no publication and power still off. After each, call `save_flags()` and compare the entire EEPROM with the snapshot.
4. Turn on without RF. Compare the published word to the selected port's original setting and compare the full packed record to the pre-shutdown record. Save and boot on again.

The host replay used production power functions, the startup branch after peripheral initialization, journal and relay code with simulated EEPROM, RF and output. It failed before the fix and passed 32 off starts after it. This is a replay recipe, not part of `make test`. Verify real relay routing, reset behavior and LEDs separately on the bench. Never key high power just to force an interlock failure.
