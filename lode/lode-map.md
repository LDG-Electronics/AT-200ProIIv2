---
type: domain
summary: Where to start for panel, tuning, persistence, simulator and build questions.
keywords: [navigation, tuning, build, simulator]
---
# AT-200ProII map

- [Orientation](summary.md) · [Terms](terminology.md) · [Practices](practices/lode-map.md) · [Panel power and low-power plan](plans/power.md).
- [Porting the 200 review fixes](tuner-ports.md): application checklist for the 600, 1000 and related tuners, including hardware exceptions and regression tests.
- Startup and panel: [system.c](../src/system.c) → [main loop](../src/ui/ui.c) → button handlers in `src/ui/`. The call stack holds the UI state; [idle block](../src/ui/ui_idle_block.c) services periodic work during waits. [Events](../src/events.c) own panel actions.
- RF: [frequency counter](../src/rf_freq.c), [sensor](../src/rf_sensor.c), [calibration](../src/calibration.c). Raw sweeps in `calibration/` also feed the simulated detector. [Bruene calibration experiment](plans/bruene-calibration.md): port 3 replay, detector response and bridge directivity. [RF dropout and comparison](plans/rf-dropout.md): rolling samples, incumbent voting, USB speech and Yaesu foldback.
- Search: [full and memory tunes](../src/tuning/tuning.c), [search shapes](../src/tuning/tuning_search.c), [comparison](../src/tuning/tuning_utils.c), [relay interlock and state](../src/relays.c), [physical output](../src/relay_driver.c). [Directional search experiment](plans/directional-search.md): steer from ray and arc readings within a fixed probe budget.
- Persistence: [EEPROM journal](../src/flags.c) vs [frequency map](../src/tuning/memory_map.c) → [match encoding](../src/tuning/tuning_memories.c) → [flash banks](../src/tuning/nvm_table.c). [Memory experiments](plans/memory-experiments.md): second presses, storage policies and operating histories.
- `sim/`: [runner](../sim/run.py), [firmware bench](../sim/bench.c), [flash model](../sim/flash.c), [exhaustive oracle](../sim/oracle.c), [viewer](../sim/chart.html). Run `python -m unittest sim.test_oracle` separately from `make test`.
- Build: `make compile` (development) and `make release` (production). [Project](../project.yaml), [pin assignments](../pinmap.py), [Cog inputs](../cogfiles.txt). Shared repositories: [toolchain](../toolchain/lode/lode-map.md), [OS](../src/os/lode/lode-map.md), [peripherals](../src/peripherals/lode/lode-map.md).
- K42 datasheet DS40001919G and errata: `P:/library/datasheets/pic18f26k42/` on Daedalus. `DaelonSuzuka/library` tracks `extracted/`, `extracted-errata/` and `registers.json`. For diagrams use the local PDFs; restore them from `mbp2:~/projects/library/datasheets/pic18f26k42/` with Git's OpenSSH if missing.
- New ordinary-looking terms go in [terminology](terminology.md); new high-impact traps in [critical practices](practices/critical.md). `tmp/` is ignored scratch space.
