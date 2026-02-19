/*
Goal: parse SIM7000 responses into a clean structure:
  - echo (optional)
  - payload lines (0..N, e.g. "+CGNSINF: ...")
  - final result ("OK"/"ERROR"/"+CME ERROR: x"/"+CMS ERROR: x")
Without requiring NUL termination, and tolerant to partial reads.

Key options:
  1) "Read until final result" (recommended): keep reading UART until we see OK/ERROR line.
  2) Parse line-by-line and classify:
        - echo line == command we sent (after trimming)
        - final result lines: OK / ERROR / +CME ERROR / +CMS ERROR
        - everything else is payload/URC
  3) Provide helper to get first line matching a prefix ("+CGNSINF:") from payload.

Below is drop-in code to replace your current send_cmd + ad-hoc strstr.
It keeps your uart_irq_* API.
*/

#include "at_core.h"
#include "uart_irq/uart_irq.h"
#include "sim7000g/sim7000g.h"

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <string.h>
#include <ctype.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>

LOG_MODULE_REGISTER(sim_uart_ctrl, LOG_LEVEL_DBG);


/* --- Helpers: trim / line scan (works on non-NUL terminated buffers) --- */
static inline bool is_eol(char c) { return (c == '\n' || c == '\r'); }

static size_t trim_lr_span(const char *s, size_t n, size_t *out_l, size_t *out_r)
{
    size_t l = 0, r = n;
    while (l < r && (s[l] == ' ' || s[l] == '\t' || s[l] == '\r')) l++;
    while (r > l && (s[r - 1] == ' ' || s[r - 1] == '\t' || s[r - 1] == '\r')) r--;
    *out_l = l; *out_r = r;
    return r - l;
}

/* Compare a line span [p, p+len) with a C string token (case-sensitive) */
static bool line_eq_token(const char *p, size_t len, const char *tok)
{
    size_t tl = strlen(tok);
    if (len != tl) return false;
    return (memcmp(p, tok, tl) == 0);
}

/* Match prefix (e.g., "+CGNSINF:") */
static bool line_has_prefix(const char *p, size_t len, const char *prefix)
{
    size_t pl = strlen(prefix);
    if (len < pl) return false;
    return (memcmp(p, prefix, pl) == 0);
}

/* Parse "+CME ERROR: <n>" / "+CMS ERROR: <n>" */
static bool parse_err_code(const char *p, size_t len, const char *prefix, int *out_code)
{
    size_t pl = strlen(prefix);
    if (len <= pl) return false;
    if (memcmp(p, prefix, pl) != 0) return false;

    /* skip spaces */
    size_t i = pl;
    while (i < len && (p[i] == ' ' || p[i] == '\t')) i++;

    int sign = 1;
    if (i < len && p[i] == '-') { sign = -1; i++; }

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
    at_result_t r = { .kind = AT_RES_NONE, .code = 0 };

    if (line_eq_token(p, len, "OK")) {
        r.kind = AT_RES_OK;
        return r;
    }
    if (line_eq_token(p, len, "ERROR")) {
        r.kind = AT_RES_ERROR;
        return r;
    }

    int code = 0;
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

/* --- Read and parse until we get a final result line (OK/ERROR/...) --- */
/*
Design choice: do NOT assume a single uart_irq_read_data() returns everything.
We keep reading chunks until:
  - we have seen a final result line, or
  - timeout overall expires, or
  - buffer full
We parse complete CRLF lines as they arrive.
We can either store payload lines by copying into a backing store, or (simpler)
store them as pointers into a mutable backing buffer that we keep NUL-terminating per line.
We'll NUL-terminate line ends in-place (safe since we own rx_buf).
*/
static int at_send_and_parse(const char *cmd, size_t cmd_len,
                             char *rx_buf, size_t rx_max,
                             uint32_t timeout_ms,
                             at_response_t *out)
{
    if (!cmd || cmd_len == 0 || !rx_buf || rx_max < 8 || !out) {
        return -EINVAL;
    }

    memset(out, 0, sizeof(*out));
    out->result.kind = AT_RES_NONE;

    /* TX: command + CRLF */
    char tx[128];
    if (cmd_len + (sizeof(CMD_TERMINATOR) - 1) >= sizeof(tx)) {
        return -EMSGSIZE;
    }
    memcpy(tx, cmd, cmd_len);
    memcpy(tx + cmd_len, CMD_TERMINATOR, sizeof(CMD_TERMINATOR) - 1);
    size_t tx_len = cmd_len + sizeof(CMD_TERMINATOR) - 1;

    int sent = uart_irq_send_data(tx, tx_len);
    LOG_DBG("AT TX (%d): %.*s", sent, (int)tx_len, tx);

    /* RX accumulate + line parse */
    size_t used = 0;
    size_t line_start = 0;

    int64_t t0 = k_uptime_get();
    while (true) {
        int64_t now = k_uptime_get();
        if ((uint32_t)(now - t0) >= timeout_ms) {
            /* timeout overall */
            break;
        }

        /* read with a small slice timeout to allow incremental parsing */
        uint32_t slice = 100; /* ms */
        uint32_t rem = timeout_ms - (uint32_t)(now - t0);
        if (slice > rem) slice = rem;

        int rd = uart_irq_read_data(rx_buf + used, rx_max - used, slice);
        if (rd < 0) return rd;
        if (rd == 0) continue;

        used += (size_t)rd;

        /* parse complete lines: split on '\n' and trim '\r' */
        for (size_t i = line_start; i < used; i++) {
            if (rx_buf[i] == '\n') {
                size_t raw_l = line_start;
                size_t raw_r = i; /* exclude '\n' */
                if (raw_r > raw_l && rx_buf[raw_r - 1] == '\r') raw_r--;

                /* trim spaces/tabs */
                size_t tl, tr;
                size_t tlen = trim_lr_span(&rx_buf[raw_l], raw_r - raw_l, &tl, &tr);
                const char *lp = &rx_buf[raw_l + tl];
                size_t llen = tlen;

                /* NUL-terminate this line in-place for convenience (safe within buffer) */
                rx_buf[raw_l + tr] = '\0';

                if (llen > 0) {
                    /* echo detection: some firmwares echo exactly the command (without CRLF) */
                    /* normalize: compare against cmd span (cmd may not be NUL) */
                    if (!out->has_echo && llen == cmd_len && memcmp(lp, cmd, cmd_len) == 0) {
                        out->has_echo = true;
                        size_t cpy = (cmd_len < (AT_ECHO_MAX - 1)) ? cmd_len : (AT_ECHO_MAX - 1);
                        memcpy(out->echo, cmd, cpy);
                        out->echo[cpy] = '\0';
                    } else {
                        /* final result? */
                        at_result_t res = classify_result_line(lp, llen);
                        if (res.kind != AT_RES_NONE) {
                            out->result = res;
                            /* done parsing; we can return early */
                            return (int)used;
                        }

                        /* payload (includes "+CGNSINF:" etc). store up to AT_PAYLOAD_MAX lines */
                        if (out->payload_count < AT_PAYLOAD_MAX) {
                            out->payload[out->payload_count++] = lp; /* pointer into rx_buf */
                        }
                    }
                }

                line_start = i + 1;
            }
        }

        if (used >= rx_max) {
            /* buffer full; stop */
            break;
        }
    }

    /* If we get here: no final OK/ERROR seen */
    return (int)used; /* caller decides what to do; out->result.kind == NONE */
}


// TODO: Relocate the functions below to sim7000g.c and use at_send_and_parse + at_payload_find_prefix for cleaner logic.
/* Example: parse +CGNSINF reliably from the parsed payload line */
static int parse_cgnsinf_line(const char *line, sim7000_gnss_info_t *info)
{
    if (!line || !info) return -EINVAL;
    const char *p = strstr(line, "+CGNSINF:");
    if (!p) return -ENOENT;
    p += strlen("+CGNSINF:");

    /* skip optional spaces */
    while (*p == ' ' || *p == '\t') p++;

    /* Tokenize in-place: safe because at_send_and_parse NUL-terminated each line */
    char *ctx = NULL;
    char *w = (char *)p;

    int field = 0;
    for (char *tok = strtok_r(w, ",", &ctx); tok; tok = strtok_r(NULL, ",", &ctx), field++) {
        switch (field) {
            case 0: info->gnss_run_status = atoi(tok); break;
            case 1: info->fix_status = atoi(tok); break;
            case 2: strncpy(info->utc_datetime, tok, sizeof(info->utc_datetime)-1);
                    info->utc_datetime[sizeof(info->utc_datetime)-1] = '\0';
                    break;
            case 3: info->latitude = atof(tok); break;
            case 4: info->longitude = atof(tok); break;
            case 5: info->altitude_msl = atof(tok); break;
            case 6: info->speed_kmh = atof(tok); break;
            case 7: info->course_deg = atof(tok); break;
            case 8: info->fix_mode = atoi(tok); break;
            case 10: info->hdop = atof(tok); break;
            case 11: info->pdop = atof(tok); break;
            case 12: info->vdop = atof(tok); break;
            case 14: info->sats_in_view = atoi(tok); break;
            case 15: info->sats_used_gps = atoi(tok); break;
            case 16: info->sats_used_glonass = atoi(tok); break;
            case 18: info->cn0_max = atoi(tok); break;
            case 19: info->hpa = atof(tok); break;
            case 20: info->vpa = atof(tok); break;
            default: break;
        }
    }
    return 0;
}

int at_exec(at_ctx_t *ctx,
            const char *cmd,
            uint32_t timeout_ms)
{
    if (!ctx || !cmd) return -EINVAL;

    return at_send_and_parse(cmd,
                             strlen(cmd),
                             ctx->rx_buf,
                             sizeof(ctx->rx_buf),
                             timeout_ms,
                             &ctx->rsp);
}

/* Helper: get first payload line with prefix (e.g. "+CGNSINF:") */
const char *at_payload_find_prefix(const at_response_t *rsp, const char *prefix)
{
    if (!rsp || !prefix) return NULL;
    for (uint8_t i = 0; i < rsp->payload_count; i++) {
        const char *l = rsp->payload[i];
        if (!l) continue;
        if (strncmp(l, prefix, strlen(prefix)) == 0) return l;
    }
    return NULL;
}

/* --- How you use it --- */
/*
Replace your send_cmd() usage with:

char rx[SIMCOM_RSP_MAX_LENGTH];
at_response_t rsp;
int n = at_send_and_parse("AT+CGNSINF", strlen("AT+CGNSINF"), rx, sizeof(rx), 800, &rsp);

Then:
  - rsp.has_echo / rsp.echo
  - rsp.payload[0..payload_count-1] lines (clean)
  - rsp.result.kind (OK/ERROR/...) and rsp.result.code

And for CGNSINF:
  const char *l = at_payload_find_prefix(&rsp, "+CGNSINF:");
  parse_cgnsinf_line(l, &gnss_info);

Also fix your "verify AT" logic: don't strncmp rsp_buf with "OK" at offset 0.
Use rsp.result.kind == AT_RES_OK.
*/

/*
MODE → bits 0–3

SPEED → bits 4–7

ENABLE → bit 8

Preserve all other bits

Mask inputs
*/

#define MODE_MSK 0xF
#define SPD_MSK  0xF0
#define EN_MSK   0x100
uint32_t reg_config(uint32_t reg,
                    uint8_t mode,
                    uint8_t speed,
                    uint8_t enable)
{
    reg |= mode & MODE_MSK;
    reg |= (speed << 4) & SPD_MSK;
    reg |= (enable << 8) & EN_MSK;
    return reg;
}