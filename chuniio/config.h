#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

struct chuni_io_config {
    uint8_t vk_test[8];
    uint8_t vk_service[8];
    uint8_t vk_coin[8];
    uint8_t vk_ir_emu[8];
    uint8_t vk_ir[6];
    uint8_t vk_cell[32];
    uint8_t led_port;
    uint32_t led_rate;
    bool cab_led_output_pipe;
    bool cab_led_output_serial;
    bool controller_led_output_pipe;
    bool controller_led_output_serial;
    bool controller_led_output_openithm;
    wchar_t led_serial_port[16];
    int32_t led_serial_baud;
    bool brokenithm_udp;
    uint16_t brokenithm_udp_port;
    bool brokenithm_ios;
    bool brokenithm_web_server;
    uint16_t brokenithm_web_port;
    bool brokenithm_bind_local_only;
    bool foreground_only;
    bool foreground_keyboard_only;
    wchar_t foreground_window_title[260];
};

void chuni_io_config_load(
        struct chuni_io_config *cfg,
        const wchar_t *filename);
