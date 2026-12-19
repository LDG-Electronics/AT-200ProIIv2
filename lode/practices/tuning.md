---
type: domain
summary: Exercise panel gestures, carrier history and interrupted searches at the request boundary.
keywords: [TUNE, FUNC, auto, RF, relay, EEPROM, rollback]
---
# Tune requests and panel regressions

The [simulator](../../sim/bench.c) calls the search directly. A good search result alone says nothing about dispatch, radio keying, or which relays the [journal](../../src/flags.c) saves after an interruption. These are host replay recipes, not cases in `sim.test_oracle`. Bench-check real switch timing and RF behavior separately.

## Button ownership

- Scan active-low buttons every 5 ms. Hold FUNC from 100–500 ms and one of ANT/CUP/CDN/LUP/LDN from 240–1000 ms. [Preview](../../src/ui/ui_func_button.c) must not publish relays. Repeat with the releases swapped. For ANT try releases at 650/700 ms, straddling the end of the two-blink animation.
- Release FUNC at 195 ms instead: now the second press belongs to the [settings menu](../../src/ui/ui_submenus.c). Holding ANT through the four blinks should change Z once on the same antenna. A new ordinary ANT press must still switch ports.
- Let the ISR release TUNE between dispatch and the [hold loop](../../src/ui/ui_tune_button.c). Zero iterations must do nothing. With auto enabled, introduce 10 W at SWR 3:1 after 100 ms of a 500 or 850 ms hold. Model a 500 ms successful search. Expect one memory request on release, no bypass or second request. Also check short, full and cancel holds.
- In the [idle scheduler](../../src/ui/ui_idle_block.c), keep a bad match after the first auto request. Drop one through seven whole RF polls below the floor, then resume: no second request. Eight consecutive misses confirm absence and allow a new request when RF returns. `!RF_is_present()` includes mixed histories.

## Interrupted search

Drive [request_full_tune and request_memory_tune](../../src/events.c), not just `full_tune()`. Snapshot before recall: a rejected memory can move the relays before the full search begins. Every successful [put_relays](../../src/relays.c) changes the settings that idle will save.

- Use the measured detector model, 14,200 kHz, 10 W, 31.723069 + j4.778947 Ω, starting at C21 L2 Z1 or bypass. On each antenna cut both ADC channels to zero after publication 1 through 38 of the request. Repeat with a poor memory (C42 L3 Z0) in the target slot to cover recall and fallback. Expect lost RF, radio unkeyed, original relays restored, no flash store. Save, reset RAM, reload and compare the entire packed settings record. Direct full search at cut 11 used to leave C126 L126 Z0.
- Simulate excessive forward power on unkey before restoration. Expect relay refusal and no further publication. Never fake a restored RAM state: the last physical setting can still be saved in this case. There is no deferred switch.
- A completed search keeps its final setting on both success and `badMatch`. Only a qualifying full tune may write a flash memory.
