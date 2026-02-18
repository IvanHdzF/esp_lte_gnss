#include "at_cmd/at_driver.h"
#include "at_cmd/at_types.h"
#include "at_core.h"

#include <string.h>

static bool queue_push(at_driver_t *drv, const at_cmd_entry_t *e)
{
    if (drv->count >= AT_DRIVER_QUEUE_DEPTH)
        return false;

    drv->queue[drv->tail] = *e;
    drv->tail = (drv->tail + 1) % AT_DRIVER_QUEUE_DEPTH;
    drv->count++;
    return true;
}

static bool queue_pop(at_driver_t *drv, at_cmd_entry_t *out)
{
    if (drv->count == 0)
        return false;

    *out = drv->queue[drv->head];
    drv->head = (drv->head + 1) % AT_DRIVER_QUEUE_DEPTH;
    drv->count--;
    return true;
}

static void start_next(at_driver_t *drv, uint32_t now_ms)
{
    if (drv->state != AT_DRV_IDLE)
        return;

    if (!queue_pop(drv, &drv->active))
        return;

    at_reset(&drv->core);
    at_start(&drv->core, drv->active.cmd);

    /* send cmd + CRLF */
    char tx[AT_DRIVER_MAX_CMD_LEN + 2];
    size_t len = strlen(drv->active.cmd);
    memcpy(tx, drv->active.cmd, len);
    tx[len++] = '\r';
    tx[len++] = '\n';

    drv->write((const uint8_t *)tx, len);

    drv->start_time_ms = now_ms;
    drv->state = AT_DRV_WAITING;
}

void at_driver_init(at_driver_t *drv,
                    char *rx_buf,
                    size_t rx_size,
                    at_transport_write_t write_fn)
{
    memset(drv, 0, sizeof(*drv));
    drv->write = write_fn;
    at_init(&drv->core, rx_buf, rx_size);
}

void at_driver_set_urc_handler(at_driver_t *drv,
                               at_urc_callback_t cb,
                               void *user)
{
    drv->urc_cb = cb;
    drv->urc_user = user;
}

bool at_driver_send(at_driver_t *drv,
                    const char *cmd,
                    uint32_t timeout_ms,
                    at_cmd_callback_t cb,
                    void *user)
{
    at_cmd_entry_t e = {0};

    if (strlen(cmd) >= AT_DRIVER_MAX_CMD_LEN)
        return false;

    strcpy(e.cmd, cmd);
    e.timeout_ms = timeout_ms;
    e.callback = cb;
    e.user = user;

    if (!queue_push(drv, &e))
        return false;

    if (drv->state == AT_DRV_IDLE)
        start_next(drv, 0); /* will be corrected on poll */

    return true;
}

void at_driver_feed(at_driver_t *drv,
                    const uint8_t *data,
                    size_t len)
{
    at_feed(&drv->core, data, len);

    /* If command active */
    if (drv->state == AT_DRV_WAITING) {

        if (at_is_complete(&drv->core)) {

            if (drv->active.callback)
                drv->active.callback(&drv->core.rsp,
                                     drv->active.user);

            drv->state = AT_DRV_IDLE;
            at_reset(&drv->core);
            start_next(drv, drv->start_time_ms);
        }

        return;
    }

    /* If idle and payload lines exist -> treat as URC */
    if (drv->core.rsp.payload_count > 0) {

        if (drv->urc_cb) {
            for (uint8_t i = 0; i < drv->core.rsp.payload_count; i++) {
                drv->urc_cb(drv->core.rsp.payload[i],
                            drv->urc_user);
            }
        }

        at_reset(&drv->core);
    }
}

void at_driver_poll(at_driver_t *drv,
                    uint32_t now_ms)
{
    if (drv->state != AT_DRV_WAITING)
        return;

    uint32_t elapsed = now_ms - drv->start_time_ms;

    if (elapsed >= drv->active.timeout_ms) {

        /* timeout */
        if (drv->active.callback)
            drv->active.callback(&drv->core.rsp,
                                 drv->active.user);

        drv->state = AT_DRV_IDLE;
        at_reset(&drv->core);
        start_next(drv, now_ms);
    }
}
