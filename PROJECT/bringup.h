#ifndef ICLICKER_BRINGUP_H
#define ICLICKER_BRINGUP_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Call once after GPIO, SPI1 and USART1 initialization, then poll from main.
 * The foreground loop owns the radio and USART1 transmitter. */
void Bringup_Init(uint32_t now_ms);
void Bringup_Poll(uint32_t now_ms);

#ifdef __cplusplus
}
#endif
#endif
