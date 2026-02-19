#include "unity.h"
#include "at_cmd/at_driver.h"
#include <string.h>

static char rx_buf[512];
static at_driver_t drv;

static uint8_t tx_buf[256];
static size_t tx_len;

static int fake_write(const uint8_t *data, size_t len)
{
    memcpy(tx_buf, data, len);
    tx_len = len;
    return (int)len;
}

static int cmd_done;
static at_result_kind_t last_result;

static void cmd_callback(const at_response_t *rsp, void *user)
{
    (void)user;
    cmd_done = 1;
    last_result = rsp->result.kind;
}

static int urc_count;

static void urc_callback(const char *line, void *user)
{
    (void)user;
    (void)line;
    urc_count++;
}

static bool default_urc_matcher(const char *line)
{
    /* Simple rule for test: CMTI is URC */
    return strncmp(line, "+CMTI:", 6) == 0;
}

void setUp(void)
{
    memset(&drv, 0, sizeof(drv));
    at_driver_init(&drv, rx_buf, sizeof(rx_buf), fake_write);
    at_driver_set_urc_handler(&drv, urc_callback, NULL);
    at_driver_set_urc_matcher(&drv, default_urc_matcher);

    cmd_done = 0;
    urc_count = 0;
}

void tearDown(void) {}

void test_command_completion(void)
{
    at_driver_send(&drv, "AT", 1000, cmd_callback, NULL);

    const char *rsp = "AT\r\nOK\r\n";
    at_driver_feed(&drv, (const uint8_t *)rsp, strlen(rsp));

    TEST_ASSERT_TRUE(cmd_done);
    TEST_ASSERT_EQUAL(AT_RES_OK, last_result);
}

void test_urc_idle(void)
{
    const char *urc = "+CMTI: 1\r\n";

    at_driver_feed(&drv, (const uint8_t *)urc, strlen(urc));

    TEST_ASSERT_EQUAL(1, urc_count);
}

void test_urc_interleaved(void)
{
    at_driver_send(&drv, "AT+X", 1000, cmd_callback, NULL);

    const char *rsp =
        "AT+X\r\n"
        "+CMTI: 1\r\n"
        "+DATA: 5\r\n"
        "OK\r\n";

    at_driver_feed(&drv, (const uint8_t *)rsp, strlen(rsp));

    TEST_ASSERT_EQUAL(1, urc_count);
    TEST_ASSERT_TRUE(cmd_done);
    TEST_ASSERT_EQUAL(AT_RES_OK, last_result);
}

void test_timeout(void)
{
    at_driver_send(&drv, "AT", 10, cmd_callback, NULL);

    at_driver_poll(&drv, 20);

    TEST_ASSERT_TRUE(cmd_done);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_command_completion);
    RUN_TEST(test_urc_idle);
    RUN_TEST(test_urc_interleaved);
    RUN_TEST(test_timeout);
    return UNITY_END();
}
