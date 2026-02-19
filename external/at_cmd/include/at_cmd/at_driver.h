#ifndef AT_DRIVER_H
#define AT_DRIVER_H

#include "at_cmd/at_types.h"
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

#define AT_DRIVER_MAX_CMD_LEN   128
#define AT_DRIVER_QUEUE_DEPTH   4

typedef int (*at_transport_write_t)(const uint8_t *data, size_t len);
typedef void (*at_urc_callback_t)(const char *line, void *user);
typedef void (*at_cmd_callback_t)(const at_response_t *rsp, void *user);
typedef bool (*at_urc_matcher_t)(const char *line);

typedef struct {
    char cmd[AT_DRIVER_MAX_CMD_LEN];
    uint32_t timeout_ms;
    at_cmd_callback_t callback;
    void *user;
} at_cmd_entry_t;

struct at_driver {

    at_ctx_t core;
    at_transport_write_t write;

    at_urc_callback_t urc_cb;
    void *urc_user;

    at_cmd_entry_t queue[AT_DRIVER_QUEUE_DEPTH];
    uint8_t head;
    uint8_t tail;
    uint8_t count;

    at_cmd_entry_t active;
    bool waiting;

    uint32_t start_time;

    at_response_t response;

    at_urc_matcher_t urc_matcher;
};


typedef struct at_driver at_driver_t;



void at_driver_init(at_driver_t *drv,
                    char *rx_buf,
                    size_t rx_size,
                    at_transport_write_t write_fn);

void at_driver_set_urc_handler(at_driver_t *drv,
                               at_urc_callback_t cb,
                               void *user);

bool at_driver_send(at_driver_t *drv,
                    const char *cmd,
                    uint32_t timeout_ms,
                    at_cmd_callback_t cb,
                    void *user);

void at_driver_feed(at_driver_t *drv,
                    const uint8_t *data,
                    size_t len);

void at_driver_poll(at_driver_t *drv,
                    uint32_t now_ms);

void at_driver_set_urc_matcher(at_driver_t *drv,
                               at_urc_matcher_t matcher);

#endif
