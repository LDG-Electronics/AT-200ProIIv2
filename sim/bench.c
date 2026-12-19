// The firmware owns search, comparison, relay safety and final acceptance.
// Only the bench can see the load. Each case is a fresh full tune from bypass.
#include <assert.h>
#include <complex.h>
#include <math.h>
#include <string.h>
#include "flags.h"
#include "tuning.h"
#include "tuning_memories.h"
#include "nvm_table.h"
#include "curves.h"

// Keep both instrument paths in one binary. Redirect only these two definitions
// so the normal firmware callers can also be run against a perfect instrument.
#define measure_RF measure_adc
#define calculate_watts_and_swr calculate_adc
#include "rf_sensor.c"
#undef measure_RF
#undef calculate_watts_and_swr

extern uint16_t bands[];
extern uint8_t decode_frequency_to_band_index(uint16_t frequency);
void grade(double khz, double r, double x, int input_z, int max_l, int max_c, double out[8]);
_Static_assert(sizeof(relay_bits_t) == 2, "host must pack the relay word like XC8");
_Static_assert(sizeof(tuning_errors_t) == 1, "host must pack the error flags like XC8");
_Static_assert(MAX_INDUCTORS == 127 && MAX_CAPACITORS == 127, "AT-200 bank size changed");

system_flags_t systemFlags;
static system_time_t now;
static int khz, input_z, measured, trace, band;
static double complex load;
static double watts, foldback, omega, forward, reverse, actual, rho;
static double peak_coil, peak_current;
static unsigned fwd_mv, rev_mv, flips, publications, outside;
static relay_bits_t last;
static int slot;

system_time_t get_current_time(void) { return now; }
void delay_ms(system_time_t ms) { now += ms; }
void measure_frequency(void) {
    currentRF.frequency = khz;
    currentRF.frequencyFresh = khz > 0 && khz < UINT16_MAX;
    currentRF.lastFrequencyTime = now;
}
void RF_freq_init(void) {}
void adc_init(void) {}
void relay_driver_init(void) {}

static void observe_store(uint16_t index, relays_t relays) {
    slot = index;
    store_memory(index, relays);
}

// The Alpha reads incident watts in both sweeps (tuner reversed for rev.json).
// Interpolate mV against RF amplitude. Anchor at zero; extend the last segment
// above range. Mark every case relying on unmeasured nonzero powers.
static unsigned detector(double power, const double curve[][2], int n, unsigned flag) {
    double a = sqrt(power);
    if (a > 0 && (a < curve[1][0] || a > curve[n-1][0])) outside |= flag;
    int i = 1;
    while (i < n-1 && a > curve[i][0]) ++i;
    double t = (a - curve[i-1][0]) / (curve[i][0] - curve[i-1][0]);
    double mv = curve[i-1][1] + t * (curve[i][1] - curve[i-1][1]);
    return (unsigned)round(fmin(4995, fmax(0, mv)));
}

// AT-200 Pro II main board v1.0: K1–K7 short the coils at rest. K8 connects
// RFCAPS to IND8 at rest and to the transmitter when energized. K9–K15
// each ground a series pair (C91 and C92 are both 20 pF, hence 10 pF).
static const double uh[] = {0.11, 0.22, 0.39, 0.59, 1.25, 2.50, 5.00};
static double inductance_uh(unsigned code, double *largest) {
    double sum = 0;
    *largest = 0;
    for (int i = 0; i < 7; ++i) {
        if (code & (1 << i)) {
            sum += uh[i];
            *largest = uh[i];
        }
    }
    return sum;
}

static double capacitance_pf(unsigned code) { return 10 * code; }

static void settle(relay_bits_t bits) {
    double largest;
    double complex zl = I * omega * inductance_uh(bits.inds, &largest) * 1e-6;
    double complex yc = I * omega * capacitance_pf(bits.caps) * 1e-12;
    double complex branch = load + zl;
    double complex zin = bits.z == input_z ? 1.0 / (yc + 1.0 / branch)
                                          : zl + 1.0 / (yc + 1.0 / load);
    double complex gamma = (zin - 50.0) / (zin + 50.0);
    rho = fmin(1.0, cabs(gamma));
    // Rationalized SWR remains usable even at very high reflection.
    actual = pow(cabs(zin + 50.0) + cabs(zin - 50.0), 2) / (200 * creal(zin));
    // Optional toy foldback: fraction removed at full reflection, linear in Pr/Pf.
    forward = watts * (1.0 - foldback * rho * rho);
    reverse = forward * rho * rho;
    double vinc = sqrt(2 * 50 * forward);
    double amps = bits.z == input_z ? vinc * cabs((1.0 + gamma) / branch)
                                   : vinc * cabs(1.0 - gamma) / 50;
    peak_current = fmax(peak_current, amps);
    peak_coil = fmax(peak_coil, amps * omega * largest * 1e-6);
    if (measured) {
        fwd_mv = detector(forward, fwd[band], FWD_COUNT, 1);
        rev_mv = detector(reverse, rev[band], REV_COUNT, 2);
    } else {
        // wait_for_stable_RF polls the ADC even with the ideal instrument.
        fwd_mv = 1000;
        rev_mv = 0;
    }
}

void publish_relays(relay_bits_t bits) {
    flips += __builtin_popcount(last.bits ^ bits.bits);
    ++publications;
    last = bits;
    now += RELAY_COIL_DELAY;
    settle(bits);
    if (trace == 2) printf("@ %u %u %u %.12g %.9g %.9g %u %u\n", bits.inds, bits.caps,
                      bits.z, actual, forward, reverse, measured ? fwd_mv : 0, rev_mv);
}

uint16_t adc_read(uint8_t pin) {
    ++now; // monotone timeout clock, NOT a timing model
    return pin == ADC_FWD_PIN ? fwd_mv : rev_mv;
}

bool measure_RF(void) {
    if (measured) return measure_adc();
    currentRF.lastMeasurementTime = now;
    currentRF.forwardVolts = sqrt(forward);
    currentRF.reverseVolts = sqrt(reverse);
    currentRF.matchQuality = 4096 * rho;
    return true;
}

bool calculate_watts_and_swr(void) {
    if (measured) return calculate_adc();
    currentRF.lastCalculationTime = now;
    currentRF.forwardWatts = forward;
    currentRF.reverseWatts = reverse;
    currentRF.swr = actual;
    return true;
}

// Observe the calls, not just the relay driver: a refused attempt publishes
// nothing, and putting the winner back is a publication but not an attempt.
// The winner is local to this search (each initial Z probe starts fresh).
static struct {
    const char *function;
    unsigned word, winner;
} steps[1000];  // firmware timeout, including the refused last attempt

static match_t observe(const char *function, tuning_errors_t *errors, relays_t requested, match_t best) {
    unsigned before = publications, i = comparisonCount;
    match_t winner = compare_matches(errors, requested, best);
    if (trace) {
        assert(comparisonCount == i + 1 && i < sizeof steps / sizeof steps[0]);
        steps[i].function = function;
        // Two big-endian words per attempt: Z/L/C and one-based winner index.
        // Their high bits flag no publication and failed comparison respectively.
        steps[i].word = requested.z << 14 | requested.inds << 7 | requested.caps;
        if (publications == before) steps[i].word |= 0x8000;
        steps[i].winner = winner.attemptNumber | (errors->any ? 0x8000u : 0u);
    }
    return winner;
}

static void print_walk(void) {
    for (unsigned i = 0; i < comparisonCount; ++i) {
        if (!i || steps[i].function != steps[i-1].function)
            printf(" %s ", steps[i].function);
        printf("%04x%04x", steps[i].word, steps[i].winner);
    }
    putchar('\n');
}

// Only these two callers see the wrapper. Keep the firmware's implementation
// in tuning_utils.c untouched, including its tie breaker and interlocks.
#define compare_matches(...) observe(__func__, __VA_ARGS__)
#define LOG_LEVEL search_log_level
#include "tuning_search.c"
#undef LOG_LEVEL
#define LOG_LEVEL tune_log_level
#define store_memory observe_store
#include "tuning.c"
#undef store_memory
#undef LOG_LEVEL
#undef compare_matches

static const char *result(tuning_errors_t e) {
    if (e.noFreq) return "noFreq";
    if (e.noRF) return "noRF";
    if (e.lostRF) return "lostRF";
    if (e.badMatch) return "badMatch";
    if (e.relayError) return "relayError";
    if (e.noMemory) return "noMemory";
    if (e.timeout) return "timeout";
    return e.any ? "unknown" : "ok";
}

// Reset the radio and RAM between calls. Flash alone carries the solution.
static void tune_port(unsigned ant, double complex impedance, bool recall) {
    now = 1;
    RF_sensor_init();
    relays_init();
    systemFlags = (system_flags_t){.powerStatus = 1, .antenna = ant};
    last.bits = 0;
    last.ant = ant;
    load = impedance;
    settle(last);
    tuning_errors_t error = recall ? memory_tune() : full_tune();
    if (error.any) fprintf(stderr, "ANT%u %s: %s, SWR %.4f\n", 2-ant,
                           recall ? "recall" : "save", result(error), actual);
    assert(!error.any && actual < 1.5 && last.ant == ant);
    if (recall) assert(comparisonCount == 1);
}

// Fill both banks before reading either. Every slot and port gets a distinct
// relay word, including an all-zero bypass on ANT2 at slot zero.
static void test_all_slots(void) {
    for (unsigned pass = 0; pass < 2; ++pass) {
        for (unsigned ant = 0; ant < 2; ++ant) {
            systemFlags.antenna = ant;
            unsigned index = 0;
            for (unsigned freq = 1; freq < 55000; ++freq) {
                if (find_memory_slot(freq) != index) continue;
                relays_t expected = {.caps = index & 127, .inds = index >> 7,
                                     .z = ant, .ant = ant};
                if (!pass) {
                    currentRF.frequency = freq;
                    store_memory(index, expected);
                } else {
                    relays_t got;
                    assert(recall_memory(index, &got) && got.all == expected.all);
                    table_entry_t raw = nvm_table_read(ant, index);
                    assert((raw.contents[2] | (raw.contents[3] << 8)) == freq);
                }
                ++index;
            }
            assert(index == NUMBER_OF_TABLE_ENTRIES);
        }
    }

    relays_t got;
    assert(!recall_memory(NUMBER_OF_TABLE_ENTRIES, &got));
    assert(!recall_memory(INVALID_MEMORY_SLOT, &got));
    nvm_table_write(1, 0, nvm_table_read(1, 1));
    assert(!recall_memory(0, &got));  // valid frequency, wrong slot
    table_entry_t erased;
    memset(&erased, 0xff, sizeof erased);
    nvm_table_write(1, 0, erased);
    assert(!recall_memory(0, &got));
}

static void test_memory(void) {
    khz = 14200;
    band = decode_frequency_to_band_index(khz);
    omega = 2 * acos(-1.0) * 1000 * khz;
    watts = 10;
    input_z = 1;
    double complex ant1 = 31.723069 + 4.778947*I, ant2 = 30 - 40*I;
    for (measured = 0; measured <= 1; ++measured) {
        tune_port(1, ant1, false);
        tune_port(0, ant2, false);
        tune_port(1, ant1, true);
        tune_port(0, ant2, true);
        tune_port(0, 50, false);
        tune_port(0, 50, true);
        assert(!last.inds && !last.caps && !last.z);
        tune_port(1, ant1, true);
    }
}

int main(int argc, char **argv) {
    if (argc == 2 && !strcmp(argv[1], "--test-memory")) {
        test_memory();
        test_all_slots();
        return 0;
    }
    if (argc == 2 && !strcmp(argv[1], "--axes")) {
        double largest;
        for (unsigned code = 0; code <= MAX_INDUCTORS; ++code)
            printf("%.12g %.12g\n", inductance_uh(code, &largest), capacitance_pf(code));
        return 0;
    }
    double r, x;
    int threshold;
    while (scanf("%d%lf%lf%d%d%lf%lf%d%d", &khz, &r, &x, &input_z, &measured,
                 &watts, &foldback, &threshold, &trace) == 9) {
        assert(khz >= 1800 && khz <= 54000 && r > 0 && threshold >= 0 && threshold < SELECTABLE_SWR_THRESHOLDS);
        load = r + I * x;
        omega = 2 * acos(-1.0) * 1000 * khz;
        band = decode_frequency_to_band_index(khz);
        assert(band < NUM_OF_BANDS && bands[band] == curve_khz[band]);
        now = 1;
        RF_sensor_init();
        relays_init();
        systemFlags = (system_flags_t){.powerStatus = 1};
        swrThreshIndex = threshold;
        last.bits = 0;
        flips = publications = outside = 0;
        peak_current = peak_coil = 0;
        slot = -1;
        settle(last);
        double start = actual;
        tuning_errors_t error = full_tune();
        assert((slot >= 0) == !error.any);
        // Grade only AFTER the firmware has committed to its answer.
        double best[8];
        int max_l = calculate_max_inductor(khz), max_c = calculate_max_capacitor(khz);
        grade(khz, r, x, input_z, max_l, max_c, best);
        assert(best[0] <= actual * (1 + 1e-8));
        printf("%s %.9g %.15g %.15g %.9g %u %u %u %u %u %u %d %u %.9g %.9g %d %d",
               result(error), get_SWR_threshold(), start, actual, currentRF.swr,
               last.inds, last.caps, last.z, comparisonCount, flips, publications,
               slot, outside, peak_coil, peak_current, max_l, max_c);
        for (int i = 0; i < 8; ++i) printf(" %.15g", best[i]);
        if (trace) print_walk();
        else putchar('\n');
    }
    return ferror(stdin) || !feof(stdin);
}
