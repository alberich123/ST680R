#include <stdio.h>

#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <esp_log.h>
#include <sys/param.h>
#include "led_strip.h"

#include "led.h"

static const char *TAG = "led";

static led_strip_handle_t led_strip;

void configure_led(uint8_t io_num)
{
    ESP_LOGI(TAG, "Configuring addressable LED!");
    /* LED strip initialization with the GPIO and pixels number*/
    led_strip_config_t strip_config = {
        .strip_gpio_num = io_num,
        .max_leds = 1, // at least one LED on board
    };
    led_strip_spi_config_t spi_config = {
        .spi_bus = SPI2_HOST,
        .flags.with_dma = true,
    };
    ESP_ERROR_CHECK(led_strip_new_spi_device(&strip_config, &spi_config, &led_strip));
    /* Set all LED off to clear all pixels */
    led_strip_clear(led_strip);

}


void setLed(int index, int r, int g, int b)
{
    /* Set the LED pixel using RGB from 0 (0%) to 255 (100%) for each color */
    led_strip_set_pixel(led_strip, index, r, g, b);
    /* Refresh the strip to send data */
    led_strip_refresh(led_strip);
}

void clearLed(int index) 
{
    /* Set all LED off to clear all pixels */
    led_strip_clear(led_strip);        
}