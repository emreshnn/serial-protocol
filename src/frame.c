#include "frame.h"
#include "crc.h"

#define ESC_XOR 0x20U

static void put_stuffed(uint8_t *out, size_t *n, uint8_t byte)
{
    if ((byte == FRAME_FLAG) || (byte == FRAME_ESC)) {
        out[*n] = FRAME_ESC;
        out[*n + 1U] = (uint8_t)(byte ^ ESC_XOR);
        *n += 2U;
    } else {
        out[*n] = byte;
        *n += 1U;
    }
}

size_t frame_encode(const uint8_t *payload, size_t len, uint8_t *out, size_t out_size)
{
    size_t n = 0U;

    /* Requiring worst-case space up front removes per-byte bounds checks. */
    if ((len <= FRAME_MAX_PAYLOAD) && (out_size >= FRAME_MAX_ENCODED)) {
        uint16_t crc = crc16_ccitt(payload, len, CRC16_INIT);

        out[n] = FRAME_FLAG;
        n++;
        for (size_t i = 0U; i < len; i++) {
            put_stuffed(out, &n, payload[i]);
        }
        put_stuffed(out, &n, (uint8_t)(crc >> 8U));
        put_stuffed(out, &n, (uint8_t)(crc & 0xFFU));
        out[n] = FRAME_FLAG;
        n++;
    }
    return n;
}

void frame_decoder_init(frame_decoder_t *d)
{
    d->len = 0U;
    d->escaped = false;
    d->overflow = false;
}

frame_status_t frame_decode(frame_decoder_t *d, uint8_t byte, size_t *len)
{
    frame_status_t status = FRAME_NONE;

    if (byte == FRAME_FLAG) {
        if (d->len != 0U) {
            /* CRC over payload + its own CRC leaves a zero remainder. */
            bool ok = !d->overflow && !d->escaped && (d->len >= 2U) &&
                      (crc16_ccitt(d->buf, d->len, CRC16_INIT) == 0U);

            if (ok) {
                *len = d->len - 2U;
                status = FRAME_OK;
            } else {
                status = FRAME_ERROR;
            }
        }
        frame_decoder_init(d);
    } else if (byte == FRAME_ESC) {
        d->escaped = true;
    } else {
        uint8_t b = d->escaped ? (uint8_t)(byte ^ ESC_XOR) : byte;

        d->escaped = false;
        if (d->len < sizeof d->buf) {
            d->buf[d->len] = b;
            d->len++;
        } else {
            d->overflow = true;
        }
    }
    return status;
}
