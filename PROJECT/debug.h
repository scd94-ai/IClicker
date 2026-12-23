#ifndef ICLICKER_DEBUG_H
#define ICLICKER_DEBUG_H

#include "main.h"

#ifdef __cplusplus
extern "C" {
#endif

/* One CSN frame. NULL data sends dummy bytes. Reply and status are optional. */
HAL_StatusTypeDef Radio_Command(uint8_t command, const uint8_t *data,
                                uint8_t *reply, uint8_t length, uint8_t *status);

/* Single-byte nRF24L01 registers only. Outputs are valid only on HAL_OK.
 * The write returns the radio's STATUS byte, not the new register value. */
HAL_StatusTypeDef REG_Write(uint8_t reg, uint8_t value, uint8_t *status);
HAL_StatusTypeDef REG_Read(uint8_t reg, uint8_t *value);

#ifdef __cplusplus
}
#endif
#endif
