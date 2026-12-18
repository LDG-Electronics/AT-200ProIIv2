#include "calibration.h"
#include "check.h"
#include <math.h>
#include <stdlib.h>

// Independent of the firmware's interval search. Ties go to the higher band.
static unsigned nearest_band(int khz) {
    static const int bands[] = {
        1800, 3500, 7000, 10100, 14000, 18068, 21000, 24890, 28000, 50000,
    };
    if (khz == 0 || khz == UINT16_MAX) {
        return 4; // unknown frequency: nominal 20 m calibration
    }
    unsigned best = 0;
    for (unsigned i = 1; i < sizeof(bands) / sizeof(bands[0]); i++) {
        if (abs(khz - bands[i]) <= abs(khz - bands[best])) {
            best = i;
        }
    }
    return best;
}

static double watts(polynomial_t curve, double mv) {
    return (curve.A * mv + curve.B) * mv + curve.C;
}

int main(void) {
    CHECK(calculate_SWR_by_watts(0, 0) == 99.0f);
    CHECK(calculate_SWR_by_watts(0, 1) == 99.0f);
    CHECK(calculate_SWR_by_watts(1, 1) == 99.0f);
    CHECK(calculate_SWR_by_watts(0.5f, 0.6f) == 99.0f);
    CHECK(calculate_SWR_by_watts(10000, 9604) == 99.0f);
    CHECK(calculate_SWR_by_watts(10000, 9603) < 99.0f);
    CHECK(calculate_SWR_by_watts(4, 1) == 3.0f);
    CHECK(calculate_SWR_by_watts(1, 0) == 1.1f);

    // Six meters: subtracting 1 W from forward made this look like 1.214:1.
    CHECK(calculate_SWR_by_watts(correct_forward_power(220, 50101),
                                 correct_reverse_power(290, 50101)) == 99.0f);

    // v2.0 used the 20 m curve at 50 MHz, below the switching interlock.
    CHECK(fabs(correct_forward_power(3350, 50000) - 130.315) < 0.01);
    for (int khz = 0; khz <= UINT16_MAX; khz++) {
        unsigned band = nearest_band(khz);
        double forward = correct_forward_power(3350, khz);
        double reverse = correct_reverse_power(1000, khz);
        double want_f = watts(forwardCalibrationTable[band], 3350);
        double want_r = watts(reverseCalibrationTable[band], 1000);
        if (!(fabs(forward - want_f) < 0.001 && fabs(reverse - want_r) < 0.001)) {
            fprintf(stderr, "FAIL %d kHz: got %f/%f W, expected band %u (%f/%f W)\n",
                    khz, forward, reverse, band, want_f, want_r);
            return 1;
        }
    }
    puts("Forward and reverse calibration: all 65536 frequencies passed");
    return 0;
}
