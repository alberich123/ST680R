idf_component_register(SRCS "button.c" "standard_led.c" "led.c" "main.c"
                    INCLUDE_DIRS "."
                    PRIV_REQUIRES esp_driver_ledc esp_driver_gpio driver esp-tls nvs_flash esp_netif esp_http_server esp_wifi esp_eth esp_adc protocol_examples_common esp_timer)