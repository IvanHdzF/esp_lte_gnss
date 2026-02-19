#ifndef AT_TYPES_H
#define AT_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define AT_PAYLOAD_MAX  24
#define AT_ECHO_MAX     128

typedef enum {
    AT_RES_NONE = 0,
    AT_RES_OK,
    AT_RES_ERROR,
    AT_RES_CME_ERROR,
    AT_RES_CMS_ERROR,
} at_result_kind_t;

typedef struct {
    at_result_kind_t kind;
    int code;
} at_result_t;

typedef struct {
    bool has_echo;
    char echo[AT_ECHO_MAX];

    const char *payload[AT_PAYLOAD_MAX];
    uint8_t payload_count;

    at_result_t result;
} at_response_t;


typedef enum {
    AT_LINE_NONE = 0,
    AT_LINE_ECHO,
    AT_LINE_PAYLOAD,
    AT_LINE_FINAL,
    AT_LINE_UNKNOWN
} at_line_type_t;

typedef struct {
    at_line_type_t type;
    const char *line;
    at_result_t result; /* valid if FINAL */
} at_line_event_t;

typedef struct {
    char *rx_buf;
    size_t rx_max;

    size_t used;
    size_t parse_pos;
    size_t line_start;

    const char *cmd;
    size_t cmd_len;

} at_ctx_t;




#ifdef __cplusplus
}
#endif

#endif
