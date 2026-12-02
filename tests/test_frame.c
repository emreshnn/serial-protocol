#include <string.h>
#include "unity.h"
#include "frame.h"

static frame_decoder_t dec;
static uint8_t wire[FRAME_MAX_ENCODED];

void setUp(void) { frame_decoder_init(&dec); }
void tearDown(void) {}

/* Feeds bytes to the decoder; returns how many FRAME_OK / FRAME_ERROR were seen. */
static void feed(const uint8_t *data, size_t n, int *ok, int *err, size_t *len)
{
    *ok = 0;
    *err = 0;
    for (size_t i = 0U; i < n; i++) {
        frame_status_t s = frame_decode(&dec, data[i], len);

        if (s == FRAME_OK) {
            (*ok)++;
        } else if (s == FRAME_ERROR) {
            (*err)++;
        } else {
            /* in progress */
        }
    }
}

static void test_roundtrip_with_special_bytes(void)
{
    const uint8_t msg[] = { 0x7EU, 0x01U, 0x7DU, 0x20U, 0xFFU };
    size_t n = frame_encode(msg, sizeof msg, wire, sizeof wire);
    size_t len = 0U;
    int ok, err;

    /* Flags must appear only at the two ends. */
    TEST_ASSERT_EQUAL_HEX8(FRAME_FLAG, wire[0]);
    TEST_ASSERT_EQUAL_HEX8(FRAME_FLAG, wire[n - 1U]);
    TEST_ASSERT_NULL(memchr(&wire[1], FRAME_FLAG, n - 2U));

    feed(wire, n, &ok, &err, &len);
    TEST_ASSERT_EQUAL_INT(1, ok);
    TEST_ASSERT_EQUAL_size_t(sizeof msg, len);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(msg, dec.buf, sizeof msg);
}

static void test_every_single_bit_error_is_rejected(void)
{
    const uint8_t msg[] = "STATUS:OK";
    size_t n = frame_encode(msg, sizeof msg, wire, sizeof wire);
    size_t len = 0U;
    int ok, err;

    for (size_t i = 1U; i < (n - 1U); i++) {
        for (uint8_t bit = 0U; bit < 8U; bit++) {
            uint8_t copy[FRAME_MAX_ENCODED];

            memcpy(copy, wire, n);
            copy[i] ^= (uint8_t)(1U << bit);
            frame_decoder_init(&dec);
            feed(copy, n, &ok, &err, &len);
            TEST_ASSERT_EQUAL_INT(0, ok);
        }
    }
}

static void test_resyncs_after_garbage(void)
{
    const uint8_t garbage[] = { 0x11U, 0x22U, 0x33U };
    const uint8_t msg[] = { 0xA5U };
    size_t n = frame_encode(msg, sizeof msg, wire, sizeof wire);
    size_t len = 0U;
    int ok, err;

    feed(garbage, sizeof garbage, &ok, &err, &len);
    feed(wire, n, &ok, &err, &len);
    TEST_ASSERT_EQUAL_INT(1, err);  /* garbage closed by the first flag */
    TEST_ASSERT_EQUAL_INT(1, ok);
    TEST_ASSERT_EQUAL_HEX8(0xA5U, dec.buf[0]);
}

static void test_oversized_frame_is_rejected(void)
{
    size_t len = 0U;
    int ok, err;

    memset(wire, 0x55, sizeof wire);
    wire[0] = FRAME_FLAG;
    wire[FRAME_MAX_PAYLOAD + 10U] = FRAME_FLAG;
    feed(wire, FRAME_MAX_PAYLOAD + 11U, &ok, &err, &len);
    TEST_ASSERT_EQUAL_INT(0, ok);
    TEST_ASSERT_EQUAL_INT(1, err);
}

static void test_encode_rejects_bad_sizes(void)
{
    uint8_t big[FRAME_MAX_PAYLOAD + 1U] = { 0U };

    TEST_ASSERT_EQUAL_size_t(0U, frame_encode(big, sizeof big, wire, sizeof wire));
    TEST_ASSERT_EQUAL_size_t(0U, frame_encode(big, 1U, wire, 10U));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_roundtrip_with_special_bytes);
    RUN_TEST(test_every_single_bit_error_is_rejected);
    RUN_TEST(test_resyncs_after_garbage);
    RUN_TEST(test_oversized_frame_is_rejected);
    RUN_TEST(test_encode_rejects_bad_sizes);
    return UNITY_END();
}
