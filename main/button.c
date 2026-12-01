#include <stdio.h>

#include <string.h>
#include <math.h>
#include <stdlib.h>
#include <unistd.h>
#include <esp_log.h>
#include <sys/param.h>

#include "driver/gpio.h"


#include "driver/ledc.h"

#include "button.h"


static uint32_t io_num;

#define PRESS_MAX  (10)
#define PRESS_HOLD_MAX  (50)
#define RELEASE_MAX  (20)

uint16_t press_count = 0;
uint16_t release_count = RELEASE_MAX;
uint16_t last_state = 0;
uint16_t release_payload = 0;


void button_initialize(uint32_t pin) {
    io_num = pin;
    gpio_config_t cfg = {
        .pin_bit_mask = (1ULL << io_num),
        .mode = GPIO_MODE_INPUT,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .intr_type = GPIO_INTR_DISABLE
    };
    gpio_config(&cfg);
}

// 0 - keine Änderung
// 1 - Pressed
// 2 - Pressed and hold
// 3 - Released
uint16_t check_button() {
    uint16_t result = 0;

    uint8_t bstate = gpio_get_level(io_num);
    if (bstate != last_state) {
        // state changed
        press_count = 0;
        release_count = 0;
        last_state = bstate;
    } else {
        // same state
        if (bstate == 0) {
            // pressed            
            if (press_count < PRESS_HOLD_MAX) press_count++;
            if (press_count == PRESS_MAX) {
                release_payload = 1; // Aktion nach Release zurückmelden
            } else if (press_count == PRESS_HOLD_MAX) {
                result = 2; // Aktion direkt mit Rückgabewert beenden
                release_payload = 0; // Keine Aktion nach Release zurückmelden
            }
        } else {
            // released
            if (release_count == 0) {
                if (release_payload > 0) {
                    result = release_payload;
                    release_payload = 0;
                }
            }
            if (release_count < RELEASE_MAX) release_count++;
            if (release_count == RELEASE_MAX) {
                result = 3; // Released
            }
        }
    }

    return result;
}