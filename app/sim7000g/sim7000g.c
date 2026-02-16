#include "sim7000g/sim7000g.h"

#include <zephyr/logging/log.h>

LOG_MODULE_REGISTER(sim7000g, LOG_LEVEL_INF);

size_t sim7000g_init(const sim7000g_config_t *config)
{
    LOG_INF("Initializing SIM7000G modem");
    if (!device_is_ready(config->uart)) {
        LOG_ERR("UART device not ready");
        return -ENODEV;
    }
    LOG_INF("UART device is ready");
    if (!gpio_is_ready_dt(&config->pwrkey)) {
        LOG_ERR("PWRKEY GPIO not ready");
        return -ENODEV;
    }
    LOG_INF("PWRKEY GPIO is ready");
    if (config->dtr.port && !gpio_is_ready_dt(&config->dtr)) {
        LOG_ERR("DTR GPIO not ready");
        return -ENODEV;
    }
    LOG_INF("DTR GPIO is ready");

    return 0;
}
