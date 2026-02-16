#ifndef SIM7000G_H
#define SIM7000G_H

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */


#include <zephyr/drivers/gpio.h>

typedef struct  {
    const struct device *uart;
    struct gpio_dt_spec pwrkey;
    struct gpio_dt_spec dtr;
}sim7000g_config_t;

size_t sim7000g_init(const sim7000g_config_t *config);

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* SIM7000G_H */