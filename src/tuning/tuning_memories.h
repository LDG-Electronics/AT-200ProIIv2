#ifndef _TUNING_MEMORIES_H_
#define _TUNING_MEMORIES_H_

#include "memory_map.h"
#include "relays.h"
#include <stdbool.h>
#include <stdint.h>

/* ************************************************************************** */

// setup
extern void tuning_memories_init(void);

/* ************************************************************************** */

// Logged lookup; returns INVALID_MEMORY_SLOT for an unmapped frequency.
extern uint16_t find_memory_slot(uint16_t frequency);

// A saved bypass is valid even when all relay bits are zero.
extern bool recall_memory(uint16_t slot, relays_t *relays);

// Store
extern void store_memory(uint16_t slot, relays_t relays);

#endif // _TUNING_MEMORIES_H_