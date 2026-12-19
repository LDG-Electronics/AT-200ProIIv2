#ifndef _NVM_TABLE_H_
#define _NVM_TABLE_H_

#include <stdint.h>

/* ************************************************************************** */

// The size, in bytes, of a single table entry
#define TABLE_ENTRY_SIZE 4

/*  table_entry_t is an intermediate data type used to prevent this module from
    having unnecessary dependencies on project specific code.

*/
typedef struct {
    uint8_t contents[TABLE_ENTRY_SIZE];
} table_entry_t;

// returns a correctly initialized table_entry_t object
extern table_entry_t new_table_entry(void);

// print a table_entry_t object
extern void print_table_entry(table_entry_t entry);

/* ************************************************************************** */

// this was determined by running print_all_frequency_groups()
#define NUMBER_OF_TABLE_ENTRIES 3500

// Slots are numbered from zero within each bank, excluding row padding.
extern void nvm_table_init(void);
extern table_entry_t nvm_table_read(uint8_t bank, uint16_t slot);
extern void nvm_table_write(uint8_t bank, uint16_t slot, table_entry_t newEntry);

#endif // _NVM_TABLE_H_