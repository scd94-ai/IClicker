#include "bringup.h"
#include "debug.h"
#include "radio.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

/* Model the SPI-visible parts of one radio. Tests inject TX outcomes and
 * copy the captured payload to a fresh receiver, without simulating RF. */
GPIO_TypeDef port_b;
SPI_HandleTypeDef hspi1;
static USART_TypeDef serial;
UART_HandleTypeDef huart1 = {&serial};
static GPIO_PinState csn = GPIO_PIN_SET, ce;
static uint8_t reg[32][5], tx[4], packets[3][4];
static unsigned queued, sent, flushes;
static bool pending, fail_next;
static char log_text[512];
static size_t used;

void HAL_GPIO_Init(GPIO_TypeDef *port, GPIO_InitTypeDef *input)
{
    assert(port == GPIOB && input->Pin == 0xF8);
}

void HAL_GPIO_WritePin(GPIO_TypeDef *port, uint16_t pin, GPIO_PinState level)
{
    assert(port == GPIOB);
    if (pin == SPI1_CSN_Pin) {
        assert(level != csn);
        csn = level;
    } else {
        assert(pin == CE_Pin);
        ce = level;
        if (ce && !(reg[0][0] & 1)) {
            assert(pending);
            ++sent;
        }
    }
}

HAL_StatusTypeDef HAL_SPI_TransmitReceive(SPI_HandleTypeDef *spi, uint8_t *data,
                                         uint8_t *rx, uint16_t n, uint32_t timeout)
{
    assert(spi == &hspi1 && csn == GPIO_PIN_RESET && n && n <= 33 && timeout <= 5);
    if (fail_next) {
        fail_next = false;
        return HAL_TIMEOUT;
    }
    memset(rx, 0, n);
    rx[0] = reg[7][0];
    const uint8_t cmd = data[0];
    if (cmd < 0x40) {
        const uint8_t addr = cmd & 31;
        assert(n == (addr == 0x0A || addr == 0x10 ? 6 : 2));
        if (cmd & 0x20) {
            if (addr == 7) reg[7][0] &= (uint8_t)~data[1]; // write-one-to-clear
            else memcpy(reg[addr], data + 1, n - 1u);
        } else if (addr == 0x17) {
            rx[1] = queued ? 0x10 : 0x11;
        } else {
            memcpy(rx + 1, reg[addr], n - 1u);
        }
    } else if (cmd == 0xE1) {
        assert(n == 1 && !ce);
        ++flushes;
        pending = false;
    } else if (cmd == 0xE2) {
        assert(n == 1 && !ce);
        queued = 0;
    } else if (cmd == 0xA0) {
        assert(n == 5 && !pending && !ce && !(reg[7][0] & 0x30));
        memcpy(tx, data + 1, sizeof tx);
        pending = true;
    } else {
        assert(cmd == 0x61 && n == 5 && queued && ce);
        memcpy(rx + 1, packets[0], 4);
        --queued;
        memmove(packets, packets + 1, queued * sizeof packets[0]);
    }
    return HAL_OK;
}

static void poll(uint32_t now)
{
    serial.TDR = UINT32_MAX;
    Bringup_Poll(now);
    assert(csn == GPIO_PIN_SET);
    if (serial.TDR != UINT32_MAX) {
        assert(used + 1 < sizeof log_text);
        log_text[used++] = (char)serial.TDR;
        log_text[used] = 0;
    }
}

static void drain(uint32_t now)
{
    for (unsigned i = 0; i < 300; ++i) poll(now);
}

static void boot(BoardRole role, uint32_t t)
{
    memset(reg, 0, sizeof reg);
    port_b.IDR = 0;
    sent = flushes = 0;
    used = 0;
    serial.ISR = UART_FLAG_TXE;
    Bringup_Init(t, role);
    assert(!ce && !Radio_Queue('A'));
    poll(t + 109);
    assert(!reg[0][0]);
    poll(t + 110);
    assert(reg[0][0] == (role == ROLE_RX ? 0x0F : 0x0E));
    assert(reg[1][0] == 1 && reg[2][0] == 1 && reg[3][0] == 3);
    assert(reg[4][0] == 0x35 && reg[5][0] == 42 && reg[6][0] == 1);
    assert(!memcmp(reg[10], reg[16], 5) && reg[10][0] == 0xD3);
    assert(reg[17][0] == 4 && !ce);
    drain(t + 114);
    assert(ce == (role == ROLE_RX ? GPIO_PIN_SET : GPIO_PIN_RESET));
    assert(!strcmp(log_text, role == ROLE_RX ? "RX ready\r\n" : "TX ready\r\n"));
}

static void test_packet_path(void)
{
    boot(ROLE_TX, 0);
    port_b.IDR = GPIO_PIN_3; // button C
    poll(120);
    poll(139);
    assert(sent == 0);
    poll(140);
    assert(sent == 1 && ce && !memcmp(tx, (uint8_t[]){0x49, 1, 1, 'C'}, 4));
    reg[7][0] = 0x20; // TX_DS
    reg[8][0] = 2;
    pending = false;
    drain(142);
    assert(!ce && sent == 1 && strstr(log_text, "TX seq=1 button=C ACK retries=2"));
    drain(1200);
    assert(sent == 1 && reg[0][0] == 0x0E); // held button, no diagnostic CONFIG writes

    boot(ROLE_RX, 0);
    assert(!Radio_Queue('B'));
    memcpy(packets[0], tx, 4);
    memcpy(packets[1], tx, 4);
    packets[1][1] = 99; // unsupported version
    memcpy(packets[2], tx, 4);
    packets[2][2] = 2;
    packets[2][3] = 'D';
    queued = 3;
    reg[7][0] = 0x40;
    poll(115);
    assert(!reg[7][0] && queued == 2);
    poll(116);
    drain(117);
    assert(!queued && strstr(log_text, "RX seq=1 button=C drop=0\r\n"
                            "RX invalid frame\r\nRX seq=2 button=D drop=0"));
}

static void test_retry_and_recovery(void)
{
    const uint32_t t = UINT32_MAX - 120u;
    boot(ROLE_TX, t);
    assert(!Radio_Queue('F'));
    assert(Radio_Queue('B') && Radio_Queue('E'));
    poll(t + 120);
    reg[7][0] = 0x10; // MAX_RT leaves the payload pending
    reg[8][0] = 5;
    drain(t + 122);
    assert(flushes == 2 && sent == 2 && tx[3] == 'E' && tx[2] == 2);
    assert(strstr(log_text, "TX seq=1 button=B NO_ACK retries=5"));
    poll(t + 124);
    drain(t + 147);
    assert(!ce && strstr(log_text, "radio timeout, resetting"));
    fail_next = true;
    drain(t + 257);
    assert(!ce && strstr(log_text, "radio fault, resetting"));
    poll(t + 367);
    drain(t + 371);
    assert(!pending && sent == 2 && !ce);
    for (int i = 0; i < 8; ++i) assert(Radio_Queue('A'));
    assert(!Radio_Queue('B'));
    poll(t + 372);
    assert(sent == 3 && tx[2] == 3);
    assert(Radio_Command(0, NULL, NULL, 33, NULL) == HAL_ERROR);
}

int main(void)
{
    test_packet_path();
    test_retry_and_recovery();
    puts("PASS: TX to RX framing, ACK, retry limit, timeout, FIFO draining and recovery");
    return 0;
}
