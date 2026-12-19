#include "tuning_memories.h"
#include "flags.h"
#include "nvm_table.h"
#include "rf_sensor.h"
#include "os/logging.h"
#include "relay_driver.h"
#include "relays.h"
static uint8_t LOG_LEVEL = L_SILENT;

/* ************************************************************************** */
// output: "(1800, 2000), 100 slots"
void print_frequency_group(const frequency_group_t *group) {
    printf("(%05u, %05u), %u slots", group->start, group->end, group->slots);
}

/* -------------------------------------------------------------------------- */

void print_all_frequency_groups(void) {
    uint16_t totalSlots = 0;

    println("---------------------------------------------------------------");
    println("## | (start freq -> end freq) | width     | slots | width/slot");
    println("---|--------------------------|-----------|-------|------------");

    for (uint8_t group = 0; group < NUMBER_OF_GROUPS; group++) {
        totalSlots += group_edges[group].slots;
        frequency_group_t tempGroup = group_edges[group];
        uint16_t groupWidth = tempGroup.end - tempGroup.start;

        printf("%02u", group);
        printf(" | (%05u KHz -> %05u KHz)", tempGroup.start, tempGroup.end);
        printf(" | %05u KHz", groupWidth);
        printf(" |  %u ", tempGroup.slots);
        printf(" | %2u KHz/slot", (groupWidth / tempGroup.slots));
        println("");
    }

    println("---------------------------------------------------------------");
    printf("totalSlots: %u\r\n", totalSlots);
    println("---------------------------------------------------------------");
}

/* print_all_frequency_groups() outputs:
---------------------------------------------------------------
## | (start freq -> end freq) | width     | slots | width/slot
---|--------------------------|-----------|-------|------------
00 | (00001 KHz -> 01600 KHz) | 01599 KHz |  200  |  7 KHz/slot
01 | (01600 KHz -> 02200 KHz) | 00600 KHz |  100  |  6 KHz/slot
02 | (02200 KHz -> 03300 KHz) | 01100 KHz |  200  |  5 KHz/slot
03 | (03300 KHz -> 04200 KHz) | 00900 KHz |  200  |  4 KHz/slot
04 | (04200 KHz -> 06800 KHz) | 02600 KHz |  200  | 13 KHz/slot
05 | (06800 KHz -> 07500 KHz) | 00700 KHz |  100  |  7 KHz/slot
06 | (07500 KHz -> 09810 KHz) | 02310 KHz |  200  | 11 KHz/slot
07 | (09810 KHz -> 10350 KHz) | 00540 KHz |  100  |  5 KHz/slot
08 | (10350 KHz -> 13800 KHz) | 03450 KHz |  200  | 17 KHz/slot
09 | (13800 KHz -> 14550 KHz) | 00750 KHz |  100  |  7 KHz/slot
10 | (14550 KHz -> 17868 KHz) | 03318 KHz |  200  | 16 KHz/slot
11 | (17868 KHz -> 18368 KHz) | 00500 KHz |  100  |  5 KHz/slot
12 | (18368 KHz -> 20800 KHz) | 02432 KHz |  200  | 12 KHz/slot
13 | (20800 KHz -> 21650 KHz) | 00850 KHz |  200  |  4 KHz/slot
14 | (21650 KHz -> 24690 KHz) | 03040 KHz |  200  | 15 KHz/slot
15 | (24690 KHz -> 25190 KHz) | 00500 KHz |  100  |  5 KHz/slot
16 | (25190 KHz -> 27800 KHz) | 02610 KHz |  200  | 13 KHz/slot
17 | (27800 KHz -> 29900 KHz) | 02100 KHz |  200  | 10 KHz/slot
18 | (29900 KHz -> 49800 KHz) | 19900 KHz |  200  | 99 KHz/slot
19 | (49800 KHz -> 54200 KHz) | 04400 KHz |  200  | 22 KHz/slot
20 | (54200 KHz -> 55000 KHz) | 00800 KHz |  100  |  8 KHz/slot
---------------------------------------------------------------
totalSlots: 3500
---------------------------------------------------------------
*/

/* ************************************************************************** */

// convert a frequency into a valid memory slot
uint16_t find_memory_slot(uint16_t frequency) {
    LOG_TRACE({ println("find_memory_slot"); });

    LOG_DEBUG({ printf("frequency: %u KHz\r\n", frequency); });
    uint16_t slot = memory_slot_for_khz(frequency);
    if (slot == INVALID_MEMORY_SLOT) {
        LOG_ERROR({ println("invalid frequency"); });
        return slot;
    }

    LOG_DEBUG({ printf("slot: %u\r\n", slot); });

    return slot;
}

/* ************************************************************************** */

void tuning_memories_init(void) {
    // initialize the persistent data structures used to store memories
    nvm_table_init();

    // print_all_frequency_groups();

    //
    log_register();
}

/* ************************************************************************** */

// The frequency must belong to this slot. This rejects both the initial
// 0000 and an erased FFFF without reserving a relay pattern for 'empty'.
bool recall_memory(uint16_t slot, relays_t *relays) {
    table_entry_t memory = nvm_table_read(systemFlags.antenna, slot);
    uint16_t frequency = memory.contents[2] | ((uint16_t)memory.contents[3] << 8);
    if (slot >= NUMBER_OF_TABLE_ENTRIES || memory_slot_for_khz(frequency) != slot) {
        return false;
    }

    relay_bits_t relayBits;
    relayBits.bot = memory.contents[0];
    relayBits.top = memory.contents[1];
    *relays = unpack_relays(relayBits);

    LOG_DEBUG({
        print_relays(*relays);
        printf(" recalled from: %u", slot);
        println("");
    });
    return true;
}

/* -------------------------------------------------------------------------- */

// Store
void store_memory(uint16_t slot, relays_t relays) {
    LOG_DEBUG({
        print_relays(relays);
        printf(" stored at: %u", slot);
        println("");
    });

    // Search candidates don't necessarily carry the selected antenna bit.
    // Use the same physical port for full tunes and front-panel saves.
    relays.ant = systemFlags.antenna;
    relay_bits_t relayBits = pack_relays(relays);
    table_entry_t memory;
    memory.contents[0] = relayBits.bot;
    memory.contents[1] = relayBits.top;
    memory.contents[2] = (uint8_t)currentRF.frequency;
    memory.contents[3] = (uint8_t)(currentRF.frequency >> 8);

    nvm_table_write(systemFlags.antenna, slot, memory);
}