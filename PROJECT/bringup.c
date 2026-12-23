#include "bringup.h"
#include "debug.h"
#include "radio.h"
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

enum {
    DEBOUNCE_MS = 20,
    RADIO_STARTUP_MS = 110,
    PROBE_PERIOD_MS = 1000,
    CONFIG_REG = 0x00,
    EN_CRC = 1u << 3,
    PWR_UP = 1u << 1,
    PRIM_RX = 1u << 0,
};

/* Button lettering follows the schematic, not GPIO bit order. All five
 * switches connect to 3V3 when pressed and have external pull-downs. */
static const uint16_t pins[] = {
    GPIO_PIN_6, GPIO_PIN_7, GPIO_PIN_3, GPIO_PIN_4, GPIO_PIN_5
};
enum { BUTTON_COUNT = sizeof pins / sizeof pins[0] };

typedef struct {
    uint32_t changed_ms;
    bool candidate;
    bool pressed;
} Button;

static BoardRole role;
static Button buttons[BUTTON_COUNT];
static uint32_t last_probe_ms;
static uint32_t probe_count;
static uint32_t failures;
static bool reading_back;
static uint8_t expected;
static uint8_t radio_status;

/* At 9600 baud a line can take tens of milliseconds to send. Queue whole
 * records and drain one byte per poll so logging can't mask a short press.
 * Both ends run in main, so no interrupt or locking protocol is needed. */
static struct {
    char bytes[256];
    unsigned head;
    unsigned used;
    unsigned dropped;
} log_queue;

static void queue_line(const char *line, int length)
{
    if (length <= 0 || (size_t)length > sizeof log_queue.bytes - log_queue.used) {
        ++log_queue.dropped;
        return;
    }
    for (int i = 0; i < length; ++i) {
        unsigned tail = (log_queue.head + log_queue.used) % sizeof log_queue.bytes;
        log_queue.bytes[tail] = line[i];
        ++log_queue.used;
    }
}

static void log_message(const char *format, ...)
{
    char line[112];
    va_list args;
    va_start(args, format);
    const int length = vsnprintf(line, sizeof line, format, args);
    va_end(args);
    if (length > 0 && (size_t)length < sizeof line) queue_line(line, length);
    else ++log_queue.dropped;
}

static void drain_uart(void)
{
    if (log_queue.used && __HAL_UART_GET_FLAG(&huart1, UART_FLAG_TXE)) {
        huart1.Instance->TDR = (uint8_t)log_queue.bytes[log_queue.head];
        log_queue.head = (log_queue.head + 1u) % sizeof log_queue.bytes;
        --log_queue.used;
    }
}

static void scan_buttons(uint32_t now)
{
    const uint32_t inputs = GPIOB->IDR;
    for (unsigned i = 0; i < BUTTON_COUNT; ++i) {
        Button *b = &buttons[i];
        const bool high = (inputs & pins[i]) != 0;
        if (high != b->candidate) {
            b->candidate = high;
            b->changed_ms = now;
        } else if (high != b->pressed && now - b->changed_ms >= DEBOUNCE_MS) {
            // Debounce both edges independently. Holding a key emits no repeats.
            b->pressed = high;
            const char key = (char)('A' + i);
            if (role == ROLE_TX) {
                if (high && !Radio_Queue(key)) log_message("TX busy button=%c\r\n", key);
            } else {
                log_message("button=%c state=%s\r\n", key, high ? "down" : "up");
            }
        }
    }
}

static void report_probe(const char *result, int actual)
{
    if (actual != expected) ++failures;
    if (actual >= 0) {
        log_message("probe=%lu %s write=%02X read=%02X status=%02X fail=%lu drop=%u\r\n",
                     (unsigned long)probe_count, result, (unsigned)expected,
                     (unsigned)actual, (unsigned)radio_status, (unsigned long)failures,
                     log_queue.dropped);
    } else {
        // Do not present stale receive bytes as measurements after an SPI error.
        log_message("probe=%lu %s fail=%lu drop=%u\r\n",
                     (unsigned long)probe_count, result, (unsigned long)failures,
                     log_queue.dropped);
    }
}

static void probe_radio(uint32_t now)
{
    // Unsigned elapsed time remains correct across the HAL tick rollover.
    const uint32_t elapsed = now - last_probe_ms;
    if (reading_back) {
        if (elapsed < 5u) return; // Preserve the original settling interval.
        reading_back = false;
        uint8_t actual;
        if (REG_Read(CONFIG_REG, &actual) != HAL_OK) {
            report_probe("SPI_READ_ERROR", -1);
        } else {
            report_probe(actual == expected ? "OK" : "MISMATCH", actual);
        }
        return;
    }

    if (elapsed < (probe_count ? PROBE_PERIOD_MS : RADIO_STARTUP_MS)) return;
    last_probe_ms = now;
    ++probe_count;
    // Exercise both values of PRIM_RX with CE low. No RF packet is sent.
    expected = EN_CRC | PWR_UP | ((probe_count & 1u) ? 0u : PRIM_RX);
    if (REG_Write(CONFIG_REG, expected, &radio_status) != HAL_OK) {
        report_probe("SPI_WRITE_ERROR", -1);
        return;
    }
    reading_back = true;
}

static void report_radio(RadioEvent event)
{
    switch (event.result) {
    case RADIO_IDLE:
        return;
    case RADIO_READY:
        log_message("%s ready\r\n", role == ROLE_TX ? "TX" : "RX");
        break;
    case RADIO_ACK:
    case RADIO_NO_ACK:
        log_message("TX seq=%u button=%c %s retries=%u drop=%u\r\n",
                    (unsigned)event.sequence, event.button,
                    event.result == RADIO_ACK ? "ACK" : "NO_ACK",
                    (unsigned)event.retries, log_queue.dropped);
        break;
    case RADIO_RECEIVED:
        log_message("RX seq=%u button=%c drop=%u\r\n",
                    (unsigned)event.sequence, event.button, log_queue.dropped);
        break;
    case RADIO_INVALID:
        log_message("RX invalid frame\r\n");
        break;
    case RADIO_FAULT:
    case RADIO_TIMEOUT:
        log_message("radio %s, resetting\r\n",
                    event.result == RADIO_FAULT ? "fault" : "timeout");
        break;
    }
}

void Bringup_Init(uint32_t now_ms, BoardRole board_role)
{
    role = board_role;
    GPIO_InitTypeDef input = {0};
    for (unsigned i = 0; i < BUTTON_COUNT; ++i) input.Pin |= pins[i];
    input.Mode = GPIO_MODE_INPUT;
    input.Pull = GPIO_NOPULL;
    HAL_GPIO_Init(GPIOB, &input);
    HAL_GPIO_WritePin(CE_GPIO_Port, CE_Pin, GPIO_PIN_RESET);
    memset(buttons, 0, sizeof buttons);
    memset(&log_queue, 0, sizeof log_queue);
    last_probe_ms = now_ms;
    probe_count = failures = 0;
    reading_back = false;
    if (role != ROLE_DIAGNOSTIC) Radio_Init(now_ms, role == ROLE_RX);
}

void Bringup_Poll(uint32_t now_ms)
{
    drain_uart();
    if (role != ROLE_RX) scan_buttons(now_ms);
    // Only the diagnostic build may overwrite CONFIG during normal operation.
    if (role == ROLE_DIAGNOSTIC) probe_radio(now_ms);
    else report_radio(Radio_Poll(now_ms));
}
