// Force-included for the bench only. Compile the firmware as normal translation
// units, without the PIC register definitions, panel, or development console.
#ifndef SIM_HOST_H
#define SIM_HOST_H
#include <stdint.h>
#include <stdio.h>
#include <stdbool.h>
#include "os/system_time.h"

#define _PINS_H_
#define _TIMER_H_
#define ADC_FWD_PIN 1
#define ADC_REV_PIN 2

#define _LOGGING_H_
#define L_SILENT 0
#define log_register() ((void)LOG_LEVEL)
#define LOG_TRACE(...)
#define LOG_DEBUG(...)
#define LOG_INFO(...)
#define LOG_WARN(...)
#define LOG_ERROR(...)
#define println(...)
#define print(...)

#define _DISPLAY_H_
#define _UI_BARGRAPHS_H_
#define display_clear()
#define repeat_animation(...)
#define play_animation(...)
#define display_single_frame(...)
#define update_status_LEDs()
#define update_bargraphs()
#endif
