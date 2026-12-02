/**
 * @file  frame.h
 * @brief HDLC-style framing: flag delimiters, byte stuffing, CRC-16.
 *
 * Wire format:  0x7E | payload | CRC16 (big-endian) | 0x7E
 * Any 0x7E / 0x7D inside the frame is sent as 0x7D followed by (byte ^ 0x20),
 * so a flag on the wire always means a frame boundary. A receiver that joins
 * mid-stream or sees a corrupted frame resynchronises on the next flag.
 */
#ifndef FRAME_H
#define FRAME_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define FRAME_FLAG        0x7EU
#define FRAME_ESC         0x7DU
#define FRAME_MAX_PAYLOAD 64U
/** Worst case: every payload and CRC byte escaped, plus two flags. */
#define FRAME_MAX_ENCODED (2U + (2U * (FRAME_MAX_PAYLOAD + 2U)))

typedef enum {
    FRAME_NONE,     /**< frame still in progress */
    FRAME_OK,       /**< complete frame, CRC valid */
    FRAME_ERROR     /**< complete frame rejected (CRC, overflow, bad escape) */
} frame_status_t;

typedef struct {
    uint8_t buf[FRAME_MAX_PAYLOAD + 2U];    /**< payload + CRC */
    size_t len;
    bool escaped;
    bool overflow;
} frame_decoder_t;

/**
 * @param out_size must be at least FRAME_MAX_ENCODED.
 * @return encoded length, or 0 if the payload or the buffer is too large/small.
 */
size_t frame_encode(const uint8_t *payload, size_t len, uint8_t *out, size_t out_size);

void frame_decoder_init(frame_decoder_t *d);

/**
 * Feed one received byte. On FRAME_OK the payload is in d->buf and its length
 * in *len; it stays valid until the next call.
 */
frame_status_t frame_decode(frame_decoder_t *d, uint8_t byte, size_t *len);

#endif /* FRAME_H */
