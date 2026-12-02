/*
 * Two simulated devices talk over a noisy serial wire.
 *
 *   Node A --link_send--> [wire: random bit flips] --> B's RX ring buffer
 *   Node A <--- ACKs ---- [wire: random bit flips] <-- B
 *
 * Each node's RX ring buffer plays the role of a UART receive interrupt;
 * the main loop drains it into the link layer, exactly as on a real MCU.
 *
 * Usage: demo [bit_error_rate]   (default 0.001)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "link.h"
#include "ringbuf.h"

#define MESSAGES    500U
#define MAX_TIME_MS 600000U

typedef struct node {
    link_t link;
    ringbuf_t rx_fifo;
    uint8_t fifo_mem[256];
    struct node *peer;
} node_t;

static double bit_error_rate;
static uint32_t rng_state = 0x12345678U;   /* fixed seed: reproducible runs */
static uint32_t bits_flipped, delivered, corrupted;
static long last_index = -1;

static uint32_t rng(void)
{
    rng_state ^= rng_state << 13;
    rng_state ^= rng_state >> 17;
    rng_state ^= rng_state << 5;
    return rng_state;
}

static void wire_tx(const uint8_t *data, size_t len, void *ctx)
{
    node_t *peer = ((node_t *)ctx)->peer;

    for (size_t i = 0; i < len; i++) {
        uint8_t b = data[i];

        for (int bit = 0; bit < 8; bit++) {
            if ((double)rng() / UINT32_MAX < bit_error_rate) {
                b ^= (uint8_t)(1U << bit);
                bits_flipped++;
            }
        }
        (void)ringbuf_put(&peer->rx_fifo, b);   /* full FIFO drops, like a UART overrun */
    }
}

/* Accept only an intact "MSG nnnn" whose index is newer than the last one. */
static void on_receive(const uint8_t *data, size_t len, void *ctx)
{
    char text[16] = { 0 }, expected[16];
    unsigned index = 0;

    (void)ctx;
    memcpy(text, data, (len < sizeof text - 1) ? len : sizeof text - 1);
    if ((sscanf(text, "MSG %4u", &index) == 1) &&
        (snprintf(expected, sizeof expected, "MSG %04u", index) == (int)len) &&
        (memcmp(data, expected, len) == 0) && ((long)index > last_index)) {
        last_index = (long)index;
        delivered++;
    } else {
        corrupted++;
    }
}

static void pump(node_t *n)
{
    uint8_t byte;

    while (ringbuf_get(&n->rx_fifo, &byte)) {
        link_input(&n->link, byte);
    }
}

static void node_init(node_t *n, node_t *peer)
{
    (void)ringbuf_init(&n->rx_fifo, n->fifo_mem, sizeof n->fifo_mem);
    link_init(&n->link, wire_tx, on_receive, n);
    n->peer = peer;
}

int main(int argc, char **argv)
{
    static node_t a, b;
    uint32_t queued = 0, now;
    char msg[16];

    bit_error_rate = (argc > 1) ? atof(argv[1]) : 1e-3;
    node_init(&a, &b);
    node_init(&b, &a);

    for (now = 0; now < MAX_TIME_MS; now++) {
        if (!a.link.busy && queued < MESSAGES) {
            int n = snprintf(msg, sizeof msg, "MSG %04u", (unsigned)queued);
            (void)link_send(&a.link, (const uint8_t *)msg, (size_t)n, now);
            queued++;
        }
        pump(&b);
        pump(&a);
        link_poll(&a.link, now);
        if (queued == MESSAGES && !a.link.busy) {
            break;
        }
    }

    printf("Bit error rate        : %g (%u bits flipped)\n", bit_error_rate, (unsigned)bits_flipped);
    printf("Messages delivered    : %u / %u, intact and in order\n", (unsigned)delivered, MESSAGES);
    printf("Corrupted deliveries  : %u\n", (unsigned)corrupted);
    printf("Lost (not delivered)  : %u\n", (unsigned)(MESSAGES - delivered));
    printf("Frames rejected (CRC) : %u data, %u ack\n",
           (unsigned)b.link.stats.frame_errors, (unsigned)a.link.stats.frame_errors);
    printf("Retransmissions       : %u\n", (unsigned)a.link.stats.retransmits);
    printf("Duplicates discarded  : %u\n", (unsigned)b.link.stats.duplicates);
    printf("Messages given up     : %u\n", (unsigned)a.link.stats.failed);
    printf("Simulated time        : %u ms\n", (unsigned)now);

    /* Pass: nothing corrupted, and no message lost without the sender knowing.
     * (A given-up message may still have arrived if only its ACKs were lost.) */
    return (corrupted == 0U && (MESSAGES - delivered) <= a.link.stats.failed) ? EXIT_SUCCESS
                                                                             : EXIT_FAILURE;
}
