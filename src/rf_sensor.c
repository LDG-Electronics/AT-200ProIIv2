#include "rf_sensor.h"
#include "calibration.h"
#include "os/logging.h"
#include "os/system_time.h"
#include "peripherals/adc.h"
#include "peripherals/timer.h"
#include "pins.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

static uint8_t LOG_LEVEL = L_SILENT;

/* ************************************************************************** */

// Global RF Readings
RF_power_t currentRF;

/* ************************************************************************** */

static void clear_currentRF(void) {
    // raw readings
    currentRF.forwardVolts = 0;
    currentRF.reverseVolts = 0;
    currentRF.matchQuality = 0.0;

    // calculated values
    currentRF.forwardWatts = 0.0;
    currentRF.reverseWatts = 0.0;
    currentRF.swr = 0.0;
}

/* -------------------------------------------------------------------------- */

// re_freq.c has no header so declare init here
extern void RF_freq_init(void);

void RF_sensor_init(void) {
    adc_init();

    // Initialize the Global RF Readings
    clear_currentRF();
    currentRF.frequency = 0;
    currentRF.frequencyFresh = false;
    currentRF.history = 0;
    currentRF.isPresent = false;

    // clear timestamps
    currentRF.lastMeasurementTime = 0;
    currentRF.lastCalculationTime = 0;
    currentRF.lastFrequencyTime = 0;

    RF_freq_init();

    log_register();
}

/* -------------------------------------------------------------------------- */

// SWR Threshold Settings
volatile uint8_t swrThreshIndex = 0;
const float swrThreshTable[] = {1.5, 1.7, 2.0, 2.5, 3.0};

float get_SWR_threshold(void) { return swrThreshTable[swrThreshIndex]; }

void SWR_threshold_increment(void) {
    swrThreshIndex++;
    if (swrThreshIndex == SELECTABLE_SWR_THRESHOLDS) {
        swrThreshIndex = 0;
    }
}

/* ************************************************************************** */
#define NUMBER_OF_SAMPLES 8
#define LOW_POWER_CUTOFF 15

// TODO: get a 1W transmitter(FT-817?)
bool check_for_RF(void) {
    uint16_t sum = 0;
    for (uint8_t i = 0; i < NUMBER_OF_SAMPLES; i++) {
        sum += adc_read(ADC_FWD_PIN);
    }

    uint16_t average = sum / NUMBER_OF_SAMPLES;

    // enable this for reverse power calibration
    // return true;

    if (average >= LOW_POWER_CUTOFF) {
        return true;
    }

    clear_currentRF();
    return false;
}

void poll_RF(void) {
    currentRF.history <<= 1;
    currentRF.history |= check_for_RF();

    if (currentRF.history == 0b11111111) {
        currentRF.isPresent = true;
    }

    if (RF_is_absent()) {
        currentRF.isPresent = false;
        currentRF.frequencyFresh = false;
    }
}

/* ************************************************************************** */

bool wait_for_stable_RF(uint16_t timeoutDuration) {
    system_time_t startTime = get_current_time();

    uint16_t iterations = 0;
    int16_t currentFWD;
    int16_t previousFWD;
    int16_t deltaFWD = 0;
    int16_t deltaCompare = 0;

    previousFWD = adc_read(ADC_FWD_PIN);
    while (1) {
        currentFWD = adc_read(ADC_FWD_PIN);
        deltaFWD = abs(currentFWD - previousFWD);
        deltaCompare = currentFWD >> 4;

        if (currentFWD > LOW_POWER_CUTOFF) {
            if (deltaFWD < deltaCompare)
                break;
        }

        previousFWD = currentFWD;
        iterations++;

        if (time_since(startTime) > timeoutDuration) {
            LOG_WARN({ printf("timed out after %u iterations\r\n", iterations); });
            return false;
        }
    }

    return true;
}

// #define BETA 0.025f
#define BETA 0.2f

//! this version doesn't work for Single-Side Band
bool wait_for_stable_RF_IIR(uint16_t timeoutDuration) {
    system_time_t startTime = get_current_time();
    float smoothFWD = 0.0f;
    float prevSmoothFWD = 0.0f;
    uint16_t iterations = 0;
    uint16_t goodSlopeCount = 0;

    while (1) {
        iterations++;
        int16_t rawFWD = adc_read(ADC_FWD_PIN);
        smoothFWD = smoothFWD - (BETA * (smoothFWD - rawFWD));

        if (fabs(prevSmoothFWD - smoothFWD) < (smoothFWD * .01f)) {
            goodSlopeCount++;
        } else {
            goodSlopeCount = 0;
            prevSmoothFWD = smoothFWD;
        }

        if (goodSlopeCount >= 10) {
            LOG_INFO({ printf("found good slope in %u iterations\r\n", iterations); });
            return true;
        }

        if (time_since(startTime) > timeoutDuration) {
            LOG_WARN({ println("timeout"); });
            return false;
        }
    }

    return false;
}

/* ************************************************************************** */

#define NUM_OF_SWR_SAMPLES 32
bool measure_RF(void) {
    currentRF.lastMeasurementTime = get_current_time();
    uint32_t tempForward = 0;
    uint32_t tempReverse = 0;

    // Collect measurements
    for (uint8_t i = 0; i < NUM_OF_SWR_SAMPLES; i++) {
        tempForward += adc_read(ADC_FWD_PIN);
        tempReverse += adc_read(ADC_REV_PIN);
    }

    // publish the averaged forward and reverse
    currentRF.forwardVolts = (float)tempForward / NUM_OF_SWR_SAMPLES;
    currentRF.reverseVolts = (float)tempReverse / NUM_OF_SWR_SAMPLES;

    // Keep raw readings available for reverse calibration even without a carrier.
    if (currentRF.forwardVolts < LOW_POWER_CUTOFF) {
        currentRF.frequencyFresh = false;
        currentRF.matchQuality = 0.0f;
        currentRF.forwardWatts = 0.0f;
        currentRF.reverseWatts = 0.0f;
        currentRF.swr = 0.0f;
        return false;
    }

    tempReverse <<= 12;
    currentRF.matchQuality = (float)tempReverse / (float)tempForward;
    return true;
}

bool calculate_watts_and_swr(void) {
    // Below the carrier floor the calibration intercept can invent several watts.
    if (currentRF.forwardVolts < LOW_POWER_CUTOFF) {
        return false;
    }
    if (time_since(currentRF.lastMeasurementTime) > time_since(currentRF.lastCalculationTime)) {
        return false;
    }

    currentRF.lastCalculationTime = get_current_time();
    currentRF.forwardWatts = correct_forward_power(currentRF.forwardVolts, currentRF.frequency);
    currentRF.reverseWatts = correct_reverse_power(currentRF.reverseVolts, currentRF.frequency);
    currentRF.swr = calculate_SWR_by_watts(currentRF.forwardWatts, currentRF.reverseWatts);

    return true;
}
