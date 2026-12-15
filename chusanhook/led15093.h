#pragma once

#include <windows.h>
#include <stddef.h>

#include "hook/iobuf.h"

struct led_config {
    bool enable;
    unsigned int com0;
    unsigned int com1;
    unsigned int cab_mode;
    unsigned int reader_mode;
};

struct led15093 {
    uint8_t nth;
};

HRESULT led15093_hook_init(const struct led_config *cfg);
void led15093_get_latest_colors(uint8_t nth, uint8_t *rgb, size_t nbytes);
