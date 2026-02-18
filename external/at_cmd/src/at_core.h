#ifndef AT_CORE_H
#define AT_CORE_H

#include "at_cmd/at_types.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define AT_LINE_MAX     192
#define AT_ECHO_MAX     128
#define AT_PAYLOAD_MAX  6

/* --- Result classification --- */




/* Initialize context with caller-owned RX buffer */
void at_init(at_ctx_t *ctx, char *rx_buf, size_t rx_size);

/* Reset parser state (keep buffer association) */
void at_reset(at_ctx_t *ctx);

/* Start a new command parse session */
void at_start(at_ctx_t *ctx, const char *cmd);

/* Feed incoming bytes (incremental) */
int at_feed(at_ctx_t *ctx, const uint8_t *data, size_t len);

/* Query completion */
bool at_is_complete(const at_ctx_t *ctx);

/* Utility: find first payload line with prefix */
const char *at_payload_find_prefix(const at_response_t *rsp,
                                   const char *prefix);

#ifdef __cplusplus
}
#endif

#endif
