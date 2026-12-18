#include "flags.h"
#include "os/logging.h"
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

    EEPROM has a limited lifespan. The PIC18FXXK42 datasheet lists EEPROM write
    endurance as 100k erase/write cycles. In order to lengthen product lifespan,
    we're using a simple rotating wear-leveling technique. There are 20 'slots'
    allocated in EEPROM, and instead of updating a single record at a single
    EEPROM location, we iterate through the record slots. This spreads out the
    erase cycles across a larger number of EEPROM cells, therefore making each
    cell last longer.

    The first byte holds the SWR threshold index. Its high bit counts laps
    around the EEPROM, modulo two. Here's what that bit looks like after
    23 saves (pretend there are only 8 slots):

        0 0 0 0 0 0 0 1
                    ^ newest

    Start at slot zero and stop at the first different lap or unused slot.
    The last slot we passed is the newest. If we make it all the way to the
    end, the next save wraps to slot zero and flips the lap bit.

    Write the first byte LAST. Until then the slot still looks unused (0xff)
    or one lap behind, so we never have to invalidate the previous record.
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
/*  flag_record_fields_t

    This is kind of a hot mess, but there's a good reason. Manually counting
    struct sizes is generally a bad idea. Struct size is not always obvious, and
    a defined literal is always at risk of falling out-of-sync with the struct
    definition.

    Instead, FLAG_RECORD_SIZE is determined with the sizeof() operator. Using
    sizeof() causes a bit of a chicken-and-egg problem, because the value needs
    to be used INSIDE the flag_record_t struct, whose definition can't be known
    until FLAG_RECORD_SIZE is defined.

    The workaround is to define the actual fields in flag_record_fields_t, and
    then add that to flag_record_t as an anonymous member. This is apparently
    gross and non-portable, but it lets me use sizeof().
*/
typedef struct {
    uint8_t threshIndex;
    system_flag_bits_t flagBits;
    relay_bits_t relayBits[NUM_OF_ANTENNA_PORTS * 2];
} flag_record_fields_t;

/*  flag_record_t is syntactic sugar used to streamline the saving and restoring
    of general system status to/from EEPROM.

    The array[] member is a trick to gain bytewise access to the entire struct,
    so we can iterate through it as we read or write one byte of EEPROM at a
    time.
*/
#define FLAG_RECORD_SIZE (uint8_t)sizeof(flag_record_fields_t)
typedef union {
    flag_record_fields_t fields;
    uint8_t array[FLAG_RECORD_SIZE];
} flag_record_t;

/*  K42 series PICs will either have 256 or 1024 bytes of EEPROM, but we're
    probably using one with 1024.

    Therefore if(!) FLAG_RECORD_SIZE is 10, 20 record slots will consume 200
    bytes of EEPROM.
*/
#define NUMBER_OF_RECORD_SLOTS 20

/* ************************************************************************** */

void flags_init(void) {
    nonvolatile_memory_init();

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

#define NO_VALID_RECORD -1
#define LAST_RECORD_ADDRESS ((NUMBER_OF_RECORD_SLOTS - 1) * FLAG_RECORD_SIZE)
#define LAP_BIT 0x80
#define THRESHOLD_MASK 0x7f

static bool valid_header(uint8_t header) {
    return (header & THRESHOLD_MASK) < SELECTABLE_SWR_THRESHOLDS;
}

int16_t find_current_record(void) {
    uint8_t first = internal_eeprom_read(0);
    if (!valid_header(first)) {
        // Blank EEPROM, or we lost power writing the header at wraparound.
        if (valid_header(internal_eeprom_read(LAST_RECORD_ADDRESS))) {
            return LAST_RECORD_ADDRESS;
        }
        return NO_VALID_RECORD;
    }

    uint8_t lap = first & LAP_BIT;
    for (uint16_t address = FLAG_RECORD_SIZE; address <= LAST_RECORD_ADDRESS; address += FLAG_RECORD_SIZE) {
        uint8_t header = internal_eeprom_read(address);
        if (!valid_header(header) || (header & LAP_BIT) != lap) {
            return address - FLAG_RECORD_SIZE;
        }
    }
    return LAST_RECORD_ADDRESS;
}

/* ************************************************************************** */

// reads EEPROM at the given address and returns a populated record
flag_record_t read_record(uint16_t address) {
    flag_record_t record;

    // The lap bit isn't part of the settings we restore or compare.
    record.array[0] = internal_eeprom_read(address) & THRESHOLD_MASK;

    // remaining elements can be read directly
    for (uint8_t i = 1; i < FLAG_RECORD_SIZE; i++) {
        record.array[i] = (internal_eeprom_read(address + i));
    }

    return record;
}

// copy record fields back to their homes in the system
void unpack_record_to_system(flag_record_t *record) {
    // these fields can be read directly
    swrThreshIndex = record->fields.threshIndex;
    unpack_system_flags(record->fields.flagBits);

    // these fields need to be unpacked
    currentRelays[0] = unpack_relays(record->fields.relayBits[0]);
    currentRelays[1] = unpack_relays(record->fields.relayBits[1]);
    preBypassRelays[0] = unpack_relays(record->fields.relayBits[2]);
    preBypassRelays[1] = unpack_relays(record->fields.relayBits[3]);
}

// restore most recently saved system settings from EEPROM
void load_flags(void) {
    LOG_TRACE({ println("load_flags"); });

    int16_t address = find_current_record();

    if (address != NO_VALID_RECORD) {
        LOG_INFO({ printf("found valid records at: %d\r\n", address); });

        flag_record_t existingRecord = read_record(address);
        unpack_record_to_system(&existingRecord);

    } else {
        LOG_INFO({ println("no valid record"); });
    }
}

/* -------------------------------------------------------------------------- */

void write_record(flag_record_t *record, uint16_t address, uint8_t lap) {
    for (uint8_t i = 1; i < FLAG_RECORD_SIZE; i++) {
        internal_eeprom_write(address + i, record->array[i]);
    }

    // Commit only after the entire payload is in place.
    internal_eeprom_write(address, record->fields.threshIndex | lap);
}

// assemble a record from various system status variables
flag_record_t pack_system_to_record(void) {
    flag_record_t record;

    record.fields.threshIndex = swrThreshIndex;
    record.fields.flagBits = pack_system_flags();

    // these fields need to be packed
    record.fields.relayBits[0] = pack_relays(currentRelays[0]);
    record.fields.relayBits[1] = pack_relays(currentRelays[1]);
    record.fields.relayBits[2] = pack_relays(preBypassRelays[0]);
    record.fields.relayBits[3] = pack_relays(preBypassRelays[1]);

    return record;
}

// save current system settings to EEPROM
void save_flags(void) {
    LOG_TRACE({ println("save_flags"); });

    flag_record_t newRecord = pack_system_to_record();
    int16_t address = find_current_record();
    uint8_t lap = 0;

    if (address == NO_VALID_RECORD) {
        address = 0;
    } else {
        flag_record_t existingRecord = read_record(address);
        uint8_t i = 0;
        while (i < FLAG_RECORD_SIZE && existingRecord.array[i] == newRecord.array[i]) {
            i++;
        }
        if (i == FLAG_RECORD_SIZE) {
            LOG_INFO({ println("new record matched existing record"); });
            return;
        }

        lap = internal_eeprom_read(address) & LAP_BIT;
        if (address == LAST_RECORD_ADDRESS) {
            address = 0;
            lap ^= LAP_BIT;
        } else {
            address += FLAG_RECORD_SIZE;
        }
    }

    LOG_INFO({ printf("saving record at: %d\r\n", address); });
    write_record(&newRecord, address, lap);
}