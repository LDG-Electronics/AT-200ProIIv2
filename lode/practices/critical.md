---
type: domain
summary: Easy ways to change hardware or lose settings unintentionally.
keywords: [power, flash, submodules]
---
# Critical practices

- Keep `check_hardware_reset_flags()` development-only in [startup](../../src/system.c). Disabling logging strips messages, not the [infinite traps](../../src/peripherals/src/reset.c).
- Keep relay CLOCK and STROBE low from `port_init()` through [driver init](../../src/relay_driver.c). U3/U9 (TPIC6B595) have outputs enabled. A rising clock and strobe can shift a retained word and publish it before the RF safety check. Only strobe after all 16 bits; the [panel](../../src/display.c) follows the same convention.
- Use `set_power_off()` for off-state startup. `put_relays(bypassRelays)` substitutes the selected antenna and overwrites its restored settings. [Regression](power.md).
- Return a local accumulator, not a by-value `match_t` parameter after other arguments, even on errors. XC8 2.45 copied 24 bytes backwards into the argument area six bytes below [cast_ray’s](../../src/tuning/tuning_search.c) input. Probe 16 inherited SWR and kHz as relay codes on the PIC; host simulations passed. Check `.as` descending `plusw2,plusw0` copies against `.map` addresses (unsafe when `0 < source − destination < 24`).
- Test interruptions through the [tune request](tuning.md), not just `full_tune()`. The request owns rollback across recall and fallback; every trial changes what idle will save.
- Keep `currentRF.frequency` after unkey for manual store, but don't trust it for switching without `frequencyFresh`. The [idle loop](../../src/ui/ui_idle_block.c) counts each confirmed new carrier; [relay requests](../../src/relays.c) can arrive earlier. [Two-carrier replay](tuning.md).
- Invalidate `frequencyFresh` before retrying after a [blocking relay warning](tuning.md). An entire unkey and band change can fit inside the animation.
- Allocate [flags](../../src/flags.c) first, unconditionally. The [OS records allocator](../../src/os/records.h) assigns addresses in startup order. The 20 ten-byte slots at EEPROM 0–199 use the SWR threshold's high bit for the lap; changing that layout reinterprets existing settings.
- Keep each [flash bank](../../src/tuning/nvm_table.c) padded to whole erase rows. Inspect both XC8 maps and reset vectors after layout changes: the linker can put startup code in unreserved tail bytes.
- Check both XC8 maps when adding a library. Even uncalled code can reserve RAM (`sh_records` kept a 50-byte local in release). Exclude whole unused modules in [profile skip rules](../../project.yaml); `USB_ENABLED` is on for development only. The default interposer is 18LF57K42 (ID 0x6CC0); bench ID 0x6B80 is 18F57K42. Match both build and programmer target, never bypass the ID check.
- For a stuck JUDI port, stop transmission, send `judi reset` on the independent UART2 shell and verify a fresh UART1 RF reply. This drops queued traffic and partial JSON, not relay state. [Handler](../../src/os/shell/shell_builtins.c) · [registration](../../src/system.c).
- Publish shared fixes in the owning submodule first. Update only this product's pins; leave other products' checkouts and pins alone. [Ownership](../lode-map.md).
