---
type: domain
summary: AT-200 application fixes to check when adopting on the 600, 1000 or another tuner.
keywords: [porting, AT-600ProIIv2, AT-1000ProIIv2, application, regression]
---
# Porting the AT-200ProIIv2 review fixes

Source: `cd95627..ad72db4` in this repository. Compared to **AT-600ProIIv2 `9f18936`** and **AT-1000ProIIv2 `80ac494`**. At those revisions both have the entire pre-review 200 `src/tuning/` tree (`0dc2ee38c`), plus identical pre-review `flags.c`, `rf_freq.c`, `rf_sensor.c`, `relays.c` and `relay_driver.c`. Their UI trees match each other. Source comparison only; neither target was built or flashed for this inventory.

Unless marked otherwise, each item applies to **both** targets. Use a fresh copy of the checklist per product. Commit IDs are 200 references, not a cherry-pick sequence. Inspect `git diff cd95627 ad72db4 -- <path>` here for the final behavior; several fixes replaced earlier implementations. Shared OS, peripherals and toolchain fixes aren't listed. Adopt their published versions only when working on that product.

## 1. Reset and relay safety — adapt before enabling recovery

- [ ] **No unintended strobe.** Keep relay and front-panel clocks, data and strobes low through initialization. Check generated pin setup as well as [relay driver](../src/relay_driver.c) and [display](../src/display.c); scope the first latch edge after a complete word. `18267d3`
- [ ] **No production reset trap.** Both call `check_hardware_reset_flags()` unconditionally. Removing logging doesn't remove the infinite loop. Preserve reset evidence and protect all publication paths *before* letting production continue. [Startup](../src/system.c) `fd4efe5`
- [ ] **Don't claim a refused restore succeeded.** Keep desired and applied state distinct; prevent normal UI/auto operation on a fictitious match. The 200 retries an on-state restore; do **not** copy its ordinary power gate as reset clearance. `f979e0e`

**600:** follow its `lode/plans/reset.md`: no publish, even bypass or a console write, until fresh RF-off evidence. **1000:** independently qualify reset and RF-off behavior; the 600's acceptance criteria aren't a hardware result for the 1000. Simulate unsafe power, don't key it to test an interlock.

## 2. RF → switching and auto-tune

- [ ] **Band selection.** Use unsigned kHz throughout, clamp valid endpoints including 6 m, separate unknown frequency from the last band. Keep each product's own curves. [Calibration](../src/calibration.c) `629d0f7`
- [ ] **Frequency counter.** Add 65,536 per Timer3 overflow, clean up timer/IRQ on every timeout, reject invalid wide quotients before narrowing. [Counter](../src/rf_freq.c) `629d0f7`, `f979e0e`
- [ ] **No phantom RF.** Below the raw forward floor preserve detector readings for calibration but invalidate match data; don't turn a calibration intercept into watts. Propagate measurement failure through comparisons and final checks. [Sensor](../src/rf_sensor.c), [comparison](../src/tuning/tuning_utils.c) `8951b2d`
- [ ] **Impossible SWR.** No usable forward power, reverse ≥ forward or reflection coefficient ≥ 0.98 must not qualify a match. Remove the `forward - 1` substitution. `8951b2d`
- [ ] **Carrier freshness.** Retain last kHz for manual store, not as permission to switch. Count a newly confirmed carrier immediately, invalidate on loss/failure and after blocking warnings, and share the measurement timestamp with periodic polling. `f979e0e`, `b078339`
- [ ] **Interlock.** A relay request may beat the first poll. Count if stale, resample power after counting and refuse unknown frequency under RF. Validate each board's own limits. [Relays](../src/relays.c) `f979e0e`
- [ ] **Auto-tune.** Require panel power on and usable forward power; compute SWR from the latest reading, not the last display frame. Rearm only on confirmed absence, not mixed history. [Idle loop](../src/ui/ui_idle_block.c) `4dcc8eb`, `8951b2d`, `012504d`

## 3. Search correctness and interruption

- [ ] **Bound frequency retries.** At full-tune entry, final verification and recall, retry once for an invalid slot then return `noFreq`. Don't spin or use slot zero as an error. [Tuning](../src/tuning/tuning.c) `629d0f7`
- [ ] **Verify the actual winner.** After re-publication require stable RF and a valid post-delay sample. Use final measured SWR, not the cached search score, for success and flash storage. Stop recall on measurement/relay error; only a genuine memory miss falls back. `4dcc8eb`, `8951b2d`
- [ ] **Recover across the whole request.** Snapshot before recall or full tune. Unkey before restoring on interruption, including a failed fallback. Keep a completed `badMatch`; report a refused restore rather than fabricating RAM state. Save, reboot and compare settings. [Events](../src/events.c) `012504d`

## 4. Flash memories and EEPROM settings are separate

- [ ] **Slot map.** Use this group's allocation, not `group + 1`; enforce the half-open frequency range. Reject invalid manual stores as well as automatic ones. [Map](../src/tuning/memory_map.c) `629d0f7`, `967c546`
- [ ] **Recall bounds.** Check both ends before `slot ± offset`, the candidate buffer before either append, and bank/slot again at the table boundary. Test first and last slots. `629d0f7`, `db5a86f`
- [ ] **Independent antenna banks.** Replace the one shared 8-byte-entry table with two banks of 3,500 four-byte records (relay word + kHz). Route read/write and shell inspection through the selected bank. Save different matches at the same frequency; clear RAM before recalling. [Flash](../src/tuning/nvm_table.c) `db5a86f`
- [ ] **Bypass is a match.** Return validity separately from relay bits. Require stored kHz to map back to the slot; reject blank, erased and misplaced entries without discarding all-zero bypass. [Encoding](../src/tuning/tuning_memories.c) `db5a86f`
- [ ] **Erase boundaries.** Reserve whole rows per bank, assert alignment and no split entries. Inspect both linker maps and reset vectors for executable code in the last row. `4b3deb2`, `db5a86f`
- [ ] **Deterministic settings.** Initialize the spare packed bit before byte comparisons; validate the saved SWR index against the selectable count used by the UI. [Flags](../src/flags.c) `97953fb`, `c761bfd`
- [ ] **Journal adoption.** Both still hand-roll wrap with `>` instead of `>=`. Use the published OS records API from the application: allocate unconditionally in stable order, pass legal header maximum and wear slots. Check EEPROM capacity/layout per product. Test full wraps, unchanged saves and interrupted payload/header writes. Use final `c882f03`, not a second local implementation of `c761bfd`.

## 5. Events and front panel

- [ ] **Antenna and bypass.** Validate antenna before indexing, roll selection back on refusal, save pre-bypass only after success and make repeated on/off requests harmless. [Events](../src/events.c) `8951b2d`, `b078339`, `9b63574`
- [ ] **Off routing.** Preserve the selected antenna, actual off-route bank and bypass flag on shutdown; preserve prior power on refusal. Booting off must not overwrite restored memories. Check the physical unenergized route before borrowing ANT2/index 0. [Power replay](practices/power.md) `4dcc8eb`, `5a50e19`
- [ ] **TUNE ownership.** Initialize elapsed time even if the ISR released the button before the first iteration. Suppress auto-tune during the hold. [TUNE](../src/ui/ui_tune_button.c) `012504d`
- [ ] **FUNC ownership.** Consume preview chords in either release order, including RF arrival. Consume submenu actions and nested FUNC cancels through release so the same press cannot be dispatched twice. [FUNC](../src/ui/ui_func_button.c), [submenus](../src/ui/ui_submenus.c) `012504d`, `f979e0e`
- [ ] **Interrupted limit blink.** Clear both active blink flags on leaving the relay handler; keep independent blinking during a hold. [Relay buttons](../src/ui/ui_relay_button.c) `9b63574`

## 6. Development interfaces and build integration

- [ ] **Selected-bank JUDI readback — 1000 only.** Replace fixed `currentRelays[1]` references. The 600 already snapshots the selected bank; retain its bench commands. [Messages](../src/usb/messages.c) `9b63574`
- [ ] **Console writes — both.** Reject missing, empty or malformed relay objects and out-of-range values before publishing. Share bounded single-axis events between shell and JUDI; use maximum relay code, not number of components. Exercise 7→8, 126→127, saturation and refusal on both ports. Keep simultaneous panel adjustments atomic. [Shell](../src/shellcommands/sh_relays.c) `9b63574`
- [ ] **Project profiles.** When adopting glob-based `skip_rules`, replace the 600's regex DAC exclusion; add the K42 DAC exclusion to the 1000 if taking that driver. Check nested paths, release RAM retained by inactive modules and actual development USB needs. Don't copy the 200's entire exclusion list. [Profiles](../project.yaml) `967c546`, `1f1ddbe`, `02ce0c8`, `c882f03`

## 7. Search improvement — qualify separately from bug fixes

- [ ] **HiLoZ.** Separate independent opening scores from retry against the incumbent. Compare the original search with staggered off-axis 3:1/1:3 rays and 1:8/1:1/8:1 retry. The intermediate high-Z horizontal retry (`b0b7f80`) was superseded. [Search](../src/tuning/tuning_search.c) `48ec719`, `ad72db4`
- [ ] **Regrade per board.** Verify Z wiring, bank response and stress limits. The 600's measured model favors Z0 input-side, opposite the 200 simulator default. Use its `sim/` data; don't assume the 1000 matches either. Compare paired gains **and losses** by band, false accepts, flips, median and P99. The 200 result is simulation, not hardware qualification.

## Acceptance and other tuners

Bring [calibration tests](../src/calibration_test.c), [slot tests](../src/tuning/memory_map_test.c) and relevant [simulator regressions](../sim/test_oracle.py) with the fixes. The [request and panel replays](practices/tuning.md) are separate from search-only tests. Build both profiles, check the maps, exercise the actual development console, then verify hardware on the target.

For other tuners, compare the source tree or individual functions first. Apply RF and search checks where those algorithms exist, bank isolation only with multiple ports, and gesture checks only for the corresponding controls. Re-derive routing, timing, reset behavior and coil handling for latching hardware. No other model was audited for this list.
