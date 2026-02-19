#ifndef SIM_AT_CORE_H
#define SIM_AT_CORE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#if defined(__cplusplus)
extern "C" {
#endif

#define CMD_TERMINATOR "\r\n"
#define AT_LINE_MAX     192
#define AT_ECHO_MAX     128
#define AT_RX_MAX       512
#define AT_PAYLOAD_MAX  6   /* tune: how many payload lines you want to keep */



/* --- Result classification --- */
typedef enum {
    AT_RES_NONE = 0,
    AT_RES_OK,
    AT_RES_ERROR,
    AT_RES_CME_ERROR,
    AT_RES_CMS_ERROR,
} at_result_kind_t;

typedef struct {
    at_result_kind_t kind;
    int code; /* for CME/CMS; 0 otherwise */
} at_result_t;

typedef struct {
    bool has_echo;
    char echo[AT_ECHO_MAX];

    /* store payload lines as pointers into backing buffer, or copy into fixed storage */
    const char *payload[AT_PAYLOAD_MAX];
    uint8_t payload_count;

    at_result_t result;
} at_response_t;

typedef struct {
    char rx_buf[AT_RX_MAX];
    at_response_t rsp;
} at_ctx_t;

int at_exec(at_ctx_t *ctx,
            const char *cmd,
            uint32_t timeout_ms);

const char *at_payload_find_prefix(const at_response_t *rsp,
                                   const char *prefix);

#if defined(__cplusplus)
}
#endif


#endif /* SIM_AT_CORE_H */