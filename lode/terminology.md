---
type: domain
summary: Terms whose everyday meanings hide tuner state distinctions.
keywords: [antenna, bypass, memory, slot]
---
## Terms

- **Selected antenna** — `systemFlags.antenna`: 0 means ANT2 (unenergized), 1 means ANT1. While off, the selection is what to restore, not the physical route.
- **Bypass** — zero capacitance and inductance on the selected port. A valid match, not a synonym for off or for an empty memory.
- **Current relays** — per-port settings retained in the EEPROM journal alongside each port's pre-bypass settings. Distinct from frequency-indexed flash memories.
- **Slot** — a frequency bucket numbered 0–3499 within one antenna's flash bank. Stored kHz must map back to that slot; zero is a valid slot number.
- **SWR landscape** — SWR across L and C relay codes for a load at one frequency and one Z position. The search walks it; the simulator can also enumerate it.
