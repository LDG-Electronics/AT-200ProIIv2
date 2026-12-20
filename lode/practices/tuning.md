---
type: domain
summary: Exercise panel gestures, carrier history and interrupted searches at the request boundary.
keywords: [TUNE, FUNC, auto, RF, relay, EEPROM, rollback]
---
# Tune requests and panel regressions

The [simulator](../../sim/bench.c) calls the search directly. A good search result alone says nothing about dispatch, radio keying, or which relays the [journal](../../src/flags.c) saves after an interruption. The panel and interruption checks below are host replay recipes, separate from `sim.test_oracle`. Bench-check real switch timing and RF behavior separately.

## HiLoZ search

[Search shapes](../../src/tuning/tuning_search.c) use L:C directions in relay codes, not physical units. `cast_ray` takes distances along the longer axis; adjacent rays use alternating entries of a spacing table. The 3:1 and 1:3 opening avoids the electrically ambiguous axes. Only the rejected side gets the 1:8, 1:1 and 8:1 retry, and only if the incumbent is near an axis. The retry may sample zero on one axis. Bypass is still measured independently.

- [Simulator regressions](../../sim/test_oracle.py): check distinct probes across opening and retry. Below 20 MHz expect 30 per side and 30 on retry. From 20 MHz expect 15 per side and 15 on retry, except high-Z retry gets 20 from 20 to below 30 MHz (C still unrestricted).
- At 14,200 kHz, 31.723069 + j4.778947 Ω should now enter the high-Z coarse grid directly. At 28,400 kHz, 75.946382 − j107.136391 Ω exercises a real reversal to low Z in the ideal model. Replay both on hardware before drawing conclusions about relay banks or detector behavior.
- Compare **accepted and actually below threshold** against `9b63574`, not just initial side choice. On the default 10,000-load grid at 10 W, ideal 7,488 → 7,686; measured detector model 7,002 → 7,241 (+422/−183). Check 160 m losses separately (8 gained, 21 lost) and 6 m false acceptances (3 → 4). These are nominal networks with simulated detection, not bench results.

## Relay control across interfaces

- Hit the capacitor limit, interrupt its blink with ANT, then adjust only L on the other bank. Its C bar must show that bank, not the old blink phase. During one uninterrupted hold, independent blinking on the other axis is intentional.
- In development, [Chitin](../../src/shellcommands/sh_relays.c) and [JUDI](../../src/usb/messages.c) share single-axis [events](../../src/events.c). Step through 7→8 and 126→127 on both banks. Refuse an antenna switch, check the original selection and verify the next readback. Shell antenna values remain raw indices (1 = ANT1, 0 = ANT2). Repeated bypass must not replace the saved match. The front panel still publishes both axes in one operation.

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

## Refused manual switches

Host replays at `d5c906d`, not hardware measurements. Simulate the detector; don't key high power to exercise the interlock.

- Hold 14,200 kHz at 3,600 mV forward for 300 ms of idle, then hold CUP for 880 ms from bypass. The [relay handler](../../src/ui/ui_relay_button.c) gets refused and plays four 200 ms warnings without idle polling. Drop RF at +100 ms and resume at +600 ms on 1,800 kHz at 3,400 mV. With 1 ms per idle call and zero display I/O time the retry used to publish C1 L0 at +801 ms: `frequencyFresh` survived the gap and the [interlock](../../src/relays.c) used 123.08 W instead of 157.43 W. Expect a fresh count and no publication. A counter timeout with RF present must also block. Controls: allow C1 L0 at 14,200 kHz and 3,400 mV or at 1,800 kHz and 950 mV.
- On each port start at C21 L2 Z1. Tap TUNE to bypass, tap CUP to reach C1 L0 Z0, and let idle save. Apply 14,200 kHz at 3,600 mV, with and without another 110 ms TUNE press. The refused press must send no word and [set_bypass_on](../../src/events.c) must leave `preBypassRelays` untouched. Unkey, idle 500 ms, tap CDN to reach zero, save, reset RAM, load flags and tap TUNE. Expect C21 L2 Z1 in both runs. The refused press used to change the journaled restore target to C1 L0 Z0.

## Nested cancellation

For the [nested menus](../../src/ui/ui_submenus.c) use the button replay clock above: FUNC 100–195 ms, LUP or LDN 240–420 ms, cancel with FUNC 1200–2100 ms, ANT 2600–2820 ms. At `012504d` cancellation reopens FUNC and ANT changes Z. Ending cancel at 1410 ms instead switches antennas as expected.

## Interrupted search

Drive [request_full_tune and request_memory_tune](../../src/events.c), not just `full_tune()`. Snapshot before recall: a rejected memory can move the relays before the full search begins. Every successful [put_relays](../../src/relays.c) changes the settings that idle will save.

- Use the measured detector model, 14,200 kHz, 10 W, 31.723069 + j4.778947 Ω, starting at C21 L2 Z1 or bypass. On each antenna cut both ADC channels to zero after publication 1 through 38 of the request. Repeat with a poor memory (C42 L3 Z0) in the target slot to cover recall and fallback. Expect lost RF, radio unkeyed, original relays restored, no flash store. Save, reset RAM, reload and compare the entire packed settings record. Direct full search at cut 11 used to leave C126 L126 Z0.
- Simulate excessive forward power on unkey before restoration. Expect relay refusal and no further publication. Never fake a restored RAM state: the last physical setting can still be saved in this case. There is no deferred switch.
- A completed search keeps its final setting on both success and `badMatch`. Only a qualifying full tune may write a flash memory.
