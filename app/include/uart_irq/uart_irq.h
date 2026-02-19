#ifndef UART_IRQ_H
#define UART_IRQ_H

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

int uart_irq_init(const struct device *uart);
int uart_irq_send_data(const void *data, size_t len);
int uart_irq_read_data(void *buffer, size_t len, uint32_t timeout_ms);

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* UART_IRQ_H */