#pragma once

#include <windows.h>

#include <stdbool.h>

#include "board/aime-dll.h"

struct aime_config {
    struct aime_dll_config dll;
    uint8_t enable;
    bool disable_lookup;
    bool fw_version_set;
    uint8_t fw_version;
    bool hw_version_set;
    char hw_version[10];
};

HRESULT sg_reader_hook_init(
        const struct aime_config *cfg,
        unsigned int port_no,
        HINSTANCE self);
void sg_reader_get_latest_led_color(uint8_t *rgb, size_t nbytes);
