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

#include "standard_led.h"

#define LED_STATE_ARR_SIZE 30

static const char *TAG = "St_std_led";

static int8_t led_state[LED_STATE_ARR_SIZE];

static float led_brightness_min = 0.9999f; // 0,99
static float led_brightness_max = 0.93f; // 0,95
static float led_brightness = 0.97f;

static ledc_timer_config_t led_timer = {
    .duty_resolution = LEDC_TIMER_8_BIT,  // resolution of PWM duty
    .freq_hz = 0500,                      // frequency of PWM signal
    .speed_mode = LEDC_LOW_SPEED_MODE,    // timer mode
    .timer_num = LEDC_TIMER_2,            // timer index
    .clk_cfg = LEDC_AUTO_CLK,             // Auto select the source clock
};

void std_led_initialize() {
    for (int i=0; i<LED_STATE_ARR_SIZE; i++) {
        led_state[i] = -1;
    }
    ESP_LOGI(TAG, "Configuring PWM timer for led.");    
    ledc_timer_config(&led_timer);
    ESP_LOGI(TAG, "PWM timer configured.");
}

// brightness 0(dunkel) - 1(hell)
void setBrightness(float brightness) {
    float f1 = led_brightness_min - led_brightness_max; // 0,04   
    float f2 = brightness * f1; // 1-> 0,04 ; 0-> 0
    float new_brightness = led_brightness_min - f2;
    float delta = fabsf(new_brightness - led_brightness);
    if (delta > 0.0006f) {
        led_brightness = new_brightness; // 1->0,95 ; 0->0,99
        ESP_LOGI(TAG, "Set brightness factor %f to %f ", brightness, led_brightness);
        for (int i=0; i<30; i++) {
            if (led_state[i]==1) {
                led_state[i] = 0; // force re-set
                led_on(i);
                break;
            }
        }
    }
}   

void led_on(int io_pin) {
    //ESP_LOGI(TAG, "LED on.: '%d'", io_pin);

    if (led_state[io_pin] != 1) {
        int pwmResolution = (1 << led_timer.duty_resolution);
        float res =  pwmResolution * led_brightness; // 0,95 - on
        unsigned int duty = res;       
        ledc_channel_config_t led_channel = {
                .channel    = LEDC_CHANNEL_1,
                .duty       = duty,
                .gpio_num   = io_pin,
                .speed_mode = LEDC_LOW_SPEED_MODE,
                .hpoint     = 0,
                .timer_sel  = LEDC_TIMER_2,
                .flags.output_invert = 0
        };
        ledc_channel_config(&led_channel);
        led_state[io_pin] = 1;
    }
}
void led_off(int io_pin) {
    //ESP_LOGI(TAG, "LED off: '%d'", io_pin);
    /*
        int pwmResolution = (1 << led_timer.duty_resolution);
        float res =  pwmResolution * 1.0f; // off
        unsigned int duty = res;        
        ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_1, duty);
        ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_1);
    */
    if (led_state[io_pin] != 0) {
        gpio_config_t cfg = {
            .pin_bit_mask = (1ULL << io_pin),
            .mode = GPIO_MODE_INPUT,
            .pull_down_en = GPIO_PULLDOWN_DISABLE,
            .pull_up_en = GPIO_PULLUP_DISABLE,
            .intr_type = GPIO_INTR_DISABLE
        };
        gpio_config(&cfg); 
        //gpio_set_level(io_pin, 1);   
        led_state[io_pin] = 0;    
    }
}

