#ifndef _MEMORY_MAP_H_
#define _MEMORY_MAP_H_

#include <stdint.h>

// Group boundaries in kHz: start inclusive, end exclusive.
typedef struct {
    uint16_t start;
    uint16_t end;
    uint8_t slots;
} frequency_group_t;

#define NUMBER_OF_GROUPS 21
extern const frequency_group_t group_edges[NUMBER_OF_GROUPS];

// Slot zero is valid. Frequencies outside the map return INVALID_MEMORY_SLOT.
#define INVALID_MEMORY_SLOT UINT16_MAX
extern uint16_t memory_slot_for_khz(uint16_t frequency);

#endif // _MEMORY_MAP_H_
