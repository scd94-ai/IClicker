#include "debug.h"

HAL_StatusTypeDef Radio_Command(uint8_t command, const uint8_t *data,
                                uint8_t *reply, uint8_t length, uint8_t *status)
{
    // STATUS arrives during the command byte. Keep CSN low through the
    // entire address or payload, including dummy bytes used to clock in data.
    if (length > 32) return HAL_ERROR;
    uint8_t tx[33], rx[33];
    tx[0] = command;
    for (unsigned i = 0; i < length; ++i) tx[i + 1] = data ? data[i] : 0xFF;

    HAL_GPIO_WritePin(SPI1_CSN_GPIO_Port, SPI1_CSN_Pin, GPIO_PIN_RESET);
    const auto result = HAL_SPI_TransmitReceive(&hspi1, tx, rx, length + 1, 2);
    HAL_GPIO_WritePin(SPI1_CSN_GPIO_Port, SPI1_CSN_Pin, GPIO_PIN_SET);
    if (result != HAL_OK) return result;

    if (status) *status = rx[0];
    if (reply) {
        for (unsigned i = 0; i < length; ++i) reply[i] = rx[i + 1];
    }
    return HAL_OK;
}

HAL_StatusTypeDef REG_Write(uint8_t reg, uint8_t value, uint8_t *status)
{
    if (!status || reg > 0x1F) return HAL_ERROR;
    return Radio_Command(0x20 | reg, &value, nullptr, 1, status);
}

HAL_StatusTypeDef REG_Read(uint8_t reg, uint8_t *value)
{
    if (!value || reg > 0x1F) return HAL_ERROR;
    return Radio_Command(reg, nullptr, value, 1, nullptr);
}
