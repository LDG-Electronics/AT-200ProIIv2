---
type: plan
status: idea
summary: Can the shape of a ray or arc tell the AT-200 where to spend its next eight comparisons better than the winning point alone?
keywords: [HiLoZ, ray, arc, steering, gradient, Bruene, PIC18, fine tune]
---
# Steering from scalar measurements

Daelon's question: can a phase-blind tuner infer a useful direction in L/C relay codes from the measurements it already makes? The test is whether the tuner gets to an acceptable match sooner or more often. It needn't recover impedance. Start in simulation; no change to the product search, memory layout or calibration is implied.

## First experiment: same opening, next eight comparisons

1. Run the [AT-200 search](../../src/tuning/tuning_search.c) in the [host bench](../../sim/bench.c). Save a replayable trace through the opening: frequency, load, detector model, ordered (Z,L,C,quality), incumbent and physical relay state. Keep the hidden network response on the grading side. Split by load before picking rules; reserve fresh loads for confirmation.
2. Fork each unfinished tune at that exact point, holding Z fixed. Give each policy eight further measurements, including any recentering reads, repeats or slope probes. Record results at 1, 2, 4 and 8. Keep the incumbent throughout. Apply the same band limits and tie rules. Count actual bit changes separately from comparisons.
3. Controls: ordinary axis refinement from the winner **and** a fixed local pattern (±1 on each axis and four diagonals, skipping illegal points). The latter checks whether steering beats just looking around. The [product flow](../../src/tuning/tuning.c) goes through coarse search; keep that as a separate end-to-end control. Eight probes alone would truncate a wide axis sweep before it reaches the center.
4. First challenger: use the winner's immediate neighbors on its own ray. If bracketed, probe across the ray through the winner; if still improving at the outer endpoint, probe farther along it where legal. Alternate signs across the ray and try increasing offsets (1, 2, 4, 8 along the longer axis). Skip duplicates and fall back to the fixed pattern if the direction is unsupported. Compare against the same offsets always across and always along. Does reading the shape buy anything?

## Independent challengers

- **Local slope:** near the incumbent spend two of the eight probes on independent small displacements. Solve for downhill direction using the actual signed, rounded offsets and quality differences; try a short line in that direction. Compare with continuing the better of those two steps. Reject singular pairs, flat readings and illegal steps. The staggered 3:1 and 1:3 rays start at bypass; their full-length slopes are not local derivatives at a distant winner.
- **Angular subdivision:** probe between opening directions near the best radius. With only two rays, a bisector is a fixed third ray; test that first. Charge for a third sample before choosing which angular interval to split. Compare to a fixed fan at the same cost.
- **Arc following:** on the experimental arc opening only, use the last two same-Z arc minima to predict the next crossing. Compare with holding the angle fixed and with sampling the next arc normally. Test separately on identical arc prefixes. Never fit across Z. Check whether the minima jumped between valleys.

## Evidence and decision

- Start with ideal sensing, then simulated detector curves and the AT-200 bank model derived from TunerLab sweeps. Keep nominal and sweep-derived results separate. Vary complex bridge leakage as a sensitivity test, not a measured specification. On the 14 MHz port 3 bench replay the better Alpha result had the worse raw reverse/forward ratio. A perfect descent in indicated quality can still hurt the actual match.
- Report paired gains/losses in **accepted and actually below threshold**, false accepts, and true SWR of the detector-selected incumbent by band and starting SWR. Also report best true SWR visited for diagnosis only. Distinguish wrong direction from visiting a better setting and rejecting it. Inspect example L/C traces of both wins and regressions, especially on 6 m.
- For a winner, replace equal work in the full search; don't append eight free probes. Compare against product and the stronger experimental fine-first → resume coarse → restart from unused shape winners on failure. The latter is scratch work (local `build/ab200/host/trial.h` and `variant.h`, not tracked firmware); preserve a reproducible baseline before relying on it. Compare median and p99 probes, relay transitions and misses under the same total limit. Retain global best, cancellation and RF interlocks.
- Keep only bounded summaries on PIC: per-shape best relay word and quality, plus neighbor information required by the winning rule. First try to fit all persistent search scratch in 128 bytes of RAM, no EEPROM. Count scratch separately from call depth. Check signed arithmetic, quantization, boundary cases and host/PIC trace parity. Rebuild both XC8 targets and inspect maps and stack use; the observed 18F26K42 link had 0xA10 contiguous unused data addresses and only 0xACF contiguous code bytes. Neither is a budget guarantee.
- Bring back the simplest policy that wins on fresh loads without increasing false accepts or hiding a band regression. If fixed probes tie it, favor fixed probes. If the gain vanishes with imperfect sensing, investigate the bridge before adding search code. Decide on a low-power paired hardware replay before adopting a firmware change. See [request-level checks](../practices/tuning.md).
