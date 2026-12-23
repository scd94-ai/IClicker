#ifndef FAKE_STM32F0XX_HAL_H
#define FAKE_STM32F0XX_HAL_H

/* Minimal host stand-in. The application still includes the real Core/Inc/main.h. */
#include <stdint.h>
typedef enum { HAL_OK, HAL_ERROR, HAL_BUSY, HAL_TIMEOUT } HAL_StatusTypeDef;
typedef enum { GPIO_PIN_RESET, GPIO_PIN_SET } GPIO_PinState;
typedef struct { uint32_t IDR; } GPIO_TypeDef;
typedef struct { uint32_t Pin, Mode, Pull; } GPIO_InitTypeDef;
typedef struct { uint32_t TDR, ISR; } USART_TypeDef;
typedef struct { USART_TypeDef *Instance; } UART_HandleTypeDef;
typedef struct { int unused; } SPI_HandleTypeDef;
typedef struct { int unused; } PCD_HandleTypeDef;
extern GPIO_TypeDef port_b;
#define GPIOB (&port_b)
#define GPIO_PIN_0 (1u << 0)
#define GPIO_PIN_1 (1u << 1)
#define GPIO_PIN_3 (1u << 3)
#define GPIO_PIN_4 (1u << 4)
#define GPIO_PIN_5 (1u << 5)
#define GPIO_PIN_6 (1u << 6)
#define GPIO_PIN_7 (1u << 7)
#define GPIO_MODE_INPUT 0u
#define GPIO_NOPULL 0u
#define UART_FLAG_TXE 0x80u
#define __HAL_UART_GET_FLAG(h, flag) (((h)->Instance->ISR & (flag)) != 0)
#ifdef __cplusplus
extern "C" {
#endif
void HAL_GPIO_Init(GPIO_TypeDef *, GPIO_InitTypeDef *);
void HAL_GPIO_WritePin(GPIO_TypeDef *, uint16_t, GPIO_PinState);
HAL_StatusTypeDef HAL_SPI_TransmitReceive(SPI_HandleTypeDef *, uint8_t *,
                                         uint8_t *, uint16_t, uint32_t);
#ifdef __cplusplus
}
#endif
#endif
