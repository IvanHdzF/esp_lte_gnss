#include "at_core.h"
#include "at_cmd/at_types.h"
#include <string.h>
#include <ctype.h>

/* --- Internal helpers --- */

static inline bool is_eol(char c)
{
    return (c == '\n' || c == '\r');
}

static size_t trim_lr_span(const char *s, size_t n,
                           size_t *out_l, size_t *out_r)
{
    size_t l = 0, r = n;

    while (l < r && (s[l] == ' ' || s[l] == '\t' || s[l] == '\r')) l++;
    while (r > l && (s[r - 1] == ' ' || s[r - 1] == '\t' || s[r - 1] == '\r')) r--;

    *out_l = l;
    *out_r = r;
    return r - l;
}

static bool line_eq_token(const char *p, size_t len, const char *tok)
{
    size_t tl = strlen(tok);
    return (len == tl) && (memcmp(p, tok, tl) == 0);
}

static bool parse_err_code(const char *p, size_t len,
                           const char *prefix, int *out_code)
{
    size_t pl = strlen(prefix);
    if (len <= pl) return false;
    if (memcmp(p, prefix, pl) != 0) return false;

    size_t i = pl;
    while (i < len && (p[i] == ' ' || p[i] == '\t')) i++;

    int sign = 1;
    if (i < len && p[i] == '-') {
        sign = -1;
        i++;
    }

    int v = 0;
    bool any = false;

    while (i < len && isdigit((unsigned char)p[i])) {
        any = true;
        v = (v * 10) + (p[i] - '0');
        i++;
    }

    if (!any) return false;

    *out_code = v * sign;
    return true;
}

static at_result_t classify_result_line(const char *p, size_t len)
{
    at_result_t r = { AT_RES_NONE, 0 };

    if (line_eq_token(p, len, "OK")) {
        r.kind = AT_RES_OK;
        return r;
    }

    if (line_eq_token(p, len, "ERROR")) {
        r.kind = AT_RES_ERROR;
        return r;
    }

    int code;

    if (parse_err_code(p, len, "+CME ERROR:", &code)) {
        r.kind = AT_RES_CME_ERROR;
        r.code = code;
        return r;
    }

    if (parse_err_code(p, len, "+CMS ERROR:", &code)) {
        r.kind = AT_RES_CMS_ERROR;
        r.code = code;
        return r;
    }

    return r;
}

/* --- Public API --- */

void at_init(at_ctx_t *ctx, char *rx_buf, size_t rx_size)
{
    ctx->rx_buf = rx_buf;
    ctx->rx_max = rx_size;
    at_reset(ctx);
}

void at_reset(at_ctx_t *ctx)
{
    ctx->used = 0;
    ctx->line_start = 0;
    ctx->cmd = NULL;
    ctx->cmd_len = 0;
    ctx->complete = false;
    memset(&ctx->rsp, 0, sizeof(ctx->rsp));
}

void at_start(at_ctx_t *ctx, const char *cmd)
{
    ctx->cmd = cmd;
    ctx->cmd_len = strlen(cmd);
    ctx->complete = false;
    ctx->used = 0;
    ctx->line_start = 0;
    memset(&ctx->rsp, 0, sizeof(ctx->rsp));
}

int at_feed(at_ctx_t *ctx, const uint8_t *data, size_t len)
{
    if (ctx->complete) return 0;
    if (!ctx->rx_buf) return -1;

    if (ctx->used + len > ctx->rx_max)
        return -2; /* overflow */

    memcpy(ctx->rx_buf + ctx->used, data, len);
    ctx->used += len;

    for (size_t i = ctx->line_start; i < ctx->used; i++) {
        if (ctx->rx_buf[i] == '\n') {

            size_t raw_l = ctx->line_start;
            size_t raw_r = i;

            if (raw_r > raw_l && ctx->rx_buf[raw_r - 1] == '\r')
                raw_r--;

            size_t tl, tr;
            size_t tlen = trim_lr_span(&ctx->rx_buf[raw_l],
                                       raw_r - raw_l,
                                       &tl, &tr);

            char *lp = &ctx->rx_buf[raw_l + tl];

            ctx->rx_buf[raw_l + tr] = '\0';

            if (tlen > 0) {

                /* Echo */
                if (!ctx->rsp.has_echo &&
                    tlen == ctx->cmd_len &&
                    memcmp(lp, ctx->cmd, ctx->cmd_len) == 0)
                {
                    ctx->rsp.has_echo = true;
                    size_t cpy = (ctx->cmd_len < AT_ECHO_MAX - 1)
                                   ? ctx->cmd_len
                                   : AT_ECHO_MAX - 1;

                    memcpy(ctx->rsp.echo, ctx->cmd, cpy);
                    ctx->rsp.echo[cpy] = '\0';
                }
                else {

                    at_result_t res = classify_result_line(lp, tlen);
                    if (res.kind != AT_RES_NONE) {
                        ctx->rsp.result = res;
                        ctx->complete = true;
                        return 0;
                    }

                    if (ctx->rsp.payload_count < AT_PAYLOAD_MAX) {
                        ctx->rsp.payload[ctx->rsp.payload_count++] = lp;
                    }
                }
            }

            ctx->line_start = i + 1;
        }
    }

    return 0;
}

bool at_is_complete(const at_ctx_t *ctx)
{
    return ctx->complete;
}

const char *at_payload_find_prefix(const at_response_t *rsp,
                                   const char *prefix)
{
    if (!rsp || !prefix) return NULL;

    size_t pl = strlen(prefix);

    for (uint8_t i = 0; i < rsp->payload_count; i++) {
        const char *l = rsp->payload[i];
        if (l && strncmp(l, prefix, pl) == 0)
            return l;
    }

    return NULL;
}
