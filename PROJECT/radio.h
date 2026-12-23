#ifndef ICLICKER_RADIO_H
#define ICLICKER_RADIO_H

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    RADIO_IDLE, RADIO_READY, RADIO_ACK, RADIO_NO_ACK, RADIO_RECEIVED,
    RADIO_INVALID, RADIO_FAULT, RADIO_TIMEOUT
} RadioResult;

typedef struct {
    RadioResult result;
    char button;
    uint8_t sequence;
    uint8_t retries;
} RadioEvent;

/* Foreground only. One radio per board. Poll frequently to service both
 * the TX pulse and the RX FIFO. Queue accepts A-E only on a ready sender. */
void Radio_Init(uint32_t now, bool receiver);
bool Radio_Queue(char button);
RadioEvent Radio_Poll(uint32_t now);

#endif
