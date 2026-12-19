---
type: domain
summary: Easy ways to change hardware or lose settings unintentionally.
keywords: [power, flash, submodules]
---
# Critical practices

- Use `set_power_off()` for off-state startup. `put_relays(bypassRelays)` substitutes the selected antenna and overwrites its restored settings. [Regression](power.md).
- Test interruptions through the [tune request](tuning.md), not just `full_tune()`. The request owns rollback across recall and fallback; every trial changes what idle will save.
- Keep each [flash bank](../../src/tuning/nvm_table.c) padded to whole erase rows. Inspect both XC8 maps and reset vectors after layout changes: the linker can put startup code in unreserved tail bytes.
- Publish shared fixes in the owning submodule first. Update only this product's pins; leave other products' checkouts and pins alone. [Ownership](../lode-map.md).
