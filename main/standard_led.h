#include <stdio.h>

#include <string.h>
#include <math.h>
#include <stdlib.h>
#include <unistd.h>
#include <esp_log.h>
#include <sys/param.h>

#include "esp_netif.h"

#include "esp_timer.h"
#include "esp_sleep.h"
#include "driver/gpio.h"

#include <esp_system.h>

#include "driver/ledc.h"
#include "led.h"

#ifndef STANDARD_LED_H
#define STANDARD_LED_H

#ifdef __cplusplus
extern "C" {
#endif

//static ledc_timer_config_t led_timer;
void std_led_initialize();
void setBrightness(float brightness);
void led_on(int io_pin);
void led_off(int io_pin);

#ifdef __cplusplus
}
#endif

#endif // STANDARD_LED_H