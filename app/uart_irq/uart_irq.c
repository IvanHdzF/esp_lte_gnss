/*
 * irq_uart.c — UART IRQ-driven TX/RX using Zephyr ring_buf (ESP32-friendly).
 *
 * Goal (per your ask):
 *  - No demo main loop.
 *  - Provide basic init + send + receive with ESP-style signatures.
 *  - Keep naming convention: uart_irq_* instead of c_uart_*.
 *
 * Design:
 *  - ISR drains RX FIFO -> rx_rb, gives rx_sem.
 *  - ISR drains tx_rb -> TX FIFO.
 *  - uart_irq_send_data(): enqueue into tx_rb, kick TX IRQ.
 *  - uart_irq_read_data(): pull from rx_rb, with timeout (thread context).
 *
 * Notes:
 *  - ring_buf_put/get are byte-based (zephyr/sys/ring_buffer.h).
 *  - This is NOT a "uart_read_bytes()" equivalent (Zephyr's poll API differs);
 *    we emulate read-bytes-with-timeout using the RX ring buffer + semaphore.
 */

#include "uart_irq/uart_irq.h"

#include <zephyr/device.h>
#include <zephyr/kernel.h>
#include <zephyr/drivers/uart.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/ring_buffer.h>
#include <zephyr/sys/atomic.h>

LOG_MODULE_REGISTER(uart_irq, LOG_LEVEL_INF);

/* Tune sizes */
#define RX_RB_SIZE 1024
#define TX_RB_SIZE 1024
#define ISR_CHUNK  64

RING_BUF_DECLARE(rx_rb, RX_RB_SIZE);
RING_BUF_DECLARE(tx_rb, TX_RB_SIZE);

static const struct device *g_uart;

/* ISR-safe counters */
static atomic_t rx_drops;
static atomic_t tx_kicks;

/* RX notification */
static struct k_sem rx_sem;

static inline void tx_kick(const struct device *dev)
{
	/* Idempotent; safe from thread context. */
	uart_irq_tx_enable(dev);
	atomic_inc(&tx_kicks);
}

static void uart_isr(const struct device *dev, void *user_data)
{
	ARG_UNUSED(user_data);

	if (!uart_irq_update(dev)) {
		return;
	}

	/* RX: drain FIFO into rx_rb */
	while (uart_irq_rx_ready(dev)) {
		uint8_t tmp[ISR_CHUNK];
		int rd = uart_fifo_read(dev, tmp, sizeof(tmp));
		if (rd <= 0) {
			break;
		}

		uint32_t wrote = ring_buf_put(&rx_rb, tmp, (uint32_t)rd);
		if (wrote < (uint32_t)rd) {
			atomic_add(&rx_drops, (atomic_val_t)((uint32_t)rd - wrote));
		}

		/* Wake readers */
		k_sem_give(&rx_sem);
	}

	/* TX: fill FIFO from tx_rb */
	while (uart_irq_tx_ready(dev)) {
		uint8_t tmp[ISR_CHUNK];
		uint32_t got = ring_buf_get(&tx_rb, tmp, sizeof(tmp));
		if (got == 0) {
			uart_irq_tx_disable(dev);
			break;
		}
		int wr = uart_fifo_fill(dev, tmp, got);
		if (wr <= 0) {
			uart_irq_tx_disable(dev);
			break;
		}
		// TODO: Handle drop if wr < got? Zephyr's UART API doesn't clarify this case well.
	}
}

/* Public API */

int uart_irq_init(const struct device *uart)
{
	int rc = 0;
	if (uart == NULL) {
		LOG_ERR("Invalid UART device");
		return -ENODEV;
	}

	if (!device_is_ready(uart)) {
		LOG_ERR("UART device not ready");
		return -ENODEV;
	}

	g_uart = uart;

	atomic_set(&rx_drops, 0);
	atomic_set(&tx_kicks, 0);

	/* semaphore max >1 so multiple ISR gives don't get coalesced to 1 */
	k_sem_init(&rx_sem, 0, UINT_MAX);

	rc = uart_irq_callback_user_data_set(g_uart, uart_isr, NULL);
	if (rc != 0) {
		LOG_ERR("Failed to set UART IRQ callback");
		return rc;
	}

	/* Enable RX IRQ immediately; TX IRQ enabled on demand */
	uart_irq_rx_enable(g_uart);
	uart_irq_tx_disable(g_uart);

	struct uart_config cfg = {0};
	uart_config_get(g_uart, &cfg);

	/* Print CFG */
	LOG_INF("UART initialized: %s, Baudrate: %d", g_uart->name, cfg.baudrate);
	LOG_INF("Data bits: %d, Stop bits: %d, Parity: %d, Flow control: %d",
		cfg.data_bits, cfg.stop_bits, cfg.parity, cfg.flow_ctrl);


	return 0;
}

/* Like: int c_uart_send_data(const void* data, size_t len) */
int uart_irq_send_data(const void *data, size_t len)
{
	if (g_uart == NULL || data == NULL) {
		LOG_ERR("Invalid UART device or data pointer");
		return -EINVAL;
	}

	const uint8_t *p = (const uint8_t *)data;
	size_t off = 0;

	/* Non-blocking-ish: waits in 1ms slices until space exists. */
	while (off < len) {
		uint32_t wrote = ring_buf_put(&tx_rb, p + off, (uint32_t)(len - off));
		off += wrote;

		if (wrote == 0) {
			k_sleep(K_MSEC(1));
		}
	}

	tx_kick(g_uart);
	return (int)len;
}

/* Like: int c_uart_read_data(void* buffer, size_t len, uint32_t timeout_ms) */
int uart_irq_read_data(void *buffer, size_t len, uint32_t timeout_ms)
{
    if (!g_uart || !buffer) return -EINVAL;
    if (len == 0) return 0;

    uint8_t *out = (uint8_t *)buffer;
    size_t off = 0;

    /* Overall deadline in uptime ms (INT64_MAX => forever) */
    const int64_t deadline = (timeout_ms == UINT32_MAX) ? INT64_MAX : (k_uptime_get() + (int64_t)timeout_ms);

    /* Inter-byte “quiet” timeout */
    const uint32_t gap_ms = 20;

    while (off < len) {
        /* Drain whatever is already in the ring buffer */
        uint32_t got = ring_buf_get(&rx_rb, out + off, (uint32_t)(len - off));
        if (got) {
            off += got;
            continue; /* keep draining without blocking */
        }

        /* Nothing buffered: decide whether to wait */
        const int64_t now = k_uptime_get();
        if (now >= deadline) break;

        /* Compute bounded wait time */
        int64_t wait_ms_i64;
        if (off > 0) {
            /* After first byte, only wait a short gap for trailing bytes */
            wait_ms_i64 = (int64_t)gap_ms;
        } else {
            /* Haven’t received anything yet: wait up to overall timeout (or forever) */
            wait_ms_i64 = (deadline == INT64_MAX) ? INT64_MAX : (deadline - now);
        }

        /* Clamp to remaining overall time (if not forever) */
        if (deadline != INT64_MAX) {
            const int64_t rem = deadline - now;
            if (rem <= 0) break;
            if (wait_ms_i64 > rem) wait_ms_i64 = rem;
        }

        if (wait_ms_i64 <= 0) break;

        /* Convert to Zephyr timeout safely */
        const k_timeout_t to = (wait_ms_i64 == INT64_MAX) ? K_FOREVER : K_MSEC((uint32_t)wait_ms_i64);

        /* Wait for ISR to signal arrival of more data */
        int rc = k_sem_take(&rx_sem, to);
        if (rc != 0) {
            /* timeout waiting */
            break;
        }
    }

    return (int)off;
}
/* Optional helpers (if you want them in the header)
atomic_val_t uart_irq_get_rx_drops(void) { return atomic_get(&rx_drops); }
atomic_val_t uart_irq_get_tx_kicks(void) { return atomic_get(&tx_kicks); }
*/
