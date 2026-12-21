---
type: plan
status: idea
summary: Reproduce the port 3 ranking reversal, separate detector response from bridge directivity and fixture errors, then measure what calibration the AT-200 actually needs.
keywords: [Bruene, calibration, directivity, detector, Alpha, VNA, SWR, TunerLab]
---
# Calibrating the AT-200 Bruene bridge

Does the sensor put the minimum in the wrong place, report the wrong depth, or both? Establish that before replacing coefficients. Separate three product decisions: ranking relay states, accepting a match, and estimating power for display and protection. No firmware or threshold change is authorized by this experiment.

## Starting evidence

- The [notebook](../../calibration/calibration.ipynb) reproduces all 20 [firmware rows](../../src/calibration.c). For each band it adds one synthetic origin to an unweighted quadratic fit; that does not constrain the intercept. In [fwd.json](../../calibration/fwd.json) fit `t_fwd_volts` against `m_fwd`; in [rev.json](../../calibration/rev.json) the tuner was backwards, not the Alpha: `t_rev_volts` against **`m_fwd`**. Detector values are mV. Keep the other channel and the individual samples.
- At 14 MHz the first measured reverse point was 215.31 mV at 0.554 W. At 10 W incident, SWR 1.5 corresponds to 0.400 W reflected. The entire acceptance region is below that first point. Yet [matchQuality](../../src/rf_sensor.c) ranks by raw reverse/forward × 4096, before either polynomial. A watts-only refit cannot change that ordering.
- TunerLab `908f6cd`, `vna/measurements/AT-200ProII/2026-12-21/radio/`: `3x-fixed.log` (bypass about 4.71), `3a-fixed.log`, `3b-fixed.log` and the two **fixed-state** replays below. Exclude `1a-1.log` (XC8 return corruption, corrected in `79dda8d`). The sibling `loads/` sweeps are not calibrated absolute phase references.

| Replay | C,L,Z | Alpha median SWR | Tuner final F/R mV | Tuner SWR |
|---|---|---:|---:|---:|
| `replay-3-31-0-1.log` (A) | 31,0,1 | 1.4514 | 930.81 / 2.53 | 1.100 floor |
| `replay-3-28-1-1.log` (B) | 28,1,1 | 1.0645 | 974.13 / 113.16 | 1.367 |

Both passed 1.5 by the Alpha. This is a ranking disagreement, not proof of false acceptance, a faulty bridge or an accurate Alpha.

## First bench session: three maps of the same patch

1. Identify specimen `bench-200`, firmware, selected **ANT2** (A0), DTS-6 **port 3**, load and cable order. Preserve the output wiring throughout. Use 14,000,200 Hz. Hold fixed relays: disable automatic tuning and memory writes, confirm readback, and do not invoke either search. Switch only with RF absent. Keep the transmitter physically disconnected from the VNA path; confirm the wiring at each source swap.
2. KC901C+ port 1 → tuner input. Establish one-port open/short/load calibration at the input connector or characterize and remove the fixture; verify with an independent known termination before and after. Record standards, sweep settings, calibration state and repeatability after reconnect. Without a validated reference plane, keep relative observations but defer absolute phase, SWR and directivity claims.
3. Capture complex S11 for bypass, A, B and C26–33 × L0–3 at Z1 (32 states). Repeat in reverse order. Mark repeatability and the lowest |Γ| region; expand if it touches an edge. Select a safe subset for powered replay using measured mismatch and bench limits; don't key unknown or excessive mismatches to complete a grid.
4. Remove VNA. Recreate TS-480 → Alpha 4510A → AT-200 → DTS-6, FM, 10 W set and confirmed. Replay bypass and A/B with independent repetitions, then the screened states. Use bounded transmissions, confirm RX between states, monitor actual power, foldback and settling, and restore RX, bypass and port 1. Compare the same settled interval on both instruments. Log failures, don't replace them with silent retries.
5. Plot aligned maps of VNA |Γ|, Alpha reverse/forward power ratio and tuner raw `matchQuality`; overlay A/B, accepted states and minima. Compare rankings, not the numerical scales. Repeat anchors with a different measured jumper **between Alpha and tuner**. Account for jumper loss/mismatch and changes in incident power. A rotating discrepancy implicates the upstream measurement path; it doesn't by itself isolate an instrument. Check power dependence: a small-signal VNA sweep is not a powered reference.

## Separate response from directionality

- **Detector response:** VNA-check the best direct 50 Ω termination without DTS-6. In bypass sweep forward, then physically reverse the tuner and sweep again within verified channel limits. Use settled ADC reference switching, measured RF-off zeros, ascending and descending powers, both channels on every point. Start at 14 MHz, then repeat across bands and specimens. Establish reference uncertainty, noise floor, clipping and drift before fitting.
- Sample densely around normal tuning power and the reverse acceptance boundary (at 10 W, SWR 1.1/1.2/1.3/1.5 ≈ 23/83/170/400 mW). Use a characterized attenuator or lower-power source if needed; account for attenuation **after** the reference meter if used there. Mark unresolved ranges rather than inventing data. Compare shipped curves with monotonic piecewise fits in amplitude and power on independent sweeps. Test on actual reflections in normal orientation too.
- **Bridge response:** use the relay network and three loads to select measured S11 points near SWR 1.05, 1.1, 1.2, 1.3, 1.5, 2 and 3 at up to 12 angles each. Keep actual complex coordinates, coverage gaps and uncertainty, especially near zero. Replay screened points at comparable incident power. After detector linearization test whether residuals at fixed |Γ| vary reproducibly with phase. Compare a magnitude-only model with complex leakage in both channels, allowing for the transform between connector and bridge planes. Validate on held-out angles, loads and drive levels. Treat fitted leakage as effective, not a component diagnosis.

## Decide what matters in the product

Archive raw time-ordered samples, rejected readings, calibration and wiring records, specimen, firmware, relay readbacks, frequency, power, timestamps and settling windows in TunerLab alongside the earlier run. Keep fitting and evaluation reproducible. Hold out whole sweeps, load families and eventually boards, not adjacent samples from the same average.

Feed measured behavior and a separately labeled sensitivity sweep (ideal, 40/30/25/20/15/10 dB directivity, varied leakage phase) into the [simulator](../../sim/bench.c). Compare broad synthetic loads with measured antenna populations when available. Grade [directional search](directional-search.md) against independent network truth: pairwise reversals beyond measurement uncertainty, false accepts/rejects at 1.5, final actual SWR ≤1.5 and ≤2, relay cost, and good states visited but discarded. Report power errors separately; don't infer protection margins from low-power tuning trials.

Bring back the three maps and uncertainty first. If the minima agree, prioritize response and thresholds. If they separate, quantify the customer impact before choosing among bridge balance, search/acceptance changes or leaving ranking alone. If references disagree beyond uncertainty, resolve the fixture or power dependence before assigning blame. Two rectified readings alone need not admit a unique phase correction.
