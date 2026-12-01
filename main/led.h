
#ifndef LED_H
#define LED_H

#ifdef __cplusplus
extern "C" {
#endif

void configure_led(uint8_t io_num);
void setLed(int index, int r, int g, int b);
void clearLed(int index);

#ifdef __cplusplus
}
#endif

#endif // LED_H
