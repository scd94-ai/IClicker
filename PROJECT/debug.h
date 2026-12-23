#ifndef ICLICKER_DEBUG_H
#define ICLICKER_DEBUG_H

#include "main.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Single-byte nRF24L01 registers only. Outputs are valid only on HAL_OK.
 * The write returns the radio's STATUS byte, not the new register value. */
HAL_StatusTypeDef REG_Write(uint8_t reg, uint8_t value, uint8_t *status);
HAL_StatusTypeDef REG_Read(uint8_t reg, uint8_t *value);

#ifdef __cplusplus
}
#endif
#endif
