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

## Two-carrier replay

At `012504d` the [one-second timer](../../src/ui/ui_idle_block.c) outlives the carrier. Use a simulated clock starting at 1000 ms with idle calls every millisecond and auto off. Apply 14,200 kHz for 150 ms, silence for 250 ms, then a new frequency for 200 ms. Control: change only the silence to 1,250 ms.

- At 1,800 kHz and 3,400 mV forward, request a manual relay change at the end of the second burst. Expect refusal at both gaps (157.43 W). The short gap used to allow it (123.08 W on the old band). These are firmware estimates, not known physical watts.
- Separately, seed a 20 m memory with C20 L7 and use 7,100 kHz at 950 mV for the second burst. Set C9 L4, unkey, wait 3.5 s, then call [manual_store](../../src/events.c). Expect the original 20 m memory and C9 L4 on 40 m. A failed counter read must not recycle the previous slot.
- Request a switch before the first RF poll after confirmed unkey. Raise forward ADC from 950 to 3,400 mV during the 1,800 kHz count. Expect refusal based on the second reading. With RF still present and the counter timing out, also expect refusal. See [startup](power.md) for the retry path.
- On continuous RF the periodic count still runs at one-second intervals. A band change without confirmed unkey can go undetected until that count. The first count on a new confirmed carrier is synchronous; check real counter latency and display response on the bench.

## Nested cancellation

For the [nested menus](../../src/ui/ui_submenus.c) use the button replay clock above: FUNC 100–195 ms, LUP or LDN 240–420 ms, cancel with FUNC 1200–2100 ms, ANT 2600–2820 ms. At `012504d` cancellation reopens FUNC and ANT changes Z. Ending cancel at 1410 ms instead switches antennas as expected.

## Interrupted search

Drive [request_full_tune and request_memory_tune](../../src/events.c), not just `full_tune()`. Snapshot before recall: a rejected memory can move the relays before the full search begins. Every successful [put_relays](../../src/relays.c) changes the settings that idle will save.

- Use the measured detector model, 14,200 kHz, 10 W, 31.723069 + j4.778947 Ω, starting at C21 L2 Z1 or bypass. On each antenna cut both ADC channels to zero after publication 1 through 38 of the request. Repeat with a poor memory (C42 L3 Z0) in the target slot to cover recall and fallback. Expect lost RF, radio unkeyed, original relays restored, no flash store. Save, reset RAM, reload and compare the entire packed settings record. Direct full search at cut 11 used to leave C126 L126 Z0.
- Simulate excessive forward power on unkey before restoration. Expect relay refusal and no further publication. Never fake a restored RAM state: the last physical setting can still be saved in this case. There is no deferred switch.
- A completed search keeps its final setting on both success and `badMatch`. Only a qualifying full tune may write a flash memory.
