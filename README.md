# serial-protocol

[![CI](https://github.com/emreshnn/serial-protocol/actions/workflows/ci.yml/badge.svg)](https://github.com/emreshnn/serial-protocol/actions/workflows/ci.yml)

A reliable message link for noisy serial lines (UART / RS-422 / RS-485), written in
heap-free C99 for microcontrollers. It turns a byte stream that can corrupt, drop
or duplicate data into **intact, in-order messages**, or an explicit failure report.

Built on [`embedded-c-utils`](https://github.com/emreshnn/embedded-c-utils)
(`crc`, `ringbuf`), pinned to an exact commit.

## Layers

| Layer | File | Job |
|---|---|---|
| Framing | [`frame.c`](src/frame.c) | Delimits messages, escapes special bytes, rejects corrupt frames with CRC-16 |
| Link | [`link.c`](src/link.c) | Stop-and-wait ARQ: ACKs, timeouts, retransmission, duplicate removal |

**Footprint** (Cortex-M4, Thumb, `-Os`, from the CI log): `frame` 268 B + `link` 408 B =
**676 B flash**, plus 100 B for `crc`. No static RAM; each `link_t` instance takes about 256 B on a 32-bit MCU (mostly the retransmit buffer).

### Frame format

```
 0x7E | payload (0..64 B) | CRC-16/CCITT (2 B) | 0x7E
```

`0x7E` and `0x7D` inside a frame are sent as `0x7D, byte ^ 0x20` (HDLC byte stuffing),
so a flag on the wire is always a frame boundary. After noise or a mid-stream start,
the receiver resynchronises on the next flag with no extra logic.

### Link behaviour

```mermaid
sequenceDiagram
    participant A as Sender
    participant B as Receiver
    A->>B: DATA seq=5
    B--xA: ACK 5 (lost)
    Note over A: timeout (20 ms)
    A->>B: DATA seq=5 (retransmit)
    Note over B: duplicate: ACK again, do not deliver
    B->>A: ACK 5
    A->>B: DATA seq=6
```

Sequence numbers are 7 bits. The receiver accepts any number other than the last one
it delivered, and the sender advances even after giving up. Because of this, the two
ends cannot fall out of step: the classic 1-bit (alternating bit) scheme can silently
drop the message after a give-up. That case has its own test.

## Noisy channel simulation

[`demo/main.c`](demo/main.c) connects two simulated devices through a wire that flips
random bits in both directions. Each device's ring buffer plays the role of the UART
RX interrupt, drained by the main loop, the same structure as on a real MCU.
500 messages are sent per run:

| Bit error rate | Delivered intact | **Corrupted delivered** | Frames rejected | Retransmissions | Given up |
|---:|---:|---:|---:|---:|---:|
| 0 | 500 | **0** | 0 | 0 | 0 |
| 0.001 | 500 | **0** | 66 | 66 | 0 |
| 0.005 | 499 | **0** | 510 | 503 | 9 |
| 0.01 | 465 | **0** | 1228 | 1147 | 96 |
| 0.02 | 287 | **0** | 2425 | 2121 | 354 |

No corrupted message reaches the application, and every lost message is reported to
the sender (`stats.failed`). A "given up" message can still have arrived if only its
ACKs were lost, which is why that column can exceed the losses.

```sh
make demo BER=0.01
```

## Usage on a microcontroller

```c
static link_t link;

static void uart_send(const uint8_t *data, size_t len, void *ctx) { /* start DMA */ }
static void on_message(const uint8_t *data, size_t len, void *ctx) { /* handle */ }

link_init(&link, uart_send, on_message, NULL);

for (;;) {
    while (ringbuf_get(&uart_rx, &byte)) {   /* filled by the UART ISR */
        link_input(&link, byte);
    }
    link_poll(&link, millis());
}
```

## Build

```sh
make test     # unit tests (Unity); dependencies are fetched on first build
make demo     # noisy channel simulation
make check    # cppcheck + MISRA C:2012
make arm      # cross-compile for Cortex-M4
```

## Quality gates

Every push runs, in [GitHub Actions](.github/workflows/ci.yml):

- `-std=c99 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror`
- 12 unit tests. One of them flips **every single bit** of an encoded frame and checks that no
  corrupted frame is accepted. Others cover lost frames, lost ACKs, give-up without desync,
  resync after garbage, and oversized frames.
- The noisy channel simulation, which fails the build on any corrupted or silently lost message
- cppcheck with the MISRA C:2012 addon. Deviations: advisory rules 2.5 and 8.7, for public
  API not used inside the library itself.
- Cortex-M4 cross-compilation

## License

MIT
