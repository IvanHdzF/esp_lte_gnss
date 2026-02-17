#ifndef IRQ_UART_H
#define IRQ_UART_H

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

#include <zephyr/device.h>
#include <zephyr/drivers/uart.h>
#include <zephyr/kernel.h>

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// TODO: Move to Kconfig
#define UART_DATA_MAX 256

typedef struct
{
	void     *fifo_reserved;
	uint8_t  data[UART_DATA_MAX];
	uint16_t len;
} uart_data_t;

int irq_uart_init(const struct device *uart);
int irq_uart_send_data(const void *data, size_t len);
int irq_uart_read_data(void *buffer, size_t len, uint32_t timeout_ms);

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* IRQ_UART_H */