---
type: domain
summary: AT-200ProII firmware and simulator entry point.
keywords: [AT-200ProII, K42, firmware]
---
# AT-200ProII

This is the K42 firmware revision for the existing AT-200ProII board. [project.yaml](../project.yaml) selects the PIC18F26K42 release build or the PIC18LF57K42 development build with shell. Product logic lives in `src/`; `sim/` runs the C search against modeled loads. Read the [map](lode-map.md) before exploring. The OS, peripheral drivers and toolchain are separately versioned submodules with their own Lodes.
