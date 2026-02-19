#ifndef AT_CORE_H
#define AT_CORE_H

#include "at_cmd/at_types.h"
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>



void at_core_init(at_ctx_t *ctx, char *rx_buf, size_t size);
void at_core_reset(at_ctx_t *ctx);
void at_core_start(at_ctx_t *ctx, const char *cmd);
void at_core_feed(at_ctx_t *ctx, const uint8_t *data, size_t len);
bool at_core_next_event(at_ctx_t *ctx, at_line_event_t *evt);

#endif
