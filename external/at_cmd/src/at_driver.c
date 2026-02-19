#include "at_cmd/at_driver.h"
#include "at_cmd/at_types.h"
#include "at_core.h"

#include <string.h>



static void response_reset(at_response_t *rsp)
{
    memset(rsp, 0, sizeof(*rsp));
}

static void start_next(at_driver_t *drv, uint32_t now_ms)
{
    if (drv->count == 0)
        return;

    drv->active = drv->queue[drv->head];
    drv->head = (drv->head + 1) % AT_DRIVER_QUEUE_DEPTH;
    drv->count--;

    response_reset(&drv->response);
    at_core_reset(&drv->core);
    at_core_start(&drv->core, drv->active.cmd);

    char tx[AT_DRIVER_MAX_CMD_LEN + 2];
    size_t len = strlen(drv->active.cmd);
    memcpy(tx, drv->active.cmd, len);
    tx[len++] = '\r';
    tx[len++] = '\n';

    drv->write((uint8_t *)tx, len);

    drv->waiting = true;
    drv->start_time = now_ms;
}

void at_driver_init(at_driver_t *drv,
                    char *rx_buf,
                    size_t rx_size,
                    at_transport_write_t write_fn)
{
    memset(drv, 0, sizeof(*drv));
    drv->write = write_fn;
    at_core_init(&drv->core, rx_buf, rx_size);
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
    if (drv->count >= AT_DRIVER_QUEUE_DEPTH)
        return false;

    at_cmd_entry_t *e = &drv->queue[drv->tail];
    memset(e, 0, sizeof(*e));

    strcpy(e->cmd, cmd);
    e->timeout_ms = timeout_ms;
    e->callback = cb;
    e->user = user;

    drv->tail = (drv->tail + 1) % AT_DRIVER_QUEUE_DEPTH;
    drv->count++;

    if (!drv->waiting)
        start_next(drv, 0);

    return true;
}

void at_driver_feed(at_driver_t *drv,
                    const uint8_t *data,
                    size_t len)
{
    at_core_feed(&drv->core, data, len);

    at_line_event_t evt;

    while (at_core_next_event(&drv->core, &evt)) {

        switch (evt.type) {

            case AT_LINE_ECHO:
                drv->response.has_echo = true;
                strncpy(drv->response.echo, evt.line, AT_ECHO_MAX - 1);
                break;

            case AT_LINE_PAYLOAD:

                if (drv->urc_matcher &&
                    drv->urc_matcher(evt.line)) {

                    if (drv->urc_cb)
                        drv->urc_cb(evt.line, drv->urc_user);

                    break;
                }

                if (drv->waiting) {
                    if (drv->response.payload_count < AT_PAYLOAD_MAX)
                        drv->response.payload[drv->response.payload_count++] = evt.line;
                } else {
                    if (drv->urc_cb)
                        drv->urc_cb(evt.line, drv->urc_user);
                }

                break;

            case AT_LINE_FINAL:
                if (drv->waiting) {
                    drv->response.result = evt.result;

                    if (drv->active.callback)
                        drv->active.callback(&drv->response, drv->active.user);

                    drv->waiting = false;
                    start_next(drv, drv->start_time);
                }
                break;

            default:
                break;
        }
    }
}

void at_driver_poll(at_driver_t *drv,
                    uint32_t now_ms)
{
    if (!drv->waiting)
        return;

    if ((now_ms - drv->start_time) >= drv->active.timeout_ms) {

        if (drv->active.callback)
            drv->active.callback(&drv->response, drv->active.user);

        drv->waiting = false;
        start_next(drv, now_ms);
    }
}

void at_driver_set_urc_matcher(at_driver_t *drv,
                               at_urc_matcher_t matcher)
{
    drv->urc_matcher = matcher;
}
