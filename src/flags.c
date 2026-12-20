#include "flags.h"
#include "os/logging.h"
#include "os/records.h"
#include "peripherals/nonvolatile_memory.h"
#include "relay_driver.h"
#include "relays.h"
#include "rf_sensor.h"
static uint8_t LOG_LEVEL = L_SILENT;

/* ************************************************************************** */
//! READ THIS BEFORE TRYING TO UNDERSTAND THIS FILE
/*  Flag Manager theory of operation:

    The system has a handful of centrally managed systemFlags to keep track of
    the state of the unit. Yes, systemFlags is a global variable.

    The contents of these flags needs to persist across power loss. The best way
    to do this is storing flags in EEPROM. While we're at it, there are several
    other system settings that should also be stored in EEPROM.

    We need to store:
    SWR Threshold Index, from RF_sensor.h
    systemFlags, from flags.h
    currentRelays and preBypassRelays, from relays.h

    The collection of all of these fields is called a 'record'. There's a record
    data type, flag_record_t, that will assist us in saving/restoring these
    variables.

    The first byte is the SWR threshold index. The records library borrows
    its high bit to count laps. Allocate this record first: the twenty
    ten-byte slots occupy EEPROM offsets 0 through 199.
*/
//! SERIOUSLY, READ THIS FIRST

system_flags_t systemFlags;

/* -------------------------------------------------------------------------- */
/*  system_flag_bits_t is a data used to pack the full sized system flags into
    a form that's efficient to store in EEPROM

*/
typedef struct {
    unsigned ant1Bypass : 1;
    unsigned ant2Bypass : 1;
    unsigned antenna : 1;
    unsigned autoMode : 1;
    unsigned peakMode : 1;
    unsigned scaleMode : 1;
    unsigned powerStatus : 1;
    unsigned reserved : 1;
} system_flag_bits_t;

system_flag_bits_t pack_system_flags(void) {
    system_flag_bits_t flagBits;

    flagBits.ant1Bypass = systemFlags.bypassStatus[0];
    flagBits.ant2Bypass = systemFlags.bypassStatus[1];
    flagBits.antenna = systemFlags.antenna;
    flagBits.autoMode = systemFlags.autoMode;
    flagBits.peakMode = systemFlags.peakMode;
    flagBits.scaleMode = systemFlags.scaleMode;
    flagBits.powerStatus = systemFlags.powerStatus;
    flagBits.reserved = 0; // save_flags() compares the entire byte

    return flagBits;
}

void unpack_system_flags(system_flag_bits_t flagBits) {
    systemFlags.bypassStatus[0] = flagBits.ant1Bypass;
    systemFlags.bypassStatus[1] = flagBits.ant2Bypass;
    systemFlags.antenna = flagBits.antenna;
    systemFlags.autoMode = flagBits.autoMode;
    systemFlags.peakMode = flagBits.peakMode;
    systemFlags.scaleMode = flagBits.scaleMode;
    systemFlags.powerStatus = flagBits.powerStatus;
}

/* ************************************************************************** */
typedef struct {
    uint8_t threshIndex;
    system_flag_bits_t flagBits;
    relay_bits_t relayBits[NUM_OF_ANTENNA_PORTS * 2];
} flag_record_t;

static record_t flagsRecord;

void flags_init(void) {
    nonvolatile_memory_init();
    record_init(&flagsRecord, sizeof(flag_record_t), 20, SELECTABLE_SWR_THRESHOLDS - 1);

    // populate systemFlags with default values
    systemFlags.bypassStatus[0] = 1; // default is bypass
    systemFlags.bypassStatus[1] = 1; // default is bypass
    systemFlags.antenna = 0;         // default is Ant 2
    systemFlags.autoMode = 0;        // default is semi mode
    systemFlags.peakMode = 0;        // default is NOT peak mode
    systemFlags.scaleMode = 1;       // default is 1, full scale
    systemFlags.powerStatus = 1;     // default is 1

    swrThreshIndex = 0;

    log_register();
}

/* ************************************************************************** */

// copy record fields back to their homes in the system
void unpack_record_to_system(flag_record_t *record) {
    // these fields can be read directly
    swrThreshIndex = record->threshIndex;
    unpack_system_flags(record->flagBits);

    // these fields need to be unpacked
    currentRelays[0] = unpack_relays(record->relayBits[0]);
    currentRelays[1] = unpack_relays(record->relayBits[1]);
    preBypassRelays[0] = unpack_relays(record->relayBits[2]);
    preBypassRelays[1] = unpack_relays(record->relayBits[3]);
}

void load_flags(void) {
    LOG_TRACE({ println("load_flags"); });
    flag_record_t record;
    if (load_record(&flagsRecord, &record))
        unpack_record_to_system(&record);
}

/* -------------------------------------------------------------------------- */

// assemble a record from various system status variables
flag_record_t pack_system_to_record(void) {
    flag_record_t record;

    record.threshIndex = swrThreshIndex;
    record.flagBits = pack_system_flags();

    // these fields need to be packed
    record.relayBits[0] = pack_relays(currentRelays[0]);
    record.relayBits[1] = pack_relays(currentRelays[1]);
    record.relayBits[2] = pack_relays(preBypassRelays[0]);
    record.relayBits[3] = pack_relays(preBypassRelays[1]);

    return record;
}

void save_flags(void) {
    LOG_TRACE({ println("save_flags"); });
    flag_record_t record = pack_system_to_record();
    store_record(&flagsRecord, &record);
}
