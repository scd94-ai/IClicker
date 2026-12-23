#include "debug.h"

namespace {
constexpr uint8_t address_mask = 0x1F;
constexpr uint8_t write_register = 0x20;
constexpr uint8_t dummy = 0xFF;
// Two bytes take about 11 us at 1.5 MHz. Bound stalls on a failed bus.
constexpr uint32_t timeout_ms = 2;

HAL_StatusTypeDef transfer(uint8_t command, uint8_t data, uint8_t *rx)
{
    uint8_t tx[] = {command, data};
    // CSN frames both bytes as one command. Release it even on timeout.
    HAL_GPIO_WritePin(SPI1_CSN_GPIO_Port, SPI1_CSN_Pin, GPIO_PIN_RESET);
    const auto result = HAL_SPI_TransmitReceive(&hspi1, tx, rx, sizeof(tx), timeout_ms);
    HAL_GPIO_WritePin(SPI1_CSN_GPIO_Port, SPI1_CSN_Pin, GPIO_PIN_SET);
    return result;
}
} // namespace

HAL_StatusTypeDef REG_Write(uint8_t reg, uint8_t value, uint8_t *status)
{
    if (!status || reg > address_mask) return HAL_ERROR;

    uint8_t rx[2];
    const auto result = transfer(write_register | reg, value, rx);
    if (result == HAL_OK) *status = rx[0];
    return result;
}

HAL_StatusTypeDef REG_Read(uint8_t reg, uint8_t *value)
{
    if (!value || reg > address_mask) return HAL_ERROR;

    // The command clocks out STATUS. The dummy byte clocks out register data.
    uint8_t rx[2];
    const auto result = transfer(reg, dummy, rx);
    if (result == HAL_OK) *value = rx[1];
    return result;
}
