#include "link.h"

#define HDR_ACK  0x80U
#define HDR_SEQ  0x7FU
#define SEQ_NONE 0xFFU

static void send_ack(const link_t *l, uint8_t seq)
{
    uint8_t hdr = (uint8_t)(HDR_ACK | seq);
    uint8_t out[FRAME_MAX_ENCODED];
    size_t n = frame_encode(&hdr, 1U, out, sizeof out);

    l->tx(out, n, l->ctx);
}

static void next_message(link_t *l)
{
    l->busy = false;
    l->tx_seq = (uint8_t)((l->tx_seq + 1U) & HDR_SEQ);
}

static void handle_frame(link_t *l, const uint8_t *p, size_t len)
{
    uint8_t seq = (uint8_t)(p[0] & HDR_SEQ);

    if ((p[0] & HDR_ACK) != 0U) {
        if (l->busy && (seq == l->tx_seq)) {
            next_message(l);
        }
    } else {
        /* Always ACK, even duplicates: the previous ACK may have been lost. */
        send_ack(l, seq);
        if (seq != l->rx_last) {
            l->rx_last = seq;
            l->rx(&p[1], len - 1U, l->ctx);
        } else {
            l->stats.duplicates++;
        }
    }
}

void link_init(link_t *l, link_tx_t tx, link_rx_t rx, void *ctx)
{
    *l = (link_t){ .tx = tx, .rx = rx, .ctx = ctx, .rx_last = SEQ_NONE };
    frame_decoder_init(&l->dec);
}

bool link_send(link_t *l, const uint8_t *data, size_t len, uint32_t now_ms)
{
    bool ok = !l->busy && (len <= LINK_MAX_DATA);

    if (ok) {
        uint8_t payload[FRAME_MAX_PAYLOAD];

        payload[0] = l->tx_seq;
        for (size_t i = 0U; i < len; i++) {
            payload[i + 1U] = data[i];
        }
        l->frame_len = frame_encode(payload, len + 1U, l->frame, sizeof l->frame);
        l->tx(l->frame, l->frame_len, l->ctx);
        l->sent_at = now_ms;
        l->retries = 0U;
        l->busy = true;
        l->stats.sent++;
    }
    return ok;
}

void link_input(link_t *l, uint8_t byte)
{
    size_t len = 0U;
    frame_status_t status = frame_decode(&l->dec, byte, &len);

    if ((status == FRAME_OK) && (len != 0U)) {
        handle_frame(l, l->dec.buf, len);
    } else if (status == FRAME_ERROR) {
        l->stats.frame_errors++;
    } else {
        /* frame in progress or empty: nothing to do */
    }
}

void link_poll(link_t *l, uint32_t now_ms)
{
    /* Unsigned subtraction keeps the timeout correct across timer wrap. */
    if (l->busy && ((now_ms - l->sent_at) >= LINK_TIMEOUT_MS)) {
        if (l->retries < LINK_MAX_RETRIES) {
            l->tx(l->frame, l->frame_len, l->ctx);
            l->sent_at = now_ms;
            l->retries++;
            l->stats.retransmits++;
        } else {
            l->stats.failed++;
            next_message(l);
        }
    }
}
