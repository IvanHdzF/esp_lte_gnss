#include "unity.h"
#include "at_cmd/at_driver.h"
#include "at_cmd/at_types.h"
#include <string.h>

static char rx_buf[512];
static at_driver_t drv;

static uint8_t tx_buffer[256];
static size_t tx_len;

static int fake_write(const uint8_t *data, size_t len)
{
    memcpy(tx_buffer, data, len);
    tx_len = len;
    return (int)len;
}

static int cmd_completed;
static at_result_kind_t last_result;

static void cmd_callback(const at_response_t *rsp, void *user)
{
    (void)user;
    cmd_completed = 1;
    last_result = rsp->result.kind;
}

static int urc_count;

static void urc_callback(const char *line, void *user)
{
    (void)user;
    (void)line;
    urc_count++;
}

void setUp(void)
{
    memset(&drv, 0, sizeof(drv));
    at_driver_init(&drv, rx_buf, sizeof(rx_buf), fake_write);
    at_driver_set_urc_handler(&drv, urc_callback, NULL);

    cmd_completed = 0;
    urc_count = 0;
}

void tearDown(void) {}

void test_send_command(void)
{
    bool ok = at_driver_send(&drv, "AT", 1000, cmd_callback, NULL);
    TEST_ASSERT_TRUE(ok);

    TEST_ASSERT_GREATER_THAN(0, tx_len);
}

void test_command_completion(void)
{
    at_driver_send(&drv, "AT", 1000, cmd_callback, NULL);

    const char *rsp = "AT\r\nOK\r\n";
    at_driver_feed(&drv, (const uint8_t *)rsp, strlen(rsp));

    TEST_ASSERT_TRUE(cmd_completed);
    TEST_ASSERT_EQUAL(AT_RES_OK, last_result);
}

void test_queue_two_commands(void)
{
    at_driver_send(&drv, "AT", 1000, cmd_callback, NULL);
    at_driver_send(&drv, "AT+X", 1000, cmd_callback, NULL);

    const char *rsp1 = "AT\r\nOK\r\n";
    at_driver_feed(&drv, (const uint8_t *)rsp1, strlen(rsp1));

    TEST_ASSERT_TRUE(cmd_completed);

    cmd_completed = 0;

    const char *rsp2 = "AT+X\r\nOK\r\n";
    at_driver_feed(&drv, (const uint8_t *)rsp2, strlen(rsp2));

    TEST_ASSERT_TRUE(cmd_completed);
}

void test_urc_handling(void)
{
    const char *urc = "+CMTI: 1\r\n";

    at_driver_feed(&drv, (const uint8_t *)urc, strlen(urc));

    TEST_ASSERT_EQUAL(1, urc_count);
}

void test_timeout(void)
{
    at_driver_send(&drv, "AT", 10, cmd_callback, NULL);

    at_driver_poll(&drv, 20);

    TEST_ASSERT_TRUE(cmd_completed);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_send_command);
    RUN_TEST(test_command_completion);
    RUN_TEST(test_queue_two_commands);
    RUN_TEST(test_urc_handling);
    RUN_TEST(test_timeout);
    return UNITY_END();
}
