#pragma once

#include <stddef.h>
#include <stdint.h>

#include <stdbool.h>

struct mu3_io_config {
    uint8_t vk_test;
    uint8_t vk_service;
    uint8_t vk_coin;

    uint8_t vk_la;
    uint8_t vk_lb;
    uint8_t vk_lc;
    uint8_t vk_lm;
    uint8_t vk_ls;

    uint8_t vk_ra;
    uint8_t vk_rb;
    uint8_t vk_rc;
    uint8_t vk_rm;
    uint8_t vk_rs;

    uint8_t vk_slider_left;
    uint8_t vk_slider_right;

    uint32_t slider_speed;

    uint8_t input_mode;
};

void mu3_io_config_load(
        struct mu3_io_config *cfg,
        const wchar_t *filename);
