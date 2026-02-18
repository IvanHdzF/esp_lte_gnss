#include "unity.h"
#include "at_core.h"
#include "at_cmd/at_types.h"
#include <string.h>

static char rx_buf[512];
static at_ctx_t ctx;

void setUp(void)
{
    at_init(&ctx, rx_buf, sizeof(rx_buf));
}

void tearDown(void) {}

void test_basic_ok_response(void)
{
    at_start(&ctx, "AT");

    const char *rsp = "AT\r\nOK\r\n";

    at_feed(&ctx, (const uint8_t *)rsp, strlen(rsp));

    TEST_ASSERT_TRUE(at_is_complete(&ctx));
    TEST_ASSERT_EQUAL(AT_RES_OK, ctx.rsp.result.kind);
    TEST_ASSERT_TRUE(ctx.rsp.has_echo);
}

void test_payload_and_ok(void)
{
    at_start(&ctx, "AT+CMD");

    const char *rsp =
        "AT+CMD\r\n"
        "+DATA: 123\r\n"
        "+MORE: 456\r\n"
        "OK\r\n";

    at_feed(&ctx, (const uint8_t *)rsp, strlen(rsp));

    TEST_ASSERT_TRUE(at_is_complete(&ctx));
    TEST_ASSERT_EQUAL_UINT8(2, ctx.rsp.payload_count);
    TEST_ASSERT_EQUAL_STRING("+DATA: 123", ctx.rsp.payload[0]);
    TEST_ASSERT_EQUAL_STRING("+MORE: 456", ctx.rsp.payload[1]);
    TEST_ASSERT_EQUAL(AT_RES_OK, ctx.rsp.result.kind);
}

void test_cme_error_parsing(void)
{
    at_start(&ctx, "AT+FAIL");

    const char *rsp =
        "AT+FAIL\r\n"
        "+CME ERROR: 42\r\n";

    at_feed(&ctx, (const uint8_t *)rsp, strlen(rsp));

    TEST_ASSERT_TRUE(at_is_complete(&ctx));
    TEST_ASSERT_EQUAL(AT_RES_CME_ERROR, ctx.rsp.result.kind);
    TEST_ASSERT_EQUAL(42, ctx.rsp.result.code);
}

void test_incremental_feed(void)
{
    at_start(&ctx, "AT");

    const char *part1 = "AT\r\nO";
    const char *part2 = "K\r\n";

    at_feed(&ctx, (const uint8_t *)part1, strlen(part1));
    TEST_ASSERT_FALSE(at_is_complete(&ctx));

    at_feed(&ctx, (const uint8_t *)part2, strlen(part2));
    TEST_ASSERT_TRUE(at_is_complete(&ctx));
    TEST_ASSERT_EQUAL(AT_RES_OK, ctx.rsp.result.kind);
}

void test_payload_prefix_find(void)
{
    at_start(&ctx, "AT+X");

    const char *rsp =
        "AT+X\r\n"
        "+ABC: 1\r\n"
        "+XYZ: 2\r\n"
        "OK\r\n";

    at_feed(&ctx, (const uint8_t *)rsp, strlen(rsp));

    const char *l = at_payload_find_prefix(&ctx.rsp, "+XYZ:");
    TEST_ASSERT_NOT_NULL(l);
    TEST_ASSERT_EQUAL_STRING("+XYZ: 2", l);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_basic_ok_response);
    RUN_TEST(test_payload_and_ok);
    RUN_TEST(test_cme_error_parsing);
    RUN_TEST(test_incremental_feed);
    RUN_TEST(test_payload_prefix_find);
    return UNITY_END();
}
