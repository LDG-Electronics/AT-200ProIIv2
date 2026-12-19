// Use the production address calculation and row rewrite. Only the PIC
// peripheral is simulated. Give the host array the PIC's row alignment.
#include <assert.h>
#include <stdint.h>
#define _18F26K42 1
#define _ROMSIZE 65536UL
#define _FLASH_ERASE_SIZE 128
#define __at(address) __attribute__((aligned(_FLASH_ERASE_SIZE)))
typedef uintptr_t uint24_t;
#include "nvm_table.c"

static uint8_t flash[sizeof nvmTable];

void nonvolatile_memory_init(void) {}

static size_t offset(NVM_address_t address) {
    size_t i = address - (uintptr_t)&nvmTable;
    assert(i < sizeof flash);
    return i;
}

static uint8_t *row(NVM_address_t address) {
    size_t start = offset(address) & FLASH_BLOCK_MASK;
    assert(start + FLASH_BUFFER_SIZE <= sizeof flash);
    return flash + start;
}

uint8_t flash_read_byte(NVM_address_t address) { return flash[offset(address)]; }

void flash_read_block(NVM_address_t address, uint8_t *buffer) {
    memcpy(buffer, row(address), FLASH_BUFFER_SIZE);
}

void flash_erase_block(NVM_address_t address) {
    memset(row(address), 0xff, FLASH_BUFFER_SIZE);
}

void flash_write_block(NVM_address_t address, uint8_t *buffer) {
    uint8_t *target = row(address);
    for (size_t i = 0; i < FLASH_BUFFER_SIZE; i++) target[i] &= buffer[i];
}
