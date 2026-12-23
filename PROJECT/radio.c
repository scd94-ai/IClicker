#include "radio.h"
#include "debug.h"
#include <string.h>

/* nRF24L01 product specification, SPI commands and register map. */
enum {
    CONFIG = 0x00, EN_AA = 0x01, EN_RXADDR = 0x02, SETUP_AW = 0x03,
    SETUP_RETR = 0x04, RF_CH = 0x05, RF_SETUP = 0x06, STATUS_REG = 0x07,
    OBSERVE_TX = 0x08, RX_ADDR_P0 = 0x0A, TX_ADDR = 0x10, RX_PW_P0 = 0x11,
    FIFO_STATUS = 0x17, W_REGISTER = 0x20, R_RX_PAYLOAD = 0x61,
    W_TX_PAYLOAD = 0xA0, FLUSH_TX = 0xE1, FLUSH_RX = 0xE2,
    MAX_RT = 0x10, TX_DS = 0x20, RX_DR = 0x40, RX_EMPTY = 1,
    CRC16 = 0x0C, POWER_UP = 2, PRIMARY_RX = 1,
    FRAME_SIZE = 4, MAGIC = 0x49, VERSION = 1, QUEUE_SIZE = 8,
    RESET_MS = 110, WAKE_MS = 4, CE_MS = 2, TIMEOUT_MS = 25
};

static const uint8_t address[] = {0xD3, 0x6B, 0x92, 0xC7, 0x35};
typedef enum { RESET_WAIT, WAKING, LISTENING, READY_TX, PULSE, WAIT_ACK } State;

static struct {
    State state;
    bool receiver;
    uint32_t since;
    char queue[QUEUE_SIZE];
    unsigned head, count;
    uint8_t sequence;
} link;

static void ce(GPIO_PinState level)
{
    HAL_GPIO_WritePin(CE_GPIO_Port, CE_Pin, level);
}

static bool write_reg(uint8_t reg, uint8_t value)
{
    uint8_t status;
    return REG_Write(reg, value, &status) == HAL_OK;
}

static bool set_checked(uint8_t reg, uint8_t value)
{
    uint8_t actual;
    return write_reg(reg, value) && REG_Read(reg, &actual) == HAL_OK && actual == value;
}

static bool set_address(uint8_t reg)
{
    uint8_t actual[sizeof address];
    return Radio_Command(W_REGISTER | reg, address, NULL, sizeof address, NULL) == HAL_OK
        && Radio_Command(reg, NULL, actual, sizeof actual, NULL) == HAL_OK
        && memcmp(address, actual, sizeof address) == 0;
}

static bool flush(uint8_t command)
{
    return Radio_Command(command, NULL, NULL, 0, NULL) == HAL_OK;
}

static bool set_rf_setup(void)
{
    // 1 Mbps, -18 dBm. Bit 0 controls LNA gain on the original part but
    // is obsolete on the plus variant. Only check the rate and power bits.
    uint8_t actual;
    return write_reg(RF_SETUP, 0x01) && REG_Read(RF_SETUP, &actual) == HAL_OK
        && (actual & 0x2E) == 0;
}

static bool configure(void)
{
    // Start from standby/power-down even after an MCU-only reset. Pipe 0
    // on the sender must match TX_ADDR for hardware ACK reception.
    return set_checked(CONFIG, CRC16)
        && set_checked(SETUP_AW, 3)       // five address bytes, LSB first
        && set_checked(EN_AA, 1)          // auto-ack on pipe 0 only
        && set_checked(EN_RXADDR, 1)
        && set_checked(SETUP_RETR, 0x35)  // 1 ms delay, five retries
        && set_checked(RF_CH, 42)
        && set_rf_setup()
        && set_address(TX_ADDR) && set_address(RX_ADDR_P0)
        && set_checked(RX_PW_P0, FRAME_SIZE)
        && flush(FLUSH_TX) && flush(FLUSH_RX)
        && write_reg(STATUS_REG, RX_DR | TX_DS | MAX_RT)
        && set_checked(CONFIG, CRC16 | POWER_UP | (link.receiver ? PRIMARY_RX : 0));
}

void Radio_Init(uint32_t now, bool receiver)
{
    ce(GPIO_PIN_RESET);
    memset(&link, 0, sizeof link);
    link.receiver = receiver;
    link.since = now;
    link.state = RESET_WAIT;
}

static RadioEvent recover(uint32_t now, RadioResult error)
{
    // Delivery is uncertain. Drop pending input instead of replaying a
    // stale answer when the device reconnects. Preserve sequence numbers.
    ce(GPIO_PIN_RESET);
    link.state = RESET_WAIT;
    link.since = now;
    link.count = 0;
    return (RadioEvent){.result = error};
}

bool Radio_Queue(char button)
{
    if (button < 'A' || button > 'E' || link.count == QUEUE_SIZE) return false;
    if (link.state != READY_TX && link.state != PULSE && link.state != WAIT_ACK)
        return false;

    link.queue[(link.head + link.count) % QUEUE_SIZE] = button;
    ++link.count;
    return true;
}

static RadioEvent receive_one(uint32_t now)
{
    // Check the FIFO itself. A second payload may have arrived before we
    // cleared RX_DR for the first one, leaving no new interrupt edge.
    uint8_t fifo;
    if (REG_Read(FIFO_STATUS, &fifo) != HAL_OK || (fifo & 0x80))
        return recover(now, RADIO_FAULT);
    if (fifo & RX_EMPTY) return (RadioEvent){0};

    uint8_t frame[FRAME_SIZE];
    if (Radio_Command(R_RX_PAYLOAD, NULL, frame, FRAME_SIZE, NULL) != HAL_OK ||
        !write_reg(STATUS_REG, RX_DR)) return recover(now, RADIO_FAULT);
    if (frame[0] != MAGIC || frame[1] != VERSION || frame[3] < 'A' || frame[3] > 'E')
        return (RadioEvent){.result = RADIO_INVALID};

    return (RadioEvent){.result = RADIO_RECEIVED, .sequence = frame[2],
                        .button = (char)frame[3]};
}

static RadioEvent finish_tx(uint32_t now)
{
    uint8_t status, observe;
    if (REG_Read(STATUS_REG, &status) != HAL_OK || (status & 0x80))
        return recover(now, RADIO_FAULT);
    if (!(status & (TX_DS | MAX_RT))) {
        if (now - link.since >= TIMEOUT_MS) return recover(now, RADIO_TIMEOUT);
        return (RadioEvent){0};
    }

    // MAX_RT leaves the unacknowledged payload at the head of TX FIFO.
    // Clear the sticky IRQ and discard it before accepting the next press.
    const bool failed = (status & MAX_RT) != 0;
    if (REG_Read(OBSERVE_TX, &observe) != HAL_OK ||
        !write_reg(STATUS_REG, MAX_RT | TX_DS) || (failed && !flush(FLUSH_TX)))
        return recover(now, RADIO_FAULT);

    RadioEvent event = {.result = failed ? RADIO_NO_ACK : RADIO_ACK,
                        .button = link.queue[link.head], .sequence = link.sequence,
                        .retries = observe & 0x0F};
    link.head = (link.head + 1u) % QUEUE_SIZE;
    --link.count;
    link.state = READY_TX;
    return event;
}

RadioEvent Radio_Poll(uint32_t now)
{
    const uint32_t elapsed = now - link.since;
    switch (link.state) {
    case RESET_WAIT:
        if (elapsed < RESET_MS) break;
        if (!configure()) return recover(now, RADIO_FAULT);
        link.since = now;
        link.state = WAKING;
        break;
    case WAKING:
        if (elapsed < WAKE_MS) break;
        if (link.receiver) ce(GPIO_PIN_SET);
        link.state = link.receiver ? LISTENING : READY_TX;
        link.since = now;
        return (RadioEvent){.result = RADIO_READY};
    case LISTENING:
        if (elapsed == 0) break;
        link.since = now;
        return receive_one(now);
    case READY_TX: {
        if (!link.count) break;
        uint8_t frame[] = {MAGIC, VERSION, ++link.sequence, (uint8_t)link.queue[link.head]};
        if (Radio_Command(W_TX_PAYLOAD, frame, NULL, sizeof frame, NULL) != HAL_OK)
            return recover(now, RADIO_FAULT);
        ce(GPIO_PIN_SET);
        link.since = now;
        link.state = PULSE;
        break;
    }
    case PULSE:
        // Two tick boundaries leave at least one full millisecond even
        // when CE rises immediately before a tick. Load only one payload.
        if (elapsed >= CE_MS) {
            ce(GPIO_PIN_RESET);
            link.state = WAIT_ACK;
        }
        break;
    case WAIT_ACK:
        return finish_tx(now);
    }
    return (RadioEvent){0};
}
