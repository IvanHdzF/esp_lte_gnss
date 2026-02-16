#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/logging/log.h>

#include "sim7000g/sim7000g.h"

#define MODEM_UART_RX CONFIG_SIM7000G_UART_RX
#define MODEM_UART_TX CONFIG_SIM7000G_UART_TX

LOG_MODULE_REGISTER(esp_lte_gnss, LOG_LEVEL_INF);

/*
 * Uses the standard Zephyr alias: "led0"
 * Your board/overlay MUST define:
 *   /aliases { led0 = &<some_gpio_led_node>; };
 * and that node must have a "gpios" property.
 */
static const struct gpio_dt_spec led = GPIO_DT_SPEC_GET(DT_ALIAS(led0), gpios);



#define SIM_NODE DT_NODELABEL(sim7000g)

#if !DT_NODE_HAS_STATUS(SIM_NODE, okay)
#error "sim7000g node not okay in devicetree"
#endif

sim7000g_config_t sim = {
    .uart    = DEVICE_DT_GET(DT_PHANDLE(SIM_NODE, uart)),
    .pwrkey  = GPIO_DT_SPEC_GET(SIM_NODE, pwrkey_gpios),
    .dtr     = GPIO_DT_SPEC_GET_OR(SIM_NODE, dtr_gpios, {0}),
};

#if DT_NODE_HAS_PROP(SIM_NODE, gps_ant_pwr_pin)
#define SIM_GPS_ANT_PWR_PIN DT_PROP(SIM_NODE, gps_ant_pwr_pin)
#endif

#if DT_NODE_HAS_PROP(SIM_NODE, gps_enabled)
#define SIM_GPS_ENABLED 1
#else
#define SIM_GPS_ENABLED 0
#endif

int main(void)
{

    if (!gpio_is_ready_dt(&led)) {
        return 0;
    }

    (void)gpio_pin_configure_dt(&led, GPIO_OUTPUT_INACTIVE);


    size_t result = sim7000g_init(&sim);
    if (result != 0) {
        LOG_ERR("Failed to initialize SIM7000G modem");
        return -1;
    }
    LOG_INF("Starting LED toggle example");

    while (1) {
        (void)gpio_pin_toggle_dt(&led);
        LOG_INF("LED has the following state: %u and pin: %d",  gpio_pin_get_dt(&led), led.pin);
        k_sleep(K_MSEC(500));
    }
    return 0;
}
