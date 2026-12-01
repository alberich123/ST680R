#include <stdio.h>

#include <string.h>
#include <math.h>
#include <stdlib.h>
#include <unistd.h>
#include <esp_log.h>
#include <sys/param.h>

#include <nvs_flash.h>
#include "esp_netif.h"
#include "protocol_examples_common.h"
#include "protocol_examples_utils.h"
#include "esp_tls_crypto.h"
#include <esp_http_server.h>
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_tls.h"
#include "esp_check.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include <time.h>
#include <sys/time.h>

#include "esp_mac.h"

#include <esp_wifi.h>
#include <esp_system.h>
#include "esp_eth.h"

#include "esp_timer.h"
#include "esp_sleep.h"
#include "driver/gpio.h"

#include "standard_led.h"
#include "button.h"

#include "driver/i2c_master.h"


#define STANDARD_LED_ACTIVE
//#define RGB_LED_ACTIVE
#define BTN_ACTIVE
#define WEBSERVER_ACTIVE
#define ADC_ACTIVE
//#define LED_MULTIPLEX_ACTIVE

#define POTI_IO (1) // GPIO #1 -> IO; 
#define METER_OUTPUT_IO (5) // GPIO #5 -> IO; 
#define SW_PIN (4) // GPIO #4 -> Taster
#define RGB_LED_IO (8) // GPIO #4 -> Taster


#ifdef LED_MULTIPLEX_ACTIVE
    #define I2C_PORT            I2C_NUM_0
    #define I2C_SDA_GPIO        GPIO_NUM_6
    #define I2C_SCL_GPIO        GPIO_NUM_7
    #define I2C_FREQ_HZ         400000      /* 400 kHz */
    #define I2C_TIMEOUT_MS      100
    // LED Multiplex driver Output Enable (active low):
    #define LED_DRIVER_OE (0) 
    #define LED_DRIVER_I2C_ADDR 0b01000000
    i2c_master_bus_handle_t bus_handle;
    i2c_master_dev_handle_t dev_handle;
#endif

#ifdef STANDARD_LED_ACTIVE
    #define LED_OUTPUT_IO1 (2) // 
    #define LED_OUTPUT_IO2 (3) // 
    #define LED_OUTPUT_IO3 (15) // 
    #define LED_OUTPUT_IO4 (10) // 
    #define LED_OUTPUT_IO5 (11) //

    #define LED_OUTPUT_IO6 (22) // 
    #define LED_OUTPUT_IO7 (21) // 
    #define LED_OUTPUT_IO8 (20) // 
    #define LED_OUTPUT_IO9 (19) // 
    #define LED_OUTPUT_IO10 (18) // 
#endif

#define EXAMPLE_HTTP_QUERY_KEY_MAX_LEN  (64)
#define ESP_INTR_FLAG_DEFAULT 0

static const char *TAG = "StPerf";

static const float factor_meter = 0.66; // Vollausschlag

const int pwmChannel = 0;

int preiodic_timer_callback_count = 0;

#define NO_DATA_COUNTDOWN_START (2000)
int noDataCountdown = NO_DATA_COUNTDOWN_START;


/* incomingDataCountdown: Blue led of active channes switched off for short, of inactive channel switched on for short */
#define INCOMING_DATA_COUNTDOWN_ACTIVE_START (15)
#define INCOMING_DATA_COUNTDOWN_INACTIVE_START (5)
int incomingDataCountdown[] = {0,0,0,0,0};

/* modLedMapping: Maps channel to blue LED IO port */
uint8_t modeLedMapping[] = {LED_OUTPUT_IO1, LED_OUTPUT_IO2, LED_OUTPUT_IO3, LED_OUTPUT_IO4, LED_OUTPUT_IO5};

// Initial mode selection
#define MODE_SELECTION_INIT (0)
// Number of the selected mode
static uint8_t mode_selection = MODE_SELECTION_INIT;
// Maximum number of modes
static uint8_t mode_selection_max = 4;
// Archive of the previously selected mode
static uint8_t mode_selection_archive = MODE_SELECTION_INIT;

static bool display_illumination = false;
static bool display_illumination_changed = false;

ledc_timer_config_t meter_timer = {
    .duty_resolution = LEDC_TIMER_8_BIT,  // resolution of PWM duty
    .freq_hz = 1000,                      // frequency of PWM signal
    .speed_mode = LEDC_LOW_SPEED_MODE,    // timer mode
    .timer_num = LEDC_TIMER_0,            // timer index
    .clk_cfg = LEDC_AUTO_CLK,             // Auto select the source clock
};

static void periodic_timer_callback(void* arg);

#ifdef ADC_ACTIVE
    /* ADC handles */
    static adc_oneshot_unit_handle_t adc_handle = NULL;
    static adc_cali_handle_t adc_cali_handle = NULL;
    static adc_unit_t adc_unit_id = ADC_UNIT_1;
    static adc_channel_t adc_channel_id = ADC_CHANNEL_1; 
#endif // ADC_ACTIVE

// Anzeigeziel Meter, erwartet Wert in Prozent (0-100)
void setTarget(float percent) {
    float myDst = percent / 100.0f * factor_meter;

    int pwmResolution = (1 << meter_timer.duty_resolution);
    float res =  pwmResolution * myDst;
    unsigned int duty = res;
    //ESP_LOGI(TAG, "set pwm to %.2f -> duty %d at resolution %d", myDst, duty, pwmResolution);
    ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, duty);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);  
}

size_t strlen(const char *str)
{
    const char *s;
    for (s = str; *s; ++s);
    return(s - str);
}

#ifdef WEBSERVER_ACTIVE

// *index_ptr: index of channel to check for
// *key: Qury key
// *value: Query value
static void process_key_value(uint8_t *index_ptr, char *key, char *value) {

    if (*index_ptr == mode_selection) {
        incomingDataCountdown[*index_ptr] = INCOMING_DATA_COUNTDOWN_ACTIVE_START; // we received data for this active channel
        ESP_LOGI(TAG, "received active channel %d data: '%s'='%s'", *index_ptr, key, value);
        // and the data fits to the current channel selection
        unsigned int pwm = atoi(value); // percent

        led_off(LED_OUTPUT_IO6); // Moduswechsel löschen, wir haben Daten für den aktuellen Modus
        noDataCountdown = NO_DATA_COUNTDOWN_START; // reset no data countdown

        setTarget(pwm);
    } else {
        incomingDataCountdown[*index_ptr] = INCOMING_DATA_COUNTDOWN_INACTIVE_START; // we received data for this inactive channel
        ESP_LOGI(TAG, "received inactive channel %d data (active ch is %d): '%s'='%s'", *index_ptr, mode_selection, key, value);
    }
}

/* HTTP GET handler for /st680 */
static esp_err_t st680_get_handler(httpd_req_t *req)
{
    char*  buf;
    size_t buf_len;

    /* Read URL query string length and allocate memory for length + 1,
     * extra byte for null termination */
    buf_len = httpd_req_get_url_query_len(req) + 1;
    if (buf_len > 1) {
        buf = malloc(buf_len);
        ESP_RETURN_ON_FALSE(buf, ESP_ERR_NO_MEM, TAG, "buffer alloc failed");
        if (httpd_req_get_url_query_str(req, buf, buf_len) == ESP_OK) {
            ESP_LOGI(TAG, "Found URL query => %s", buf);
            char param[EXAMPLE_HTTP_QUERY_KEY_MAX_LEN], dec_param[EXAMPLE_HTTP_QUERY_KEY_MAX_LEN] = {0};
            /* Get value of expected key from query string */

            for (uint8_t i=0; i<=mode_selection_max; i++) {
                //char pName = {'v', (char)('0' + i)};
                //char *pName_ptr = "v0";
                char pName[] = {'v', (char)('0' + i), 0};
                //char *pName_ptr = &(pName[0]);
                //ESP_LOGI(TAG, "Check query parameter: '%s'", pName);
                if (httpd_query_key_value(buf, &(pName[0]), param, sizeof(param)) == ESP_OK) {
                    ESP_LOGI(TAG, "Found URL query parameter: '%s'='%s'", pName, param);
                    //example_uri_decode(dec_param, param, strnlen(param, EXAMPLE_HTTP_QUERY_KEY_MAX_LEN));
                    //ESP_LOGI(TAG, "Decoded query parameter => %s", dec_param);
                    //char pValue = {dec_param[0], dec_param[1]};
                    process_key_value(&i, &(pName[0]), &(param[0]));
                }
            }
        }
        free(buf);
    }


    /* Send response with custom headers and body set as the
     * string passed in user context*/
    const char* resp_str = (const char*) req->user_ctx;
    httpd_resp_send(req, resp_str, HTTPD_RESP_USE_STRLEN);

    return ESP_OK;
}

static const httpd_uri_t st680_uri = {
    .uri       = "/st680",
    .method    = HTTP_GET,
    .handler   = st680_get_handler,
    /* Let's pass response string in user
     * context to demonstrate it's usage */
    .user_ctx  = "Supertester was here!"
};

static httpd_handle_t start_webserver(void)
{
    httpd_handle_t server = NULL;
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();

    config.lru_purge_enable = true;

    // Start the httpd server
    ESP_LOGI(TAG, "Starting server on port: '%d'", config.server_port);
    if (httpd_start(&server, &config) == ESP_OK) {
        // Set URI handlers
        ESP_LOGI(TAG, "Registering URI handlers");
        httpd_register_uri_handler(server, &st680_uri);
        //httpd_register_uri_handler(server, &echo);
        //httpd_register_uri_handler(server, &ctrl);
        //httpd_register_uri_handler(server, &any);

        return server;
    }

    ESP_LOGI(TAG, "Error starting server!");
    return NULL;
}

static esp_err_t stop_webserver(httpd_handle_t server)
{
    // Stop the httpd server
    return httpd_stop(server);
}

static void disconnect_handler(void* arg, esp_event_base_t event_base,
                               int32_t event_id, void* event_data)
{
    httpd_handle_t* server = (httpd_handle_t*) arg;
    if (*server) {
        ESP_LOGI(TAG, "Stopping webserver");
        if (stop_webserver(*server) == ESP_OK) {
            *server = NULL;
        } else {
            ESP_LOGE(TAG, "Failed to stop http server");
        }
    }
    setTarget(0.0f);
    led_on(LED_OUTPUT_IO10); // rot rechts
}

static void connect_handler(void* arg, esp_event_base_t event_base,
                            int32_t event_id, void* event_data)
{
    httpd_handle_t* server = (httpd_handle_t*) arg;
    if (*server == NULL) {
        ESP_LOGI(TAG, "Starting webserver");
        *server = start_webserver();
    }
}

static httpd_handle_t init_webserver() {
    /*
     * Configuring wifi + webserver
     */
    static httpd_handle_t server = NULL;

    ESP_ERROR_CHECK(nvs_flash_init());
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    /* This helper function configures Wi-Fi or Ethernet, as selected in menuconfig.
     * Read "Establishing Wi-Fi or Ethernet Connection" section in
     * examples/protocols/README.md for more information about this function.
     */
    ESP_ERROR_CHECK(example_connect());

    // Hostname setzen
    esp_netif_t *netif = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
    esp_netif_set_hostname(netif, "wifi_perfmon"); // <-- Hier Gerätename ändern

    /* Register event handlers to stop the server when Wi-Fi or Ethernet is disconnected,
     * and re-start it upon connection.
     */

    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, &connect_handler, &server));
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, WIFI_EVENT_STA_DISCONNECTED, &disconnect_handler, &server));


    /* Start the server for the first time */
    server = start_webserver();
    /*
     * /Configuring wifi + webserver
     */
    return server;
}

#endif // WEBSERVER_ACTIVE













#ifdef LED_MULTIPLEX_ACTIVE


static void i2c_scan(void)
{
    ESP_LOGI(TAG, "Scanne I2C-Bus ...");
    for (uint8_t addr = 0x08; addr < 0x78; addr++) {
        if (i2c_master_probe(bus_handle, addr, I2C_TIMEOUT_MS) == ESP_OK) {
            ESP_LOGI(TAG, "  Gerät gefunden: 0x%02X", addr);
        }
    }
}

static esp_err_t i2c_read_reg(uint8_t reg, uint8_t *data, size_t len)
{
    return i2c_master_transmit_receive(dev_handle, &reg, 1, data, len, I2C_TIMEOUT_MS);
}

static esp_err_t led_mx_configure()
{
    uint8_t buf[3] = { 0x00, 0b00100001, 0b00010001 }; // AI=1; SLEEP=0; INVRT=1; OUTDRV=0; OUTNE=01
    return i2c_master_transmit(dev_handle, buf, sizeof(buf), I2C_TIMEOUT_MS);
}

static esp_err_t i2c_handle_backlight()
{
    uint8_t illumination_H = (display_illumination)? 0b00000100 : 0b00000000;
    uint8_t buf0[17] = { 54, 
        0x00, 0x00, 0b00000000, illumination_H, // LED12
        0x00, 0x00, 0b00000000, illumination_H, // LED13
        0x00, 0x00, 0b00000000, illumination_H, // LED14
        0x00, 0x00, 0b00000000, illumination_H  // LED15
    }; 
    return i2c_master_transmit(dev_handle, buf0, sizeof(buf0), I2C_TIMEOUT_MS);
}

#endif // LED_MULTIPLEX_ACTIVE

















// Timr callback every 10ms
static void periodic_timer_callback(void* arg)
{

    preiodic_timer_callback_count++;
    if (preiodic_timer_callback_count%100 == 0) {
        //ESP_LOGI(TAG, "Periodic timer callback start #%d; statusStep [%d]; src [%f]; dst [%f]", preiodic_timer_callback_count, statusStep, src, dst);
        //ESP_LOGI(TAG, "Periodic timer callback mode #%d; press [%d]; rel [%d]", mode_selection, btn_pressed_cnt, btn_released_cnt);

        // Systemzeit ausgeben:
        struct timeval tv;
        gettimeofday(&tv, NULL); // Sekunden + Mikrosekunden
        struct tm tm;
        localtime_r(&tv.tv_sec, &tm); // in lokale Zeit umrechnen (TZ)
        char buf[32];
        strftime(buf, sizeof buf, "%d.%m.%Y %H:%M:%S", &tm);
        int64_t uptime_ms = esp_timer_get_time() / 1000;   // seit Boot, monoton
        ESP_LOGI(TAG, "%s.%03ld  (Unix: %lld)  Uptime: %lld ms",
             buf, tv.tv_usec / 1000, (long long)tv.tv_sec, uptime_ms);

        if (mode_selection == 4) {
            // Modus 4: Systemzeit ausgeben
            ESP_LOGI(TAG, "Modus 4: Systemzeit ausgeben");
            
            int hour = tm.tm_hour;
            hour = hour % 12; // 12h format
            uint8_t buf0[49] = { 06, 
                0x00, 0x00, 0b00000000, 0b00000000, // LED0 
                0x00, 0x00, 0b00000000, 0b00000000, // LED1
                0x00, 0x00, 0b00000000, 0b00000000, // LED2
                0x00, 0x00, 0b00000000, 0b00000000, // LED3
                0x00, 0x00, 0b00000000, 0b00000000, // LED4
                0x00, 0x00, 0b00000000, 0b00000000, // LED5
                0x00, 0x00, 0b00000000, 0b00000000, // LED6
                0x00, 0x00, 0b00000000, 0b00000000, // LED7
                0x00, 0x00, 0b00000000, 0b00000000, // LED8
                0x00, 0x00, 0b00000000, 0b00000000, // LED9
                0x00, 0x00, 0b00000000, 0b00000000, // LED10
                0x00, 0x00, 0b00000000, 0b00000000  // LED11
            }; 
            int idx_hour = ((12 - hour - 1) * 4) + 3;
            buf0[idx_hour] = 0b00100000; // LEDx_ON_L of given hour
            int idx_second = ((59 - tm.tm_sec) / (60/12) * 4) + 3;
            if (idx_second != idx_hour) {
                if (tm.tm_sec % 2 == 0) {
                    buf0[idx_second] = 0b00000001; // LEDx_ON_L of given second
                } else {
                    buf0[idx_second] = 0b00000000; // LEDx_ON_L of given second
                }
            }
#ifdef LED_MULTIPLEX_ACTIVE
            i2c_master_transmit(dev_handle, buf0, sizeof(buf0), I2C_TIMEOUT_MS);
#endif // LED_MULTIPLEX_ACTIVE

            float minute = tm.tm_min;
            float min_pwm = (100.0f / 60.0f) * minute;
            setTarget(min_pwm);

        } else {
            uint8_t buf0[49] = { 06, 
                0x00, 0x00, 0b00000000, 0b00000000, // LED0 
                0x00, 0x00, 0b00000001, 0b00000000, // LED1
                0x00, 0x00, 0b00000010, 0b00000000, // LED2
                0x00, 0x00, 0b00000100, 0b00000000, // LED3
                0x00, 0x00, 0b00001000, 0b00000000, // LED4
                0x00, 0x00, 0b00010000, 0b00000000, // LED5
                0x00, 0x00, 0b00010000, 0b00000000, // LED6
                0x00, 0x00, 0b00001000, 0b00000000, // LED7
                0x00, 0x00, 0b00000100, 0b00000000, // LED8
                0x00, 0x00, 0b00000010, 0b00000000, // LED9
                0x00, 0x00, 0b00000001, 0b00000000, // LED10
                0x00, 0x00, 0b00000000, 0b00000000  // LED11
            }; 
#ifdef LED_MULTIPLEX_ACTIVE
            i2c_master_transmit(dev_handle, buf0, sizeof(buf0), I2C_TIMEOUT_MS);
#endif
        }
    }

    // Visualize missing data status
    if (noDataCountdown > 0) {
        noDataCountdown--;
        if (noDataCountdown == 0) {
            // no data received for a while, set to 0
            led_on(LED_OUTPUT_IO6); // "Anzeige nicht aktuell" signalisieren
            setTarget(0.0f);
            ESP_LOGI(TAG, "No data received for a while, setting target to 0.");
        }
    }


    // Visualize mode selection and incoming data status
    for (uint8_t i=0; i<=mode_selection_max; i++) {
        #ifdef STANDARD_LED_ACTIVE
        int countdown_max = (i == mode_selection)? INCOMING_DATA_COUNTDOWN_ACTIVE_START : INCOMING_DATA_COUNTDOWN_INACTIVE_START;
        if (incomingDataCountdown[i] == countdown_max) {
            // coutdown is max -> we just received data for this mode
            if (i == mode_selection) {
                led_off(modeLedMapping[i]);
            } else {
                // other mode
                led_on(modeLedMapping[i]);
            }
        } 
        if (incomingDataCountdown[i] == 0) {
            if (i == mode_selection) {
                led_on(modeLedMapping[i]);
            } else {
                // other mode
                led_off(modeLedMapping[i]);
            }
        }
        #endif // STANDARD_LED_ACTIVE
        if (incomingDataCountdown[i] > 0) {
            incomingDataCountdown[i]--;
        }
    }




#ifdef BTN_ACTIVE
    uint8_t btn = check_button();
    if (btn == 1) {
        ESP_LOGI(TAG, "Btn 1");
        if (mode_selection < mode_selection_max) {
            mode_selection++;
        } else {
            mode_selection = 0;
        }
        led_on(LED_OUTPUT_IO6); // Moduswechsel anzeigen
        setTarget(0.0f); // Anzeige auf 0 setzen
    }
    if (btn == 2) {
        ESP_LOGI(TAG, "Btn 2");
        /* Long press action */

        // Reset mode selection to 0
        // if (mode_selection != 0) {
        //     mode_selection = 0;
        //     led_on(LED_OUTPUT_IO6); // Moduswechsel anzeigen
        //     setTarget(0);
        // }

        // Display illumination
        if (!display_illumination_changed) {
            display_illumination = !display_illumination;
            display_illumination_changed = true; // set flag to avoid multiple toggles on long press
        }
    }
    if (btn == 3) {
        display_illumination_changed = false; // reset flag
    }
#ifdef LED_MULTIPLEX_ACTIVE
    i2c_handle_backlight();
#endif // LED_MULTIPLEX_ACTIVE
#endif // BTN_ACTIVE

    //int64_t time_since_boot = esp_timer_get_time();
    //ESP_LOGI(TAG, "Periodic timer called, time since boot: %lld us", time_since_boot);

#ifdef ADC_ACTIVE
    // ADC -> LED PWM duration
    if (preiodic_timer_callback_count%20 == 0) {
        /* Read ADC periodically (non-blocking oneshot) */
        if (adc_handle) {
            int cal_mV = 0;
            esp_err_t ret = ESP_ERR_NOT_FOUND;
            if (adc_cali_handle) {
                ret = adc_oneshot_get_calibrated_result(adc_handle, adc_cali_handle, adc_channel_id, &cal_mV);
                if (ret == ESP_OK) {
                    // 80-2000
                    float mv_min = 79.0f;
                    float mv_max = 2000.0f;
                    float f1 = mv_max - mv_min; // 1921
                    float f2 = ((float)cal_mV - mv_min) / f1;
                    //ESP_LOGI(TAG, "ADC (GPIO %d) = %d mV; Brightness: %f", POTI_IO, cal_mV, f2);
                    setBrightness(f2);
                } else {
                    ESP_LOGW(TAG, "adc_oneshot_get_calibrated_result failed (%d)", ret);
                }
            }
            if (!adc_cali_handle || ret != ESP_OK) {
                int raw = 0;
                if (adc_oneshot_read(adc_handle, adc_channel_id, &raw) == ESP_OK) {
                    ESP_LOGI(TAG, "ADC raw (GPIO %d) = %d", POTI_IO, raw);
                } else {
                    ESP_LOGW(TAG, "adc_oneshot_read failed");
                }
            }
        }
    }
#endif // ADC_ACTIVE

        if (mode_selection_archive != mode_selection) {
            ESP_LOGI(TAG, "Mode changed to %d", mode_selection);
            mode_selection_archive = mode_selection;
        }

} //periodic_timer_callback




void init_pwm_meter() {
    ESP_LOGI(TAG, "Configuring PWM timer for meter.");    
    // Set configuration of timer0 for high speed channels
    ledc_timer_config(&meter_timer);
    ESP_LOGI(TAG, "PWM timer configured.");
    ledc_channel_config_t meter_channel = {
            .channel    = LEDC_CHANNEL_0,
            .duty       = 0,
            .gpio_num   = METER_OUTPUT_IO,
            .speed_mode = LEDC_LOW_SPEED_MODE,
            .hpoint     = 0,
            .timer_sel  = LEDC_TIMER_0,
            .flags.output_invert = 0
    };
    ledc_channel_config(&meter_channel);
    ESP_LOGI(TAG, "pin attached to PWM timer.");
}



esp_timer_handle_t init_periodic_timer() {
    /* 
     * init periodic timer 
     */
    const esp_timer_create_args_t periodic_timer_args = {
            .callback = &periodic_timer_callback,
            /* name is optional, but may help identify the timer when debugging */
            .name = "periodic"
    };
    esp_timer_handle_t periodic_timer;
    ESP_ERROR_CHECK(esp_timer_create(&periodic_timer_args, &periodic_timer));
    /* Start the timer */
    ESP_ERROR_CHECK(esp_timer_start_periodic(periodic_timer, 10000));
    ESP_LOGI(TAG, "Started timer, time since boot: %lld us", esp_timer_get_time());
    /* 
     * /init periodic timer 
     */     
    return periodic_timer;
}




/* ------------------------------------------ */
/* Main section                               */
/* ------------------------------------------ */

void app_main(void)
{

    ESP_LOGI(TAG, "Starting.... '%d'", 42);

#ifdef LED_MULTIPLEX_ACTIVE



    // configure IO for Output Enable pin
    uint32_t led_mx_io_num = LED_DRIVER_OE;
    gpio_config_t cfg = {
        .pin_bit_mask = (1ULL << led_mx_io_num),
        .mode = GPIO_MODE_OUTPUT,
        .pull_down_en = GPIO_PULLDOWN_ENABLE,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .intr_type = GPIO_INTR_DISABLE
    };
    gpio_config(&cfg);

    // Disable output driver
    gpio_set_level(led_mx_io_num, 0); 


    // configure I2C
    i2c_master_bus_config_t i2c_config = {
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .i2c_port = I2C_PORT,
        .scl_io_num = I2C_SCL_GPIO,
        .sda_io_num = I2C_SDA_GPIO,
        .glitch_ignore_cnt = 7,
        .intr_priority = 0,
        /* 0 = synchroner Betrieb */
        .trans_queue_depth = 0, 
        .flags.enable_internal_pullup = true,
    };

    ESP_ERROR_CHECK(i2c_new_master_bus(&i2c_config, &bus_handle));

    ESP_LOGI(TAG, "I2C-Bus %d initialisiert (SDA=%d, SCL=%d)",
             I2C_PORT, I2C_SDA_GPIO, I2C_SCL_GPIO);

    // I2C Bus scan
    i2c_scan();

    // Add LED driver device
    i2c_device_config_t led_mx_device = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = LED_DRIVER_I2C_ADDR,
        .scl_speed_hz = I2C_FREQ_HZ,
    };

    
    ESP_ERROR_CHECK(i2c_master_bus_add_device(bus_handle, &led_mx_device, &dev_handle));

    ESP_LOGI(TAG, "Gerät 0x%02X hinzugefügt (%d Hz)", LED_DRIVER_I2C_ADDR, I2C_FREQ_HZ);

    // configure LED driver
    if (led_mx_configure()== ESP_OK) {
        ESP_LOGI(TAG, "LED-Treiber konfiguriert");
    } else {
        ESP_LOGW(TAG, "LED-Treiber konnte nicht konfiguriert werden");
    }


    // Enable output driver
    gpio_set_level(led_mx_io_num, 1); // Output Enable (active low)


#endif // LED_MULTIPLEX_ACTIVE



    sleep(1);



    #ifdef STANDARD_LED_ACTIVE
    std_led_initialize();
    led_on(LED_OUTPUT_IO6);
    #endif




    
    usleep(300000);


    esp_timer_handle_t periodic_timer = init_periodic_timer();

    #ifdef STANDARD_LED_ACTIVE
    led_off(LED_OUTPUT_IO6);
    led_on(LED_OUTPUT_IO7);
    #endif



#ifdef ADC_ACTIVE
    /* Initialize ADC oneshot and calibration for meter input (if available) */
    if (adc_oneshot_io_to_channel(POTI_IO, &adc_unit_id, &adc_channel_id) == ESP_OK) {
        adc_oneshot_unit_init_cfg_t init_cfg = {
            .unit_id = adc_unit_id,
            .ulp_mode = ADC_ULP_MODE_DISABLE,
        };
        if (adc_oneshot_new_unit(&init_cfg, &adc_handle) == ESP_OK) {
            adc_oneshot_chan_cfg_t chan_cfg = {
                .bitwidth = ADC_BITWIDTH_DEFAULT,
                .atten = ADC_ATTEN_DB_12,
            };
            adc_oneshot_config_channel(adc_handle, adc_channel_id, &chan_cfg);

            adc_cali_scheme_ver_t scheme_mask = 0;
            if (adc_cali_check_scheme(&scheme_mask) == ESP_OK) {
#if defined(ADC_CALI_SCHEME_CURVE_FITTING_SUPPORTED) && ADC_CALI_SCHEME_CURVE_FITTING_SUPPORTED
                if (scheme_mask & ADC_CALI_SCHEME_VER_CURVE_FITTING) {
                    adc_cali_curve_fitting_config_t cal_cfg = {
                        .unit_id = adc_unit_id,
                        .chan = adc_channel_id,
                        .atten = ADC_ATTEN_DB_12,
                        .bitwidth = ADC_BITWIDTH_DEFAULT,
                    };
                    if (adc_cali_create_scheme_curve_fitting(&cal_cfg, &adc_cali_handle) == ESP_OK) {
                        ESP_LOGI(TAG, "ADC curve-fitting calibration ready for GPIO %d (unit %d, chan %d)", POTI_IO, adc_unit_id, adc_channel_id);
                    }
                }
#endif
                // If no supported scheme created, leave adc_cali_handle == NULL and fall back to raw reads
                if (adc_cali_handle == NULL) {
                    ESP_LOGW(TAG, "No ADC calibration scheme available for GPIO %d, will use raw values", POTI_IO);
                }
            } else {
                ESP_LOGW(TAG, "adc_cali_check_scheme failed, will use raw ADC reads");
            }
        } else {
            adc_handle = NULL;
            ESP_LOGW(TAG, "Failed to init ADC oneshot unit for GPIO %d", POTI_IO);
        }
    } else {
        ESP_LOGW(TAG, "GPIO %d is not ADC capable or mapping failed", POTI_IO);
    }
#endif // ADC_ACTIVE


    #ifdef BTN_ACTIVE
    button_initialize(SW_PIN);
    #endif // BTN_ACTIVE

    usleep(500000);

    #ifdef STANDARD_LED_ACTIVE
    led_off(LED_OUTPUT_IO7);
    led_on(LED_OUTPUT_IO8);
    #endif


    init_pwm_meter();

    setTarget(100.0f);
    sleep(3);
    setTarget(0.0f);


#ifdef RGB_LED_ACTIVE
    /* 
     * LED Strip konfig
     */
    configure_led(RGB_LED_IO);
    /* 
     * /LED Strip konfig
     */
#endif // RGB_LED_ACTIVE


    #ifdef STANDARD_LED_ACTIVE
    led_off(LED_OUTPUT_IO8);
    led_on(LED_OUTPUT_IO9);
    #endif


    //gpio_dump_io_configuration(stdout, (1ULL << 4) | (1ULL << 5));


#ifdef WEBSERVER_ACTIVE     
    httpd_handle_t server = init_webserver();
#endif // WEBSERVER_ACTIVE

#ifdef STANDARD_LED_ACTIVE
    led_off(LED_OUTPUT_IO9);
#endif


    uint8_t count = 0;
    
#ifdef WEBSERVER_ACTIVE
    while (server) {
#endif
#ifndef WEBSERVER_ACTIVE
    while (1) {
#endif        
        count++;
        usleep(100 * 1000);

        
        led_off(LED_OUTPUT_IO10); // rot rechts





        #ifdef RGB_LED_ACTIVE
        setLed(0, 2, 16, 2);
        #endif // RGB_LED_ACTIVE

        usleep(100 * 1000);


        #ifdef RGB_LED_ACTIVE
        /* Set all LED off to clear all pixels */
        clearLed(0);        
        #endif // RGB_LED_ACTIVE
    }

    /* Clean up and finish the example */
    ESP_ERROR_CHECK(esp_timer_stop(periodic_timer));
    ESP_ERROR_CHECK(esp_timer_delete(periodic_timer));


    ESP_LOGI(TAG, "end: '%d'", 42);
}


