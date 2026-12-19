#include "nvm_table.h"
#include "relay_driver.h"
#include "os/logging.h"
#include "peripherals/nonvolatile_memory.h"
#include <stdbool.h>
#include <string.h>
static uint8_t LOG_LEVEL = L_SILENT;

/* ************************************************************************** */

// returns a correctly initialized table_entry_t object
table_entry_t new_table_entry(void) {
    table_entry_t entry;

    memset(&entry, 0, sizeof(table_entry_t));

    return entry;
}

void print_table_entry(table_entry_t entry) {
    for (uint8_t i = 0; i < sizeof(table_entry_t); i++) {
        printf("[%02x]", entry.contents[i]);
    }
}

// Pad EACH bank to whole erase rows. Otherwise a power cut during a write
// could erase part of the other antenna's bank or the startup code above us.
#define BANK_SIZE (NUMBER_OF_TABLE_ENTRIES * TABLE_ENTRY_SIZE)
#define BANK_STORAGE_SIZE ((BANK_SIZE + FLASH_ELEMENT_MASK) & FLASH_BLOCK_MASK)
#define TABLE_SIZE (NUM_OF_ANTENNA_PORTS * BANK_STORAGE_SIZE)
#define TABLE_LOCATION (_ROMSIZE - FLASH_ERASE_BLOCKSIZE - TABLE_SIZE)

#if FLASH_ERASE_BLOCKSIZE % TABLE_ENTRY_SIZE != 0
    #error "A tuning memory must not straddle two flash erase rows"
#endif
#if TABLE_LOCATION % FLASH_ERASE_BLOCKSIZE != 0 || BANK_STORAGE_SIZE % FLASH_ERASE_BLOCKSIZE != 0
    #error "Each tuning memory bank must occupy whole flash erase rows"
#endif

const table_entry_t nvmTable[NUM_OF_ANTENNA_PORTS][BANK_STORAGE_SIZE / TABLE_ENTRY_SIZE]
    __at(TABLE_LOCATION) = {};

/* ************************************************************************** */

#ifdef LOGGING_ENABLED
static void print_configuration_data(void) {
    println("");
    printf("TABLE_ENTRY_SIZE: %d\r\n", TABLE_ENTRY_SIZE);
    printf("NUMBER_OF_TABLE_ENTRIES: %d per bank\r\n", NUMBER_OF_TABLE_ENTRIES);
    printf("TABLE_SIZE: %lu\r\n", (unsigned long)TABLE_SIZE);
    printf("TABLE_LOCATION: %lu\r\n", (unsigned long)TABLE_LOCATION);

    printf("tableLocation: %lu\r\n", (unsigned long)&nvmTable[0][0]);
}
#endif

void nvm_table_init(void) {
    //
    nonvolatile_memory_init();

    // register with the logging subsystem
    log_register();

    //
    LOG_DEBUG({ print_configuration_data(); });
}

/* ************************************************************************** */

static NVM_address_t resolve_table_address(uint8_t bank, uint16_t slot) {
    LOG_TRACE({ println("resolve_table_address"); });

    NVM_address_t address = (NVM_address_t)&nvmTable[bank][slot];

    LOG_DEBUG({
        printf("bank: %u slot: %u ", bank, slot);
        print_nvm_address_ln(address);
        println("");
    });

    return address;
}

/* ************************************************************************** */

// Recall a table_entry_t object from the specified slot
table_entry_t nvm_table_read(uint8_t bank, uint16_t slot) {
    LOG_TRACE({ println("nvm_table_read"); });

    if (bank >= NUM_OF_ANTENNA_PORTS || slot >= NUMBER_OF_TABLE_ENTRIES) {
        return new_table_entry();
    }

    NVM_address_t address = resolve_table_address(bank, slot);
    table_entry_t entry = new_table_entry();

    // copy the contents of flash at <address> into the table_entry_t object
    for (uint8_t i = 0; i < TABLE_ENTRY_SIZE; i++) {
        entry.contents[i] = flash_read_byte(address + i);
    }

    LOG_INFO({
        print_nvm_address(address);
        print("entry: ");
        print_table_entry(entry);
        println("");
    });

    return entry;
}

/* -------------------------------------------------------------------------- */

// compare the two variables bit-by-bit, checking for 0->1 transitions
static bool must_erase(table_entry_t new, table_entry_t old) {
    // we have to compare every element of each entry
    for (uint8_t i = 0; i < TABLE_ENTRY_SIZE; i++) {
        // and every bit of each element
        for (uint8_t k = 0; k < 8; k++) {
            if (!(old.contents[i] & (1 << k)) && (new.contents[i] & (1 << k))) {
                return true;
            }
        }
    }
    return false;
}

// Store the provided entry object in the specified slot
void nvm_table_write(uint8_t bank, uint16_t slot, table_entry_t newEntry) {
    LOG_TRACE({ println("nvm_table_write"); });

    if (bank >= NUM_OF_ANTENNA_PORTS || slot >= NUMBER_OF_TABLE_ENTRIES) {
        return;
    }

    NVM_address_t address = resolve_table_address(bank, slot);

    // Pull out what's already at the specified address
    table_entry_t existingEntry = nvm_table_read(bank, slot);

    LOG_INFO({
        print_nvm_address(address);
        print("newEntry: ");
        print_table_entry(newEntry);
        print(" existingEntry: ");
        print_table_entry(existingEntry);
        println("");
    });

    bool entriesAreDifferent = false;

    // Make sure we aren't wasting an erase/write cycle
    for (uint8_t i = 0; i < TABLE_ENTRY_SIZE; i++) {
        if (newEntry.contents[i] != existingEntry.contents[i]) {
            entriesAreDifferent = true;
            break;
        }
    }

    if (!entriesAreDifferent) {
        LOG_INFO({ println("newEntry matches existingEntry"); });
        return;
    }

    // Fill the buffer with the current flash contents
    LOG_INFO({ println("Reading existing block"); });
    uint8_t buffer[FLASH_BUFFER_SIZE];
    flash_read_block(address, buffer);

    // identify which element in the array corresponds to our address
    uint8_t element = address & FLASH_ELEMENT_MASK;

    // update the buffer with our new data
    for (uint8_t i = 0; i < TABLE_ENTRY_SIZE; i++) {
        buffer[element + i] = newEntry.contents[i];
    }

    // erase, but only if necessary
    if (must_erase(newEntry, existingEntry)) {
        LOG_INFO({ println("Erasing block"); });
        flash_erase_block(address);
    }

    // finally, we can write our modified block back into flash
    LOG_INFO({ println("Writing new block"); });
    flash_write_block(address, buffer);
}