#include "at_core.h"
#include <string.h>
#include <ctype.h>

static size_t trim_span(char *s, size_t len)
{
    size_t l = 0;
    size_t r = len;

    while (l < r && (s[l] == ' ' || s[l] == '\t' || s[l] == '\r'))
        l++;

    while (r > l && (s[r - 1] == ' ' || s[r - 1] == '\t' || s[r - 1] == '\r'))
        r--;

    if (l > 0)
        memmove(s, s + l, r - l);

    s[r - l] = '\0';
    return r - l;
}

static at_result_t classify_final(const char *line)
{
    at_result_t r = { AT_RES_NONE, 0 };

    if (strcmp(line, "OK") == 0) {
        r.kind = AT_RES_OK;
        return r;
    }

    if (strcmp(line, "ERROR") == 0) {
        r.kind = AT_RES_ERROR;
        return r;
    }

    if (strncmp(line, "+CME ERROR:", 11) == 0) {
        r.kind = AT_RES_CME_ERROR;
        r.code = atoi(line + 11);
        return r;
    }

    if (strncmp(line, "+CMS ERROR:", 11) == 0) {
        r.kind = AT_RES_CMS_ERROR;
        r.code = atoi(line + 11);
        return r;
    }

    return r;
}

void at_core_init(at_ctx_t *ctx, char *rx_buf, size_t size)
{
    ctx->rx_buf = rx_buf;
    ctx->rx_max = size;
    at_core_reset(ctx);
}

void at_core_reset(at_ctx_t *ctx)
{
    ctx->used = 0;
    ctx->parse_pos = 0;
    ctx->line_start = 0;
    ctx->cmd = NULL;
    ctx->cmd_len = 0;
}

void at_core_start(at_ctx_t *ctx, const char *cmd)
{
    ctx->cmd = cmd;
    ctx->cmd_len = strlen(cmd);
}

void at_core_feed(at_ctx_t *ctx, const uint8_t *data, size_t len)
{
    if (ctx->used + len > ctx->rx_max)
        return; /* overflow protection: drop */

    memcpy(ctx->rx_buf + ctx->used, data, len);
    ctx->used += len;
}

bool at_core_next_event(at_ctx_t *ctx, at_line_event_t *evt)
{
    while (ctx->parse_pos < ctx->used) {

        if (ctx->rx_buf[ctx->parse_pos] == '\n') {

            size_t start = ctx->line_start;
            size_t end = ctx->parse_pos;

            if (end > start && ctx->rx_buf[end - 1] == '\r')
                end--;

            char *line = &ctx->rx_buf[start];
            size_t len = end - start;

            line[len] = '\0';
            trim_span(line, len);

            ctx->line_start = ctx->parse_pos + 1;
            ctx->parse_pos++;

            if (strlen(line) == 0)
                continue;

            /* Echo */
            if (ctx->cmd &&
                strlen(line) == ctx->cmd_len &&
                memcmp(line, ctx->cmd, ctx->cmd_len) == 0) {
                evt->type = AT_LINE_ECHO;
                evt->line = line;
                return true;
            }

            /* Final */
            at_result_t res = classify_final(line);
            if (res.kind != AT_RES_NONE) {
                evt->type = AT_LINE_FINAL;
                evt->line = line;
                evt->result = res;
                return true;
            }

            /* Default payload */
            evt->type = AT_LINE_PAYLOAD;
            evt->line = line;
            return true;
        }

        ctx->parse_pos++;
    }

    return false;
}
