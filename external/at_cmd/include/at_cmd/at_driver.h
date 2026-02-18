#ifndef AT_DRIVER_H
#define AT_DRIVER_H

#include "at_cmd/at_types.h"
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define AT_DRIVER_MAX_CMD_LEN   128
#define AT_DRIVER_QUEUE_DEPTH   4

typedef int (*at_transport_write_t)(const uint8_t *data, size_t len);

/* URC callback */
typedef void (*at_urc_callback_t)(const char *line, void *user);

/* Command completion callback */
typedef void (*at_cmd_callback_t)(const at_response_t *rsp, void *user);

typedef struct {
    char cmd[AT_DRIVER_MAX_CMD_LEN];
    uint32_t timeout_ms;
    at_cmd_callback_t callback;
    void *user;
} at_cmd_entry_t;

typedef enum {
    AT_DRV_IDLE = 0,
    AT_DRV_WAITING
} at_driver_state_t;

typedef struct {
    at_ctx_t core;

    at_transport_write_t write;

    at_urc_callback_t urc_cb;
    void *urc_user;

    at_cmd_entry_t queue[AT_DRIVER_QUEUE_DEPTH];
    uint8_t head;
    uint8_t tail;
    uint8_t count;

    at_cmd_entry_t active;
    at_driver_state_t state;

    uint32_t start_time_ms;

} at_driver_t;

/* Init driver */
void at_driver_init(at_driver_t *drv,
                    char *rx_buf,
                    size_t rx_size,
                    at_transport_write_t write_fn);

/* Optional URC registration */
void at_driver_set_urc_handler(at_driver_t *drv,
                               at_urc_callback_t cb,
                               void *user);

/* Enqueue command */
bool at_driver_send(at_driver_t *drv,
                    const char *cmd,
                    uint32_t timeout_ms,
                    at_cmd_callback_t cb,
                    void *user);

/* Feed incoming bytes */
void at_driver_feed(at_driver_t *drv,
                    const uint8_t *data,
                    size_t len);

/* Poll for timeout handling (caller provides current time) */
void at_driver_poll(at_driver_t *drv,
                    uint32_t now_ms);

#ifdef __cplusplus
}
#endif

#endif
