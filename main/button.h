#include <unistd.h>

#ifndef BUTTON_H
#define BUTTON_H

#ifdef __cplusplus
extern "C" {
#endif

void button_initialize(uint32_t pin);
uint16_t check_button();

#ifdef __cplusplus
}
#endif

#endif // BUTTON_H
