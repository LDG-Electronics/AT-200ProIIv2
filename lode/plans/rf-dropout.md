---
type: plan
status: active
summary: Test rolling eight-pair measurements and incumbent voting against carrier loss, USB speech and Yaesu foldback without mistaking a dead reverse detector for a match.
keywords: [RF, dropout, foldback, Yaesu, FT-857, YT-1200, USB, SSB, matchQuality, Z-30, TunerLab]
---
# When can we trust a relay comparison?

Can we decide sooner on a steady carrier, keep tuning through speech, and avoid promoting a bad relay state when the transmitter cuts power? **Next: capture upper sideband on the Z-30, then replay the same recordings through each rule.** The 200 is the target for validation, not the source of the first captures. No production change selected.

Keep three questions separate:

1. Is there enough signal for the bridge to distinguish a good match from an insensitive reverse detector?
2. Do we know whether this candidate beats the incumbent, even if its exact score is moving?
3. Do we have a reliable number to carry forward as the new incumbent, stop the search, or save a memory? A vote on (2) alone cannot supply it. [Bridge calibration](bruene-calibration.md) owns steady-state ranking errors and absolute accuracy.

## What the older tuners tell us

- YT-1200 `af9d7de`, `tuning.c` (`GetSWR`, `BestTune`): the inherited YT-100 comment names the FT-857. At high SWR the radio cuts power for milliseconds; REV can disappear into the detector floor and give a **false good** match. A large FWD drop versus the previous setting or slow acquisition prompted up to 40 recovery reads. Exhausting the loop did not itself prove recovery. A change of relays can also legitimately change FWD.
- YT-1200 `78b5795`, `tuning.c:test_solution`: after the recovery check, the first four readings better than the incumbent won; four not better lost (not necessarily consecutive, 1 ms delay per vote). It saved the last winning reading. `be303b0` removed the vote; the history doesn't establish why. By `3a3cd92` the sensor checked two successive forward readings within roughly 1/16 before an eight-pair average. These are separate experiments, not one historical algorithm.
- Today's [AT-200 comparison](../../src/tuning/tuning_utils.c) publishes once, calls [wait_for_stable_RF(2000) then measure_RF](../../src/rf_sensor.c), and ranks lower Q = 4096 × ΣREV / ΣFWD first, higher FWD on an exact tie. The gate checks current FWD > 15 mV and absolute step < current FWD >> 4. The following 32 alternating F/R pairs have only an average forward floor. Many small steps can cross half the operating range. The [tune request](../../src/tuning/tuning.c) also has other RF checks; don't change idle metering, protection or final verification to run this trial.

## Replay in hand

TunerLab `f44c93b`, `vna/measurements/Z-30/2026-12-21/radio/edges.json` → `pulses[].up_mv` and `down_mv`. Five TS-480 FM pulses, 18.120 MHz, 7 W set, Z-30 B02 bypass, DTS-6 port 1. Each edge has 160 ordered F/R pairs. `edges.csv` contains selected **32-pair** examples, not the rolling results. No per-pair clock or range tags. This is keying into a fixed load, not Yaesu foldback; here decay made Q look **worse**. The Alpha did not resolve individual ADC samples.

Reproduce below: start at each offset 0–144 per edge, without an entry gate. Take two adjacent non-overlapping eight-pair groups A,B. Require each mean FWD ≥ 500 mV (Z-30 only) and Q agreement: `16 × |a − b| ≤ max(a,b)`. On failure retain B and take eight more; stop at the first pass or end of trace. Score the accepted 16 pairs together. Compare to the same pulse's steady reference: mean of nine ordinary 32-pair Q values starting at down offsets 0–8. No midpoint interpolation. Extra checks below are alternatives, not cumulative.

| Extra check | Rise answers / 725 | Worst rise deviation | Fall answers / 725 | Worst fall deviation |
|---|---:|---:|---:|---:|
| None | 725 | 3.58% | 280 | 45.24% |
| Last FWD ≥ 500 mV | 725 | 3.58% | 263 | 2.46% |
| Group mean FWDs agree within 1/16 | 725 | 3.58% | 230 | 0.58% |
| First and last FWD agree within 1/16 | 725 | 0.74% | 200 | 0.58% |

Starts overlap; these are five pulses, not 725 independent trials. No answer before trace end is censored, not a measured timeout. Some starts have no useful RF left. The strict endpoint check took a median 40 pairs on rise versus 32 with the final floor. The minimum is 16 pairs, not a promise of half the tuning time. Interpolating FWD alone didn't cure drift. Don't tune constants on these five pulses.

## Next captures

1. **Speech without a load change.** Confirm wiring, specimen, firmware, disabled auto-tune/store, bypass and a known load. Record steady FM anchors before and after. With Daelon on USB, capture a held vowel, slow diminuendo, ordinary speech with pauses, abrupt stops and restarts. Repeat with a screened moderate mismatch so REV is measurable. Keep the Z-30 within its 30 W rating, start low, monitor peaks, bound transmissions and confirm RX before changing relays or loads. Restore RX, bypass and port 1.
2. **Real foldback.** Obtain a Yaesu trace if available. Record onset, low plateau and recovery on known fixed states; separately capture after relay changes with the normal interlocks. Look for a known loser beating a good incumbent while REV reads near zero. Compare with sustained low drive and a genuine good match. Until then inject labeled synthetic dropouts, including two agreeing low-Q groups; don't call Kenwood unkey or synthetic data a Yaesu validation.
3. **AT-200 transfer.** Repeat controls on the Bruene bridge across drives, bands, loads and relay states. Measure its usable detector floor rather than transplanting 500 mV. Use settled repeats for the same state at comparable drive and independent reference rankings where resolved. Flag uncertainty and [known bridge disagreements](bruene-calibration.md) separately from transient errors.

Save ordered raw interleaved F/R samples in TunerLab, including rejected and RF-off intervals. Buffer on device and drain after sampling. Record timing/cadence, missing data, ADC ranges and acquisition settings, relay publication and readback, radio/mode/drive, load path, reference history, specimen and firmware. Capture long enough to see a full retry deadline or flag truncation. A paired stream cannot exactly replay the existing FWD-only gate: instrument that gate separately and time the actual baseline. Check channel settling independently before attributing a transient to the transmitter.

## Compare policies on the same starts and incumbents

- Baseline: current 200 gate + 32 pairs. Controls: two groups of 16; rolling 8+8 with each check above. Try the final floor first on speech: it allows legitimate amplitude changes. Compare retaining the entry gate with starting directly after relay settling. Preserve interleaving; no long FWD burst followed by REV.
- Decision experiment: after the signal-validity guard, compare each group's Q to the same incumbent. Test two agreeing decisions versus the historical first-to-four rule. Include clear wins, clear losses, close calls, ties and the first candidate with no incumbent. Do not count a reused group twice. Test early rejection of clear losers first; require a trustworthy pooled score before promoting a winner. Never accept two zero REV readings as proof of a valid match without adequate drive. If dropout and a good match are indistinguishable, report that limit.
- Retry on the **same relays**, without another publication or search comparison. Use one bounded deadline including entry and retries; never carry samples across relay changes or confirmed RF loss. On expiry preserve the incumbent and exercise the existing lost-RF/rollback path. Don't turn silence into a winning zero or silently skip a state. Keep [search geometry](directional-search.md) fixed.

## Decision before adoption

Return a table by radio, mode and detector: false promotions (especially false good during foldback), missed improvements, false final accepts, abstentions with usable RF, timeout/rollback rate, and median/p95 elapsed time and sample count. Include short traces where rules disagree. Hold out entire transmissions, loads and specimens. Reject a speedup that creates a false winner on a known dropout; if the only gain comes from refusing speech, show that cost before choosing thresholds. No production recommendation from Z-30 edges alone.

For a surviving rule, replay complete tunes, verify the comparison and interrupted request paths on hardware, and check XC8 timing, maps and arithmetic bounds (including ratio cross-products and near-zero scores). Keep only bounded sums/counters on the PIC. Put genuinely shared measurement mechanics in their owning library; keep detector limits and winner policy in the product. Adopt only in the active tuner.
