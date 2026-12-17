#include "memory_map.h"
#include "nvm_table.h"
#include "check.h"

int main(void) {
    // In v2.0 the next group's width was used, aliasing these two frequencies.
    CHECK(memory_slot_for_khz(14200) == 1553);
    CHECK(memory_slot_for_khz(14750) == 1612);
    CHECK(memory_slot_for_khz(54816) == 3477);
    CHECK(INVALID_MEMORY_SLOT >= NUMBER_OF_TABLE_ENTRIES);
    CHECK(memory_slot_for_khz(0) == INVALID_MEMORY_SLOT);

    unsigned khz = 1;
    unsigned slot = 0;
    for (unsigned i = 0; i < NUMBER_OF_GROUPS; i++) {
        frequency_group_t group = group_edges[i];
        CHECK(group.start == khz);
        CHECK(group.end > group.start);
        CHECK(group.slots > 0);

        // Go backwards from the allocation: each slot covers up to (but not
        // including) the next fractional boundary, rounded up to whole kHz.
        unsigned width = group.end - group.start;
        for (unsigned n = 1; n <= group.slots; n++, slot++) {
            unsigned end = group.start + (width * n + group.slots - 1) / group.slots;
            CHECK(khz < end);
            CHECK(slot < NUMBER_OF_TABLE_ENTRIES);
            for (; khz < end; khz++) {
                unsigned got = memory_slot_for_khz(khz);
                if (got != slot) {
                    fprintf(stderr, "FAIL %u kHz: got slot %u, expected %u\n", khz, got, slot);
                    return 1;
                }
            }
        }
    }
    CHECK(slot == NUMBER_OF_TABLE_ENTRIES);
    CHECK(khz == 55000);
    for (; khz <= UINT16_MAX; khz++) {
        CHECK(memory_slot_for_khz(khz) == INVALID_MEMORY_SLOT);
    }
    printf("Memory map: all 65536 frequencies and %u slots passed\n", slot);
    return 0;
}
