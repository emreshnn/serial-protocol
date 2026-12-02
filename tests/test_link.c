#include <string.h>
#include "unity.h"
#include "link.h"

/* The "wire" holds the last frame either side transmitted. */
static uint8_t wire[FRAME_MAX_ENCODED];
static size_t wire_len;
static uint8_t got[LINK_MAX_DATA];
static size_t got_len;
static int got_count;
static link_t a, b;

static void tx(const uint8_t *data, size_t len, void *ctx)
{
    (void)ctx;
    memcpy(wire, data, len);
    wire_len = len;
}

static void rx(const uint8_t *data, size_t len, void *ctx)
{
    (void)ctx;
    memcpy(got, data, len);
    got_len = len;
    got_count++;
}

/* Hand the frame on the wire to a node (its reply overwrites the wire). */
static void deliver(link_t *to)
{
    uint8_t copy[FRAME_MAX_ENCODED];
    size_t n = wire_len;

    memcpy(copy, wire, n);
    for (size_t i = 0U; i < n; i++) {
        link_input(to, copy[i]);
    }
}

void setUp(void)
{
    got_count = 0;
    link_init(&a, tx, rx, NULL);
    link_init(&b, tx, rx, NULL);
}
void tearDown(void) {}

static void test_message_delivered_and_acked(void)
{
    TEST_ASSERT_TRUE(link_send(&a, (const uint8_t *)"hi", 2U, 0U));
    deliver(&b);
    TEST_ASSERT_EQUAL_INT(1, got_count);
    TEST_ASSERT_EQUAL_size_t(2U, got_len);
    TEST_ASSERT_EQUAL_MEMORY("hi", got, 2U);
    deliver(&a);                                /* ACK */
    TEST_ASSERT_FALSE(a.busy);
}

static void test_busy_and_size_limits(void)
{
    uint8_t big[LINK_MAX_DATA + 1U] = { 0U };

    TEST_ASSERT_FALSE(link_send(&a, big, sizeof big, 0U));
    TEST_ASSERT_TRUE(link_send(&a, big, LINK_MAX_DATA, 0U));
    TEST_ASSERT_FALSE(link_send(&a, big, 1U, 0U));  /* still waiting for ACK */
}

static void test_lost_frame_is_retransmitted(void)
{
    (void)link_send(&a, (const uint8_t *)"x", 1U, 0U);    /* lost */
    link_poll(&a, LINK_TIMEOUT_MS - 1U);
    TEST_ASSERT_EQUAL_UINT32(0U, a.stats.retransmits);
    link_poll(&a, LINK_TIMEOUT_MS);
    TEST_ASSERT_EQUAL_UINT32(1U, a.stats.retransmits);
    deliver(&b);
    deliver(&a);
    TEST_ASSERT_EQUAL_INT(1, got_count);
    TEST_ASSERT_FALSE(a.busy);
}

static void test_lost_ack_does_not_duplicate(void)
{
    (void)link_send(&a, (const uint8_t *)"x", 1U, 0U);
    deliver(&b);                                /* delivered, ACK lost */
    link_poll(&a, LINK_TIMEOUT_MS);             /* retransmit */
    deliver(&b);                                /* duplicate, ACKed again */
    deliver(&a);
    TEST_ASSERT_EQUAL_INT(1, got_count);
    TEST_ASSERT_EQUAL_UINT32(1U, b.stats.duplicates);
    TEST_ASSERT_FALSE(a.busy);
}

static void test_gives_up_after_max_retries(void)
{
    uint32_t now = 0U;

    (void)link_send(&a, (const uint8_t *)"x", 1U, now);
    for (uint32_t i = 0U; i <= LINK_MAX_RETRIES; i++) {
        now += LINK_TIMEOUT_MS;
        link_poll(&a, now);
    }
    TEST_ASSERT_EQUAL_UINT32(LINK_MAX_RETRIES, a.stats.retransmits);
    TEST_ASSERT_EQUAL_UINT32(1U, a.stats.failed);
    TEST_ASSERT_FALSE(a.busy);
}

static void test_no_desync_after_give_up(void)
{
    uint32_t now = 0U;

    (void)link_send(&a, (const uint8_t *)"1", 1U, now);
    deliver(&b);                                /* received, every ACK lost */
    for (uint32_t i = 0U; i <= LINK_MAX_RETRIES; i++) {
        now += LINK_TIMEOUT_MS;
        link_poll(&a, now);
    }
    TEST_ASSERT_EQUAL_UINT32(1U, a.stats.failed);

    /* The next message must not be mistaken for a duplicate. */
    (void)link_send(&a, (const uint8_t *)"2", 1U, now);
    deliver(&b);
    TEST_ASSERT_EQUAL_INT(2, got_count);
    TEST_ASSERT_EQUAL_MEMORY("2", got, 1U);
}

static void test_corrupted_frame_is_dropped(void)
{
    (void)link_send(&a, (const uint8_t *)"hello", 5U, 0U);
    wire[3] ^= 0x04U;
    deliver(&b);
    TEST_ASSERT_EQUAL_INT(0, got_count);
    TEST_ASSERT_EQUAL_UINT32(1U, b.stats.frame_errors);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_message_delivered_and_acked);
    RUN_TEST(test_busy_and_size_limits);
    RUN_TEST(test_lost_frame_is_retransmitted);
    RUN_TEST(test_lost_ack_does_not_duplicate);
    RUN_TEST(test_gives_up_after_max_retries);
    RUN_TEST(test_no_desync_after_give_up);
    RUN_TEST(test_corrupted_frame_is_dropped);
    return UNITY_END();
}
