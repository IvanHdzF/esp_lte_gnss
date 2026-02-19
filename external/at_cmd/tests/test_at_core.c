#include "unity.h"
#include "at_core.h"
#include <string.h>

static char rx_buf[512];
static at_ctx_t ctx;

void setUp(void)
{
    at_core_init(&ctx, rx_buf, sizeof(rx_buf));
}

void tearDown(void) {}

void test_basic_ok_sequence(void)
{
    at_core_start(&ctx, "AT");

    const char *rsp = "AT\r\nOK\r\n";

    at_core_feed(&ctx, (const uint8_t *)rsp, strlen(rsp));

    at_line_event_t evt;

    TEST_ASSERT_TRUE(at_core_next_event(&ctx, &evt));
    TEST_ASSERT_EQUAL(AT_LINE_ECHO, evt.type);

    TEST_ASSERT_TRUE(at_core_next_event(&ctx, &evt));
    TEST_ASSERT_EQUAL(AT_LINE_FINAL, evt.type);
    TEST_ASSERT_EQUAL(AT_RES_OK, evt.result.kind);

    TEST_ASSERT_FALSE(at_core_next_event(&ctx, &evt));
}

void test_payload_and_final(void)
{
    at_core_start(&ctx, "AT+X");

    const char *rsp =
        "AT+X\r\n"
        "+DATA: 123\r\n"
        "OK\r\n";

    at_core_feed(&ctx, (const uint8_t *)rsp, strlen(rsp));

    at_line_event_t evt;

    TEST_ASSERT_TRUE(at_core_next_event(&ctx, &evt));
    TEST_ASSERT_EQUAL(AT_LINE_ECHO, evt.type);

    TEST_ASSERT_TRUE(at_core_next_event(&ctx, &evt));
    TEST_ASSERT_EQUAL(AT_LINE_PAYLOAD, evt.type);
    TEST_ASSERT_EQUAL_STRING("+DATA: 123", evt.line);

    TEST_ASSERT_TRUE(at_core_next_event(&ctx, &evt));
    TEST_ASSERT_EQUAL(AT_LINE_FINAL, evt.type);
    TEST_ASSERT_EQUAL(AT_RES_OK, evt.result.kind);

    TEST_ASSERT_FALSE(at_core_next_event(&ctx, &evt));
}

void test_incremental_feed(void)
{
    at_core_start(&ctx, "AT");

    at_core_feed(&ctx, (const uint8_t *)"AT\r\nO", 5);

    at_line_event_t evt;
    TEST_ASSERT_TRUE(at_core_next_event(&ctx, &evt));
    TEST_ASSERT_EQUAL(AT_LINE_ECHO, evt.type);

    TEST_ASSERT_FALSE(at_core_next_event(&ctx, &evt));

    at_core_feed(&ctx, (const uint8_t *)"K\r\n", 3);

    TEST_ASSERT_TRUE(at_core_next_event(&ctx, &evt));
    TEST_ASSERT_EQUAL(AT_LINE_FINAL, evt.type);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_basic_ok_sequence);
    RUN_TEST(test_payload_and_final);
    RUN_TEST(test_incremental_feed);
    return UNITY_END();
}
