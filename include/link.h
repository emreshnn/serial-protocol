/**
 * @file  link.h
 * @brief Reliable link layer: stop-and-wait ARQ.
 *
 * Each data frame carries a 7-bit sequence number and must be acknowledged.
 * No ACK within LINK_TIMEOUT_MS -> the frame is sent again, up to
 * LINK_MAX_RETRIES times. A repeated frame (its ACK was lost) is ACKed again
 * but not delivered twice.
 *
 * The receiver treats any sequence number different from the last one it
 * delivered as new. The sender advances the number even when it gives up,
 * so the two sides can never fall out of step and silently drop messages.
 *
 * Time is passed in by the caller, so the module has no OS or timer dependency.
 */
#ifndef LINK_H
#define LINK_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "frame.h"

#define LINK_MAX_DATA    (FRAME_MAX_PAYLOAD - 1U)   /**< one byte is the header */
#define LINK_TIMEOUT_MS  20U
#define LINK_MAX_RETRIES 5U

/** Called to put bytes on the wire (e.g. start a UART DMA transfer). */
typedef void (*link_tx_t)(const uint8_t *data, size_t len, void *ctx);
/** Called once per message received in order and intact. */
typedef void (*link_rx_t)(const uint8_t *data, size_t len, void *ctx);

typedef struct {
    uint32_t sent;
    uint32_t retransmits;
    uint32_t frame_errors;  /**< frames dropped by CRC / framing checks */
    uint32_t duplicates;    /**< repeated frames recognised and dropped */
    uint32_t failed;        /**< messages given up after all retries */
} link_stats_t;

typedef struct {
    link_tx_t tx;
    link_rx_t rx;
    void *ctx;
    frame_decoder_t dec;
    uint8_t frame[FRAME_MAX_ENCODED];   /**< kept for retransmission */
    size_t frame_len;
    uint32_t sent_at;
    uint8_t retries;
    uint8_t tx_seq;                     /**< 0..127 */
    uint8_t rx_last;                    /**< last delivered seq, 0xFF = none */
    bool busy;                          /**< waiting for an ACK */
    link_stats_t stats;
} link_t;

void link_init(link_t *l, link_tx_t tx, link_rx_t rx, void *ctx);

/** @return false if a message is still unacknowledged or len > LINK_MAX_DATA. */
bool link_send(link_t *l, const uint8_t *data, size_t len, uint32_t now_ms);

/** Feed one received byte (typically drained from a UART RX ring buffer). */
void link_input(link_t *l, uint8_t byte);

/** Call periodically; handles retransmission timeouts. */
void link_poll(link_t *l, uint32_t now_ms);

#endif /* LINK_H */
