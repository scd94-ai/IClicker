#include "bringup.h"
#include "debug.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

GPIO_TypeDef port_b;
SPI_HandleTypeDef hspi1;
static USART_TypeDef serial;
UART_HandleTypeDef huart1 = {&serial};
static unsigned transfers;
static GPIO_PinState csn = GPIO_PIN_SET;
static uint8_t tx[2], reply;
static HAL_StatusTypeDef spi_result;
static char output[1024];
static size_t used;

void HAL_GPIO_Init(GPIO_TypeDef *port, GPIO_InitTypeDef *input)
{
    assert(port == GPIOB && input->Pin == 0xF8);
    assert(input->Mode == GPIO_MODE_INPUT && input->Pull == GPIO_NOPULL);
}

void HAL_GPIO_WritePin(GPIO_TypeDef *port, uint16_t pin, GPIO_PinState state)
{
    assert(port == GPIOB);
    if (pin == CE_Pin) {
        assert(state == GPIO_PIN_RESET);
    } else {
        assert(pin == SPI1_CSN_Pin && state != csn);
        csn = state;
    }
}

HAL_StatusTypeDef HAL_SPI_TransmitReceive(SPI_HandleTypeDef *spi, uint8_t *data,
                                         uint8_t *rx, uint16_t size, uint32_t timeout)
{
    assert(spi == &hspi1 && size == 2 && csn == GPIO_PIN_RESET);
    assert(timeout > 0 && timeout <= 5);
    ++transfers;
    memcpy(tx, data, sizeof tx);
    rx[0] = 0x0E;
    rx[1] = reply;
    return spi_result;
}

static void start(uint32_t now)
{
    transfers = 0;
    used = 0;
    output[0] = '\0';
    port_b.IDR = 0;
    serial.ISR = UART_FLAG_TXE;
    spi_result = HAL_OK;
    reply = 0x0A;
    Bringup_Init(now, ROLE_DIAGNOSTIC);
}

static void poll_at(uint32_t now)
{
    serial.TDR = UINT32_MAX;
    Bringup_Poll(now);
    assert(csn == GPIO_PIN_SET);
    if (serial.TDR != UINT32_MAX) {
        assert(serial.ISR & UART_FLAG_TXE);
        assert(used + 1 < sizeof output);
        output[used++] = (char)serial.TDR;
        output[used] = '\0';
    }
}

static void drain(uint32_t now)
{
    for (unsigned i = 0; i < 260; ++i) poll_at(now);
}

static void test_registers(void)
{
    start(0);
    uint8_t value = 0;
    assert(REG_Write(5, 42, &value) == HAL_OK && value == 0x0E);
    assert(tx[0] == 0x25 && tx[1] == 42);
    assert(REG_Read(5, &value) == HAL_OK && value == 0x0A);
    assert(tx[0] == 5 && tx[1] == 0xFF);
    assert(REG_Write(32, 1, &value) == HAL_ERROR);
    assert(REG_Read(0, NULL) == HAL_ERROR && transfers == 2);
    spi_result = HAL_TIMEOUT;
    value = 0xAF;
    assert(REG_Write(0, 1, &value) == HAL_TIMEOUT && value == 0xAF);
    assert(REG_Read(0, &value) == HAL_TIMEOUT && value == 0xAF);
    assert(csn == GPIO_PIN_SET);
}

static void test_probe(void)
{
    const uint32_t boot = UINT32_MAX - 112u;
    start(boot);
    poll_at(boot + 109u);
    assert(transfers == 0);
    poll_at(boot + 110u);
    assert(transfers == 1 && tx[0] == 0x20 && tx[1] == 0x0A);
    poll_at(boot + 114u);
    assert(transfers == 1);
    drain(boot + 115u);
    assert(transfers == 2 && tx[0] == 0 && tx[1] == 0xFF);
    assert(strcmp(output, "probe=1 OK write=0A read=0A status=0E fail=0 drop=0\r\n") == 0);
    poll_at(boot + 1110u);
    assert(tx[1] == 0x0B);
    drain(boot + 1115u);
    assert(strstr(output, "probe=2 MISMATCH write=0B read=0A status=0E fail=1"));
    spi_result = HAL_BUSY;
    drain(boot + 2110u);
    assert(transfers == 5 && strstr(output, "probe=3 SPI_WRITE_ERROR fail=2"));
    spi_result = HAL_OK;
    poll_at(boot + 3110u);
    spi_result = HAL_TIMEOUT;
    drain(boot + 3115u);
    assert(strstr(output, "probe=4 SPI_READ_ERROR fail=3"));
    spi_result = HAL_OK;
    poll_at(boot + 4110u);
    drain(boot + 4115u);
    assert(strstr(output, "probe=5 OK write=0A read=0A status=0E fail=3"));
}

static void test_buttons(void)
{
    const uint32_t boot = UINT32_MAX - 10u;
    start(boot);
    port_b.IDR = GPIO_PIN_6;
    poll_at(boot);
    port_b.IDR = 0;
    poll_at(boot + 3u);
    port_b.IDR = GPIO_PIN_6 | GPIO_PIN_4;
    poll_at(boot + 6u);
    drain(boot + 25u);
    assert(used == 0);
    drain(boot + 26u);
    drain(boot + 50u);
    assert(strcmp(output, "button=A state=down\r\nbutton=D state=down\r\n") == 0);
    port_b.IDR = GPIO_PIN_4 | GPIO_PIN_7 | GPIO_PIN_3 | GPIO_PIN_5;
    poll_at(boot + 51u);
    drain(boot + 71u);
    assert(strcmp(output, "button=A state=down\r\nbutton=D state=down\r\n"
                  "button=A state=up\r\nbutton=B state=down\r\n"
                  "button=C state=down\r\nbutton=E state=down\r\n") == 0);
}

static void test_button_mapping(void)
{
    // Each physical pin must produce the matching label, including a press
    // that starts before the CONFIG write and settles during readback.
    const uint16_t inputs[] = {GPIO_PIN_6, GPIO_PIN_7, GPIO_PIN_3, GPIO_PIN_4, GPIO_PIN_5};
    for (unsigned i = 0; i < sizeof inputs / sizeof inputs[0]; ++i) {
        start(0);
        port_b.IDR = inputs[i];
        poll_at(92);
        poll_at(110);
        poll_at(112);
        drain(115);
        char expected[] = "button=A state=down\r\nprobe=1 OK write=0A read=0A status=0E fail=0 drop=0\r\n";
        expected[7] = (char)('A' + i);
        assert(strcmp(output, expected) == 0);
    }
}

static void test_uart_backpressure(void)
{
    start(0);
    serial.ISR = 0;
    for (uint32_t i = 0; i < 3; ++i) {
        port_b.IDR ^= 0xF8;
        poll_at(i * 25);
        poll_at(i * 25 + 20);
    }
    assert(used == 0);
    serial.ISR = UART_FLAG_TXE;
    drain(90);
    // Five presses, five releases, two presses fit. Three records were dropped.
    assert(used == 7 * strlen("button=A state=down\r\n") + 5 * strlen("button=A state=up\r\n"));
    poll_at(110);
    drain(115);
    assert(strstr(output, "\r\nprobe=1 OK write=0A read=0A status=0E fail=0 drop=3\r\n"));
}

int main(void)
{
    test_registers();
    test_probe();
    test_buttons();
    test_button_mapping();
    test_uart_backpressure();
    puts("PASS: SPI framing, CONFIG probes, buttons, UART backpressure");
    return 0;
}
