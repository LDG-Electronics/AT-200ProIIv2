#include "events.h"
#include "animations.h"
#include "display.h"
#include "flags.h"
#include "os/serial_port.h"
#include "os/system_time.h"
#include "peripherals/nonvolatile_memory.h"
#include "peripherals/pic_header.h"
#include "pins.h"
#include "relays.h"
#include "rf_sensor.h"
#include "tuning.h"
#include "tuning/tuning_memories.h"
#include "ui/ui_bargraphs.h"

/* ************************************************************************** */

#ifdef DEVELOPMENT
void capacitor_increment(void) {
    relays_t relays = read_current_relays();

    if (relays.caps < MAX_CAPACITORS) {
        relays.caps++;
        put_relays(relays);
    }
}

void capacitor_decrement(void) {
    relays_t relays = read_current_relays();

    if (relays.caps > MIN_CAPACITORS) {
        relays.caps--;
        put_relays(relays);
    }
}

void inductor_increment(void) {
    relays_t relays = read_current_relays();

    if (relays.inds < MAX_INDUCTORS) {
        relays.inds++;
        put_relays(relays);
    }
}

void inductor_decrement(void) {
    relays_t relays = read_current_relays();

    if (relays.inds > MIN_INDUCTORS) {
        relays.inds--;
        put_relays(relays);
    }
}

// Both development interfaces accept decimal relay codes. Check the whole
// value before narrowing it to a byte or attempting a hardware change.
bool parse_relay_code(const char *text, uint8_t maximum, uint8_t *code) {
    uint16_t value = 0;
    if (!*text) {
        return false;
    }
    while (*text) {
        if (*text < '0' || *text > '9') {
            return false;
        }
        value = value * 10 + (*text++ - '0');
        if (value > maximum) {
            return false;
        }
    }
    *code = (uint8_t)value;
    return true;
}
#endif

void set_bypass_on(void) {
    if (systemFlags.bypassStatus[systemFlags.antenna]) {
        return; // Preserve the setting we came from on repeated requests.
    }
    relays_t original = read_current_relays();

    if (put_relays(bypassRelays) == 0) {
        preBypassRelays[systemFlags.antenna] = original;
    }
}

void set_bypass_off(void) {
    if (!systemFlags.bypassStatus[systemFlags.antenna]) {
        return;
    }
    if (put_relays(preBypassRelays[systemFlags.antenna]) == -1) {
        // TODO: what do we do on relayerror?
    }
}

void toggle_bypass(void) {
    if (systemFlags.bypassStatus[systemFlags.antenna] == 1) {
        set_bypass_off();
    } else {
        set_bypass_on();
    }
}

/* -------------------------------------------------------------------------- */

void set_peak_mode(uint8_t value) { systemFlags.peakMode = value; }
void set_peak_on(void) { systemFlags.peakMode = 1; }
void set_peak_off(void) { systemFlags.peakMode = 0; }
void toggle_peak(void) { systemFlags.peakMode = !systemFlags.peakMode; }

/* -------------------------------------------------------------------------- */

void set_scale_mode(uint8_t value) { systemFlags.scaleMode = value; }
void set_scale_high(void) { systemFlags.scaleMode = 1; }
void set_scale_low(void) { systemFlags.scaleMode = 0; }
void toggle_scale(void) { systemFlags.scaleMode = !systemFlags.scaleMode; }

/* -------------------------------------------------------------------------- */

void set_auto_mode(uint8_t value) { systemFlags.autoMode = value; }
void set_auto_on(void) { systemFlags.autoMode = 1; }
void set_auto_off(void) { systemFlags.autoMode = 0; }
void toggle_auto(void) { systemFlags.autoMode = !systemFlags.autoMode; }

/* -------------------------------------------------------------------------- */

void set_hiloz(uint8_t value) {
    relays_t relays = read_current_relays();

    relays.z = value;

    if (put_relays(relays) == -1) {
        // TODO: what do we do on relayerror?
    }
}

void set_high_z(void) { set_hiloz(1); }
void set_low_z(void) { set_hiloz(0); }
void toggle_hiloz(void) { set_hiloz(!currentRelays[systemFlags.antenna].z); }

/* -------------------------------------------------------------------------- */

void set_antenna(uint8_t value) {
    uint8_t previous = systemFlags.antenna;
    if (value >= NUM_OF_ANTENNA_PORTS) {
        return;
    }
    systemFlags.antenna = value;
    if (put_relays(read_current_relays()) == -1) {
        systemFlags.antenna = previous;
    }
}

void set_antenna_one(void) { set_antenna(1); }
void set_antenna_two(void) { set_antenna(0); }
void toggle_antenna(void) { set_antenna(!systemFlags.antenna); }

/* -------------------------------------------------------------------------- */

void manual_store(void) {
    display_single_frame(&center_crawl[0], 0);
    delay_ms(250);

    uint16_t slot = find_memory_slot(currentRF.frequency);
    if (slot != INVALID_MEMORY_SLOT) {
        relays_t relays = read_current_relays();
        store_memory(slot, relays);
        play_animation(&center_crawl[0]);
        return;
    }

    repeat_animation(&blink_both_bars, 2);
}

/* -------------------------------------------------------------------------- */

bool set_power_on(void) {
    systemFlags.powerStatus = 1;

    if (put_relays(currentRelays[systemFlags.antenna]) == -1) {
        // if relayerror, restore changes
        systemFlags.powerStatus = 0;
        return false;
    }

    return true;
}

bool set_power_off(void) {
    // Power off physically bypasses ANT2 (index 0), regardless of the selected
    // antenna. Preserve the bank and bypass flag that put_relays() updates.
    // A panel request starts on; startup can already be off.
    uint8_t previousPower = systemFlags.powerStatus;
    uint8_t selected = systemFlags.antenna;
    relays_t ant2Relays = currentRelays[0];
    uint8_t ant2Bypass = systemFlags.bypassStatus[0];

    systemFlags.powerStatus = 0;
    systemFlags.antenna = 0;
    bool success = put_relays(bypassRelays) != -1;
    systemFlags.antenna = selected;

    if (!success) {
        systemFlags.powerStatus = previousPower;
        return false;
    }

    currentRelays[0] = ant2Relays;
    systemFlags.bypassStatus[0] = ant2Bypass;
    return true;
}

/* -------------------------------------------------------------------------- */

static void finish_tune(tuning_errors_t errors, relays_t original) {
    disable_bargraph_updates();
    skip_next_peak_decay();
    set_RADIO_CMD_PIN(0);

    // A completed search owns its best match, even above threshold. An
    // interrupted one mustn't leave a trial setting for save_flags().
    if (errors.any && !errors.badMatch && read_current_relays().all != original.all) {
        if (put_relays(original) == -1) {
            // The interlock wins. Report the refusal, not the earlier error.
            errors = no_errors();
            errors.relayError = 1;
        }
    }
    tuning_followup_animation(errors);
}

void request_memory_tune(void) {
    // One snapshot covers recall and any subsequent full search.
    relays_t original = read_current_relays();

    // key the radio
    set_RADIO_CMD_PIN(1);

    enable_bargraph_updates();

    // first, attempt to recall an appropriate memory from storage
    tuning_errors_t errors = memory_tune();

    // if we didn't find a good memory, but nothing else went wrong, then start
    // from scratch with a full tune
    if (errors.noMemory == 1) {
        errors = full_tune();
    }

    finish_tune(errors, original);
}

void request_full_tune(void) {
    relays_t original = read_current_relays();
    set_RADIO_CMD_PIN(1);
    enable_bargraph_updates();

    tuning_errors_t errors = full_tune();
    finish_tune(errors, original);
}