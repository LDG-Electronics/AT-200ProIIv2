#ifndef _TUNING_MEMORIES_H_
#define _TUNING_MEMORIES_H_

#include "relays.h"
#include <stdint.h>

/* ************************************************************************** */

// setup
extern void tuning_memories_init(void);

/* ************************************************************************** */

// Slot zero is valid. Frequencies outside the map return INVALID_MEMORY_SLOT.
#define INVALID_MEMORY_SLOT UINT16_MAX
extern uint16_t find_memory_slot(uint16_t frequency);

// Recall
extern relays_t recall_memory(uint16_t slot);

// Store
extern void store_memory(uint16_t slot, relays_t relays);

#endif // _TUNING_MEMORIES_H_