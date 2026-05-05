#ifndef DEBUG_H
#define DEBUG_H

#include "main.h"

#ifdef __cplusplus
extern "C" {
#endif

void CSN_Low(void);
void CSN_High(void);
void SPI_TransmitReceive(uint8_t send_buff[], uint8_t receive_buff[], int length);
void REG_Write(uint8_t reg, uint8_t val, uint8_t* status);
void REG_Read(uint8_t reg, uint8_t* reg_val);
void UART_Transmit(char send_buff[],int length);
#ifdef __cplusplus
}
#endif

#endif