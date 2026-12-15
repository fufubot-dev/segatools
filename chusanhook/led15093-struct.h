#pragma once

#include <stdint.h>

#include "chusanhook/led15093-cmd.h"

enum
{
    RGB15093_CMD_RESET = 0x10,
    RGB15093_CMD_SET_TIMEOUT = 0x11,
    RGB15093_CMD_SET_DISABLE_RESPONSE = 0x14,

    RGB15093_CMD_SET_LED_DIRECT = 0x82,

    RGB15093_CMD_GET_BOARD_INFO = 0xF0,
    RGB15093_CMD_GET_BOARD_STATUS = 0xF1,
    RGB15093_CMD_GET_FIRM_SUM = 0xF2,
    RGB15093_CMD_GET_PROTOCOL_VERSION = 0xF3,
};

// e0   02  01  01  (f0)  f4
// sync dst src len (cmd) sum

/* === 命令相关 === */

// === req ===

struct led15093_req_reset
{
    struct led15093_req_header req;
    uint8_t reset_code;
};

struct led15093_req_set_timeout
{
    struct led15093_req_header req;
    uint8_t timeout_upper;
    uint8_t timeout_lower;
};

struct led15093_req_set_disable_response
{
    struct led15093_req_header req;
    uint8_t enable;
};

struct led15093_req_set_led_direct
{
    struct led15093_req_header req;
    uint8_t led_colors[198];
};

struct led15093_req_get_board_status
{
    struct led15093_req_header req;
    uint8_t flag_clear;
};

union led15093_req_any
{
    uint8_t bytes[256];
    struct led15093_req_header simple;
    struct led15093_req_set_timeout set_timeout;
    struct led15093_req_set_disable_response set_disable_response;
    struct led15093_req_set_led_direct set_led_direct;
    struct led15093_req_get_board_status get_board_status;
    struct led15093_req_reset reset;
};

// === res ===

struct led15093_res_get_board_info
{
    struct led15093_res_header res;
    uint8_t payload[16];
};

struct led15093_res_get_protocol_version
{
    struct led15093_res_header res;
    uint8_t appli_mode;
    uint8_t major;
    uint8_t minor;
};

struct led15093_res_get_firm_sum
{
    struct led15093_res_header res;
    uint8_t sum_upper;
    uint8_t sum_lower;
};

struct led15093_res_set_timeout
{
    struct led15093_res_header res;
    uint8_t timeout_upper;
    uint8_t timeout_lower;
};

struct led15093_res_get_board_status
{
    struct led15093_res_header res;
    uint8_t ack_board_flag;
    uint8_t ack_uart_flag;
    uint8_t ack_cmd_flag;
    uint8_t dipsw;
};

struct led15093_res_set_disable_response
{
    struct led15093_res_header res;
    uint8_t enable;
};

union led15093_res_any
{
    uint8_t bytes[256];
    struct led15093_res_header simple;

    struct led15093_res_get_board_info get_board_info;
    struct led15093_res_get_protocol_version get_protocol_version;
    struct led15093_res_get_firm_sum get_firm_sum;
    struct led15093_res_set_timeout set_timeout;
    struct led15093_res_get_board_status get_board_status;
    struct led15093_res_set_disable_response set_disable_response;
};
