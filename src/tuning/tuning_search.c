#include "tuning_search.h"
#include "os/logging.h"
#include "rf_sensor.h"
#include "tuning_utils.h"
static uint8_t LOG_LEVEL = L_SILENT;

/* ************************************************************************** */

void tuning_search_init(void) {
    //
    log_register();
}
/* ************************************************************************** */
/*  Tuning search shapes

*/

// TODO: maybe use a pointer to bestMatch instead of returning a match?

/*  inductor_sweep() draws a line (2 * width) + 1, centered on bestMatch

            o = location of bestMatch

    L   |
        |       ^   --
    a   |       |    | <w>
    x   |       o   -|
    i   |       |    | <w>
    s   |       v   --
        |_________________
            C axis
*/
match_t inductor_sweep(tuning_errors_t *errors, match_t bestMatch,
                       uint8_t width) {
    match_t match = bestMatch;
    // --------------------------------------------------
    // return early if there's already an error
    if (errors->any) {
        return match;
    }
    // --------------------------------------------------

    LOG_TRACE({ println("inductor_sweep"); });

    relays_t relays = bestMatch.relays;

    uint8_t maxInd = calculate_max_inductor(currentRF.frequency);
    if (relays.inds < maxInd - width) {
        maxInd = relays.inds + width;
    }
    uint8_t minInd = 0;
    if (relays.inds > width) {
        minInd = relays.inds - width;
    }

    // draw the line
    relays.inds = minInd;
    while (relays.inds < maxInd) {
        relays.inds++;

        match = compare_matches(errors, relays, match);
        if (errors->any) {
            return match;
        }
    }

    LOG_INFO({
        print_comparison_count();
        println("");
    });
    return match;
}

/*  capacitor_sweep() draws a line (2 * width) + 1, centered on bestMatch

            o = location of bestMatch

    L   |
        |    ___ ___
    a   |   |<w>|<w>|
    x   |
    i   |   <---o--->
    s   |
        |_________________
            C axis
*/
match_t capacitor_sweep(tuning_errors_t *errors, match_t bestMatch,
                        uint8_t width) {
    match_t match = bestMatch;
    // --------------------------------------------------
    // return early if there's already an error
    if (errors->any) {
        return match;
    }
    // --------------------------------------------------

    LOG_TRACE({ println("capacitor_sweep"); });

    relays_t relays = bestMatch.relays;

    uint8_t maxCap = calculate_max_capacitor(currentRF.frequency);
    if (relays.caps < maxCap - width) {
        maxCap = relays.caps + width;
    }
    uint8_t minCap = 0;
    if (relays.caps > width) {
        minCap = relays.caps - width;
    }

    // draw the line
    relays.caps = minCap;
    while (relays.caps < maxCap) {
        relays.caps++;

        match = compare_matches(errors, relays, match);
        if (errors->any) {
            return match;
        }
    }

    LOG_INFO({
        print_comparison_count();
        println("");
    });
    return match;
}

/* -------------------------------------------------------------------------- */

const uint8_t zSteps[] = {0,  1,  2,  4,  6,  9,  12,  16,  21,  27, 34,
                          42, 51, 61, 72, 84, 97, 111, 126, 127, 127};

/*  LC_zip() draws a diagonal line starting from the origin

    L   |         /
        |       /
    a   |     /
    x   |   /
    i   | /
    s   |___________
            C axis
*/
match_t LC_zip(tuning_errors_t *errors, relays_t relays, match_t bestMatch) {
    match_t match = bestMatch;
    // --------------------------------------------------
    // return early if there's already an error
    if (errors->any) {
        return match;
    }
    // --------------------------------------------------

    uint8_t maxCap = calculate_max_capacitor(currentRF.frequency);
    uint8_t maxInd = calculate_max_inductor(currentRF.frequency);

    uint8_t tryIndex = 0;
    while ((zSteps[tryIndex] < maxCap) && (zSteps[tryIndex] < maxInd)) {
        relays.caps = zSteps[tryIndex];
        relays.inds = zSteps[tryIndex];

        match = compare_matches(errors, relays, match);
        if (errors->any) {
            return match;
        }

        tryIndex += 2;
    }
    return match;
}

/*  L_zip() draws a vertical line starting from <caps>

    L   |   |
        |   |
    a   |   |
    x   |   |
    i   |   |
    s   |___________
            C axis
*/
match_t L_zip(tuning_errors_t *errors, relays_t relays, match_t bestMatch,
              uint8_t caps) {
    match_t match = bestMatch;
    // --------------------------------------------------
    // return early if there's already an error
    if (errors->any) {
        return match;
    }
    // --------------------------------------------------

    uint8_t tryIndex = 0;
    uint8_t maxInd = calculate_max_inductor(currentRF.frequency);

    relays.caps = caps;
    while (zSteps[tryIndex] < maxInd) {
        relays.inds = zSteps[tryIndex];

        match = compare_matches(errors, relays, match);
        if (errors->any) {
            return match;
        }

        tryIndex += 2;
    }
    return match;
}

/*  cast_ray() walks from origin in direction L:C. Distances are in
    relay codes along the longer axis. Round the other coordinate to
    the nearest code, always from origin (no accumulated rounding).
    A horizontal or vertical ray is fine. (0, 0) isn't a direction.
*/
typedef struct {
    uint8_t l, c;
    const uint8_t *steps;
    uint8_t count, stride;
} ray_t;

static match_t cast_ray(tuning_errors_t *errors, relays_t origin,
                        match_t bestMatch, const ray_t *ray) {
    // XC8 2.45 copies a returned parameter backwards over its own bytes.
    // Keep the accumulator outside the argument/return area.
    match_t match = bestMatch;
    uint8_t scale = ray->l > ray->c ? ray->l : ray->c;
    if (errors->any || !scale) {
        return match;
    }

    uint8_t maxL = calculate_max_inductor(currentRF.frequency);
    uint8_t maxC = calculate_max_capacitor(currentRF.frequency);
    relays_t relays = origin;
    uint8_t i;
    for (i = 0; i < ray->count; ++i) {
        uint16_t step = ray->steps[i * ray->stride];
        uint16_t l = origin.inds + (step * ray->l + scale / 2) / scale;
        uint16_t c = origin.caps + (step * ray->c + scale / 2) / scale;
        if (l > maxL || c > maxC) {
            break;
        }

        relays.inds = l;
        relays.caps = c;
        match = compare_matches(errors, relays, match);
        if (errors->any) {
            return match;
        }
    }
    return match;
}

/*  With L=0, moving the capacitors from one end of the coil bank to
    the other doesn't change the circuit. With C=0 there's nothing to
    move. Neither measurement tells us which Z to search.

    Probe both sides off-axis. Stagger the distances by taking even
    steps on one ray and odd steps on its neighbor. Use only the first
    15 points when the top two inductors are off limits.
*/
static const uint8_t openingSteps[] = {
    2,  3,  4,  5,  6,  7,  8,  10, 12, 14, 16, 19, 22,  26,  30,
    34, 39, 44, 49, 55, 61, 68, 75, 82, 90, 98, 107, 116, 123, 126
};
static const ray_t openingL = {3, 1, openingSteps,     15, 2};
static const ray_t openingC = {1, 3, openingSteps + 1, 15, 2};
static const ray_t shortOpeningC = {1, 3, openingSteps + 1, 7, 2};

// Give each side the same two rays and its own starting score.
static match_t test_z(tuning_errors_t *errors, uint8_t z) {
    match_t match = new_match();
    if (errors->any) {
        return match;
    }

    LOG_TRACE({ println("test_z"); });

    relays_t relays;
    relays.all = 0;
    relays.z = z;

    const ray_t *cRay = &openingC;
    if (calculate_max_inductor(currentRF.frequency) < MAX_INDUCTORS) {
        cRay = &shortOpeningC;
    }
    match = cast_ray(errors, relays, match, &openingL);
    match = cast_ray(errors, relays, match, cRay);

    LOG_INFO({
        print_comparison_count();
        println("");
    });

    return match;
}

/*  Fill the gaps between and outside the opening rays. The rejected
    side has to beat the incumbent. This time the axes are fair game:
    the first two outer probes round to (0,2) and (2,0).
*/
static const uint8_t retrySteps[] = {
    1,  2,  3,  5,  7,  9,  12, 16, 21,  26,
    32, 38, 46, 54, 64, 74, 85, 98, 111, 126
};
static const ray_t retryC = {1, 8, retrySteps + 1, 10, 2};
static const ray_t retryLC = {1, 1, retrySteps,    10, 2};
static const ray_t retryL = {8, 1, retrySteps + 1, 10, 2};
static const ray_t shortRetryC = {1, 8, retrySteps + 1, 5, 2};

match_t retry_other_z(tuning_errors_t *errors, match_t bestMatch) {
    match_t match = bestMatch;
    if (errors->any) {
        return match;
    }

    LOG_TRACE({ println("retry_other_z"); });

    relays_t relays;
    relays.all = 0;
    relays.z = !bestMatch.relays.z;

    // Between 20 and 30 MHz only the high-Z retry gets the long C ray.
    const ray_t *cRay = &retryC;
    if (!relays.z && calculate_max_inductor(currentRF.frequency) < MAX_INDUCTORS) {
        cRay = &shortRetryC;
    }
    match = cast_ray(errors, relays, match, cRay);
    match = cast_ray(errors, relays, match, &retryLC);
    match = cast_ray(errors, relays, match, &retryL);

    LOG_INFO({
        print_comparison_count();
        println("");
    });

    return match;
}

/*  Score each side independently before committing to a coarse grid.
    A tie goes to low Z, just as it does in select_best_match() below.
*/
match_t hiloz_tune(tuning_errors_t *errors) {
    LOG_TRACE({ println("hiloz_tune"); });

    match_t lozMatch = test_z(errors, 0);
    match_t hizMatch = test_z(errors, 1);

    // return early if there are any errors
    if (errors->any) {
        return new_match();
    }

    match_t bestMatch = select_best_match(hizMatch, lozMatch);

    LOG_DEBUG({ printf("z found: %d\r\n", bestMatch.relays.z); });

    return bestMatch;
}

/* -------------------------------------------------------------------------- */

const uint8_t coarseSteps[] = {0,  1,  2,  4,  6,  9,  12,  16,  21,  27, 34,
                               42, 51, 61, 72, 84, 97, 111, 126, 127, 127};

/*  coarse_tune() searches across the entire set of possible solutions

    It uses two nested loops to cycle through capacitors, move to the next
    inductor, then cycle through capacitors, repeating this pattern across the
    entire solution set.

    L   |
        |
    a   |
    x   |
    i   |
    s   |
        |_________________
            C axis
*/
match_t coarse_tune(tuning_errors_t *errors, match_t bestMatch,
                    float earlyExitThreshold) {
    match_t match = bestMatch;
    // --------------------------------------------------
    // return early if there's already an error
    if (errors->any) {
        return match;
    }
    // --------------------------------------------------

    LOG_TRACE({ println("coarse_tune"); });

    relays_t relays = bestMatch.relays;

    uint8_t maxInd = calculate_max_inductor(currentRF.frequency);
    uint8_t maxCap = calculate_max_capacitor(currentRF.frequency);

    uint8_t inductorIndex = 0;
    while (coarseSteps[inductorIndex] < maxInd) {
        relays.inds = coarseSteps[inductorIndex++];

        uint8_t capacitorIndex = 0;
        while (coarseSteps[capacitorIndex] < maxCap) {
            relays.caps = coarseSteps[capacitorIndex++];

            match = compare_matches(errors, relays, match);
            if (errors->any) {
                return match;
            }

            if (match.matchQuality <= earlyExitThreshold) {
                LOG_DEBUG({ println("early exit!"); });
                LOG_INFO({
                    print_comparison_count();
                    println("");
                });
                return match;
            }
        }
    }

    LOG_INFO({
        print_comparison_count();
        println("");
    });
    return match;
}