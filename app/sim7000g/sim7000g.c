#include "sim7000g/sim7000g.h"
#include "uart_irq/uart_irq.h"

#include "at_core.h"

#include <zephyr/logging/log.h>
#include <zephyr/kernel.h>
#include <zephyr/drivers/gpio.h>

#include <string.h>
#include <stdlib.h>


#define CMD_TERMINATOR "\r\n"
#define UART_RX_TIMEOUT_MS        500

#define SIMCOM_RSP_MAX_LENGTH 250

#define POLLING_RATE_MS        1000

LOG_MODULE_REGISTER(sim7000g, LOG_LEVEL_DBG);
static gnss_callback_t gnss_callback = NULL;

#include <zephyr/logging/log.h>
#include <string.h>

static size_t log_lines_from_buf(const char *buf, size_t len)
{
    size_t lines = 0;
    size_t start = 0;

    if (!buf || len == 0) {
        return 0;
    }

    /* Print each line without requiring NUL-termination */
    for (size_t i = 0; i < len; i++) {
        if (buf[i] == '\n') {
            size_t l = i - start;                 /* exclude '\n' */
            if (l > 0 && buf[i - 1] == '\r') l--; /* trim '\r' if CRLF */

            LOG_INF("%.*s", (int)l, &buf[start]);  /* bounded print */
            lines++;
            start = i + 1;
        }
    }

    /* Tail (no trailing '\n') */
    if (start < len) {
        size_t l = len - start;
        if (l > 0 && buf[len - 1] == '\r') l--;

        LOG_INF("%.*s", (int)l, &buf[start]);
        lines++;
    }

    return lines;
}


int send_cmd(const char *cmd, size_t len, char *response, size_t rsp_max_len, uint32_t timeout_ms)
{
    char tx_buf[128];
    if (len + sizeof(CMD_TERMINATOR) >= sizeof(tx_buf)) {
        LOG_ERR("Command too long");
        return -1;
    }

    // Build full command string
    memcpy(tx_buf, cmd, len);
    memcpy(tx_buf + len, CMD_TERMINATOR, sizeof(CMD_TERMINATOR) - 1);
    size_t total_len = len + sizeof(CMD_TERMINATOR) - 1;

    int sent_chars = uart_irq_send_data(tx_buf, total_len);
    LOG_DBG("Sent %d characters\nCMD: %s", sent_chars, tx_buf);

    int read_chars = uart_irq_read_data(response, rsp_max_len, timeout_ms);
    if (read_chars < 0) {
        LOG_ERR("Error reading response, code %d", read_chars);
        return -1;
    }
    if (read_chars == 0) {
        LOG_WRN("No response received within timeout");
        return 0;
    }
    //LOG_DBG("Read %d characters\nResponse:\n%s", read_chars, response);
    log_lines_from_buf(response, read_chars);

    return read_chars;
}

static int verify_sim7000_serial_com(void)
{
    char rsp_buf[SIMCOM_RSP_MAX_LENGTH];
    LOG_INF("Sending AT CMD...");

    uint8_t read_chars = send_cmd(AT, sizeof(AT), rsp_buf, SIMCOM_RSP_MAX_LENGTH, UART_RX_TIMEOUT_MS);

    /* Sanitize response buffer */
    rsp_buf[read_chars] = '\0';
    LOG_INF("Sent AT\nReceived data:\n%s", rsp_buf);

    if (strncmp("OK", rsp_buf, sizeof("OK")-1) != 0)
    {
        LOG_ERR("ERROR! OK Command not received from SIMCOM, verification failed...");
        return -1;
    }
    else
    {
        LOG_INF("Successfully confirmed communication with SIMCOM!...OK!");
        return 0;
    }

}

static int gnss_pwr_up(void)
{
    char rsp_buf[SIMCOM_RSP_MAX_LENGTH];
    LOG_INF("Sending AT CMD...");
    uint8_t read_chars = send_cmd(AT_INIT_GNSS, sizeof(AT_INIT_GNSS), rsp_buf, SIMCOM_RSP_MAX_LENGTH, UART_RX_TIMEOUT_MS);

    /* Sanitize response buffer */
    rsp_buf[read_chars] = '\0';
    LOG_INF("Sent %s \nReceived data:\n%s", AT_INIT_GNSS, rsp_buf);

    if (strncmp("OK", rsp_buf, sizeof("OK")-1) != 0)
    {
        LOG_ERR("ERROR! OK Command not received from SIMCOM...");
        return -1;
    }
    else
    {
        LOG_INF("Successfully initialized GNSS module!...OK!");
        return 0;
    }
}

static void read_gnss_data(sim7000_gnss_info_t* info)
{
    char rsp_buf[SIMCOM_RSP_MAX_LENGTH];
    int read_chars = send_cmd(AT_GET_GNS_INF, sizeof(AT_GET_GNS_INF),
                              rsp_buf, SIMCOM_RSP_MAX_LENGTH, UART_RX_TIMEOUT_MS);

    rsp_buf[read_chars] = '\0';
    LOG_INF("Received data:\n%s, len=%d", rsp_buf, read_chars);

    // Find +CGNSINF line
    char *line = strstr(rsp_buf, "+CGNSINF:");
    if (!line) {
        LOG_ERR("No +CGNSINF response found!");
        return;
    }

    line += strlen("+CGNSINF:"); // skip prefix

    // Tokenize by commas
    char *token;
    char *saveptr;
    int field = 0;

    token = strtok_r(line, ",", &saveptr);
    while (token) {
        switch (field) {
            case 0: info->gnss_run_status = atoi(token); break;
            case 1: info->fix_status = atoi(token); break;
            case 2: strncpy(info->utc_datetime, token, sizeof(info->utc_datetime)-1);
                    info->utc_datetime[sizeof(info->utc_datetime)-1] = '\0';
                    break;
            case 3: info->latitude = atof(token); break;
            case 4: info->longitude = atof(token); break;
            case 5: info->altitude_msl = atof(token); break;
            case 6: info->speed_kmh = atof(token); break;
            case 7: info->course_deg = atof(token); break;
            case 8: info->fix_mode = atoi(token); break;
            case 10: info->hdop = atof(token); break;
            case 11: info->pdop = atof(token); break;
            case 12: info->vdop = atof(token); break;
            case 14: info->sats_in_view = atoi(token); break;
            case 15: info->sats_used_gps = atoi(token); break;
            case 16: info->sats_used_glonass = atoi(token); break;
            case 18: info->cn0_max = atoi(token); break;
            case 19: info->hpa = atof(token); break;
            case 20: info->vpa = atof(token); break;
            default: break; // skip unused/reserved fields
        }
        field++;
        token = strtok_r(NULL, ",", &saveptr);
    }

    LOG_INF("GNSS Parsed: fix=%u lat=%.6f lon=%.6f", info->fix_status, info->latitude, info->longitude);
}

static void simcom_pwr_up(const sim7000g_config_t *config)
{
   /* Power on the modem */
    int err = 0;
    LOG_INF("Powering on modem...\nSetting PWRKEY pin (%u) high for 1 second...", config->pwrkey.pin);
    err = gpio_pin_set_dt(&config->pwrkey, 1);
    if (err != 0) {
        LOG_ERR("Failed to set PWRKEY GPIO, error %d", err);
        return;
    }
    k_sleep(K_MSEC(1000));
    err = gpio_pin_set_dt(&config->pwrkey, 0);
    if (err != 0) {
        LOG_ERR("Failed to clear PWRKEY GPIO, error %d", err);
        return;
    }
    k_sleep(K_MSEC(5000)); // Wait for modem to boot
}

size_t sim7000g_init(const sim7000g_config_t *config)
{
    int rc = 0;
    LOG_INF("Initializing SIM7000G modem");

    LOG_INF("PWRKEY GPIO is ready");
    if (config->dtr.port && !gpio_is_ready_dt(&config->dtr)) {
        LOG_ERR("DTR GPIO not ready");
        return -ENODEV;
    }
    LOG_INF("DTR GPIO is ready");

    /* Configure GPIOs */
    rc = gpio_pin_configure_dt(&config->pwrkey, GPIO_OUTPUT_INACTIVE);
    if (rc != 0) {
        LOG_ERR("Failed to configure PWRKEY GPIO, error %d", rc);
        return rc;
    }
    LOG_INF("PWRKEY GPIO configured");

    if (config->dtr.port) {
        rc = gpio_pin_configure_dt(&config->dtr, GPIO_OUTPUT_INACTIVE);
        if (rc != 0) {
            LOG_ERR("Failed to configure DTR GPIO, error %d", rc);
            return rc;
        }
        LOG_INF("DTR GPIO configured");
    }


    rc = uart_irq_init(config->uart);
    if (rc != 0) {
        LOG_ERR("Failed to initialize IRQ UART, error %d", rc);
        return -EIO;
    }

    simcom_pwr_up(config);
    rc = verify_sim7000_serial_com();
    if (rc != 0) {
        LOG_ERR("Failed to verify SIM7000 serial communication, error %d", rc);
    }
    rc = gnss_pwr_up();
    if (rc != 0) {
        LOG_ERR("Failed to power up GNSS, error %d", rc);
    }


    LOG_INF("SIM7000G modem initialized successfully");


    
    return 0;
}

// Polling task
void gnss_polling_task(void* p1, void *p2, void *p3)
{   
    uint8_t toggle_val = 0;
    k_sleep(K_MSEC(10000)); // Poll every second
    while (1) {
        sim7000_gnss_info_t gnss_info = {0};
        read_gnss_data(&gnss_info);

        if (gnss_info.gnss_run_status != 1)
        {
             LOG_ERR("ERROR! GNSS is not on RUN status!");
        }

        if (gnss_info.fix_status != 1)
        {
            LOG_WRN("WARNING! No GNSS Fix acquired yet!");
        }

        LOG_INF("GNSS polled: fix=%d lat=%.6f lon=%.6f, speed=%.6f", gnss_info.fix_status, gnss_info.latitude, gnss_info.longitude, (double)gnss_info.speed_kmh);

        if (gnss_callback) {
            gnss_callback(&gnss_info, sizeof(gnss_info));
        }

        toggle_val++;
        toggle_val &= 0x01U;

        k_sleep(K_MSEC(POLLING_RATE_MS)); // Poll every second
    }
}


K_THREAD_DEFINE(sim7000g_polling_thread, 2048, gnss_polling_task, NULL, NULL, NULL, 7, 0, 0);
