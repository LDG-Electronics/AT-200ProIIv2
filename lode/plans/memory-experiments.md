---
type: plan
status: idea
summary: Replay operating histories to compare what each antenna remembers, where it stores it, and what a second TUNE press does after a miss.
keywords: [memory, flash, recall, failure, retry, simulator, SWR landscape]
---
# What should the 200 remember?

**Can pressing TUNE again solve a problem the first press missed?** Daelon proposed remembering a failed tune. The best reason to do it is to let the second press try something different. A failure says which search didn't work, not that the antenna can't be matched.

Compare policies in the simulator before choosing a firmware change. No new flash layout, panel behavior, stress policy or release dependency is agreed. Start with the second press; don't build a general storage framework to run that experiment.

## Control: current firmware behavior

Pin the control revision and seeds with the results. Starting reference `f979e0e`:

- Each antenna has its own [3,500 fixed frequency buckets](../../src/tuning/memory_map.c). A [four-byte record](../../src/tuning/tuning_memories.c) contains the relay word and measured kHz. The stored frequency must map back to the slot. Neither slot zero nor a bypass solution means empty.
- [Memory tune](../../src/tuning/tuning.c) tries the target slot and neighbors up to 20 slots each way, collecting at most nine records. It tests the candidates and remeasures the winner. The [request](../../src/events.c) falls back to full search on `noMemory`. Explicit full tune is a separate request. Log which path actually ran.
- A completed `badMatch` leaves the best relays in place but doesn't earn a frequency memory. That last physical setting can survive via the [EEPROM journal](../../src/flags.c). Don't mistake it for a flash hit. Successful full tunes and explicit manual stores write flash.
- The [bench](../../sim/bench.c) already has a two-port save/recall test. Its ordinary load sweep starts from bypass and calls `full_tune()` directly. Retain that independent-load experiment; it doesn't answer the history question.

## First experiment: two presses, one antenna

1. Use the [runner](../../sim/run.py) and [exhaustive oracle](../../sim/oracle.c) to select a reproducible first-pass miss with an attainable match under the same component limits. Start with the ideal detector. Keep a first-pass success and a load with no qualifying solution as controls. Save frequency, complex load, power, threshold and both Z landscapes. Use a **current** miss, not a dot already fixed by the hiloz change.
2. Start empty, issue a memory-tune request, unkey, then issue the same request again. Keep relays, port and memories between presses. Capture both walks, including recall, fallback and final verification. First demonstrate the repeated work in the control. Repeat with a DC cycle between presses to distinguish RAM, journal and flash.
3. For the experimental arm, remember only a completed, measured miss: port, kHz, best L/C/Z, final measured SWR, outcome and strategy tried. Model that information on the host first. Repeat with only a volatile last-miss record before paying for persistent failures. Don't evict a known good solution just to record a miss.
4. Remeasure the remembered candidate if eligible. If it now qualifies, accept by the usual final check. If its SWR is similar, try an offset coarse grid covering gaps in the first walk, retaining the remeasured incumbent. If materially different, try the ordinary search. Similar SWR at one point is evidence, not antenna identity. Sweep the tolerance and test different loads that agree at that point. A remembered failure must never veto another attempt.
5. Compare with both repeating the original search **and** running the alternate second pass without any stored result. Give each the same total probe allowance, counting verification and recall separately. Does the history help beyond simply spending more comparisons? Show the first recovered match and one regression or unresolved miss, with both walks overlaid on the SWR landscape.
6. Repeat on a held-out population with both detector models. Measure recovery among attainable misses, false successes and cost on unattainable loads. Try a diagonal or complementary sparse sequence next. Only then compare a cheaper first search plus specialized recovery against today's first search. Report the cost to operators who never press twice.

Never learn an antenna failure from no/lost RF, invalid frequency, a relay refusal, timeout, interrupted search or a recall miss alone. Replay [request rollback](../practices/tuning.md) across each path. Keep automatic rearming, explicit full tune and repeated human requests distinguishable; whether any should share retry state is open.

## Replay a simulated year

The algorithm changes the distribution of problems it has to solve. Easy cases earn memories and disappear from the full-search population. Hard cases keep coming back. **Compare policies on the same operator requests, not just the calls that reach `full_tune()`.**

- Generate ordered, seeded histories with a persistent impedance curve per antenna and state. Include time, port, frequency, power, threshold, request type and changes of conditions. Adjacent frequencies on one antenna must be related; independent Smith-chart samples are stress tests, not a VFO sweep. Keep the true load, change labels and oracle answers out of the firmware's inputs.
- Include a slow sweep and return, six favorite frequencies, a single-band operator, contest band hopping, a mobile or wet/dry antenna, two antennas alternating on one port, and replacement of an antenna. Exercise identical frequencies on both ports, manual stores after unkey, bypass, reboots, filled banks and interrupted writes. Plot cold start, steady use and adaptation after a change separately.
- First replay identical requests, including scheduled second presses. Separately model an operator who retries only after failure, or moves on. Pair those runs by operating goal and random seed; count extra presses as a cost. Don't assume every failure buys us a second try.
- Start with synthetic curves and label them. Add measured shack-end impedance sweeps when available; hold out whole antennas and histories, not random points from the same curve. Run ideal and calibration-derived detector models separately. Neither validates the physical network, relay stress or elapsed bench time.

## Change one thing at a time

| Question | Variants to compare against the control | What could go wrong? |
|---|---|---|
| Where does a record live? | Fixed buckets; a few interchangeable entries per neighborhood; fully associative nearest-kHz lookup; adaptive allocation by demand. Compare replacement by age, reuse and redundancy. | Hot bands crowd out occasional ones; scanning, indexing or updating recency costs more than another probe. |
| How many answers per frequency? | One winner vs several distinct relay words, ranked by distance and observed performance. | Alternating loads benefit; stale duplicates waste the nine probes. Test ranking separately from capacity. |
| How much spectrum does one answer cover? | Extend an interval on observed success; split on contradictions. Probe unsampled interior points and narrow resonances on return. | Successful endpoints don't prove the middle. Verify every proposed match. |
| Can we predict the next answer? | Interpolate physical L and C between same-Z neighbors, quantize to available components, then search locally. Try dropping predictable interior records. | Relay codes aren't uniform physical steps. A topology change or discontinuity can defeat interpolation. |
| What did the search learn? | Store local SWR slopes, valley direction or width from already visited neighbors. Compare with just the winner and with buying extra probes. | Missing neighbors and detector floor can masquerade as broad matches. Count the samples and bytes. |
| Can we remember the load instead? | Infer R and X with uncertainty from the measured probes and network model; interpolate, solve both topologies, quantize and verify. | A nonperfect match doesn't uniquely identify impedance. Test model error and loss; simulator truth is for scoring only. |
| How much history should a miss buy? | No memory, last miss in RAM, persistent best failed candidate, or strategy progress across several attempts. Compare expiration and replacement. | Stale failures, wear at favorite frequencies and repeated worst-case work. Never silently report success above threshold. |

## Budget, evidence and decisions

- Compare at **14,000 usable bytes per antenna** including persistent metadata, indexes, spare records and recovery costs. Report the actual [row-aligned footprint](../../src/tuning/nvm_table.c) separately (110 × 128 = 14,080 bytes per bank today). Also compare at equal record count to isolate information value from capacity. Price extra RAM, program flash, lookup reads and boot reconstruction on the K42; a host-only upper bound isn't a firmware candidate.
- Instrument the [flash model](../../sim/flash.c) for row erases, programmed bytes, hottest row and collateral loss under interruption. Preserve bank isolation and startup-code separation. Check empty, erased, torn and stale records. Count writes caused by bookkeeping as well as new solutions.
- Keep the current [frequency-dependent limits](../../src/tuning/tuning_utils.c) visible. At 19,999 and 20,000 kHz even the **same slot** can cross the L cutoff; 29,999 → 30,000 crosses the C cutoff via a neighbor. Include manually stored out-of-range answers. Record violations separately; compare a current-frequency eligibility filter before counting candidates, not a silent change to the control. Whether limits govern recall, manual operation or restoration is unresolved.
- Per history report verified recall rate, full searches per 100 requests, first- and second-press success, final measured vs modeled SWR, attainable misses, median/P95/P99 comparisons, relay publications and individual bit flips, and storage costs. Count across the entire request: each search resets its own counter. Show paired wins **and losses** by workload and port. Don't turn the simulation clock into milliseconds of user wait.
- Return with replayable inputs, one paired trace, the tradeoff table and a recommendation. Prefer lower median work without raising P99 or losing successful matches; surface tradeoffs rather than hiding them in a weighted score. Choose any firmware policy, format change, wear budget and bench validation with Daelon after seeing the results.
