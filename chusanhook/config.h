#pragma once

#include <stddef.h>

#include "board/config.h"

#include "hooklib/custom_serial_hook.h"
#include "hooklib/dvd.h"

#include "gfxhook/config.h"

#include "platform/config.h"

#include "chusanhook/chuni-dll.h"
#include "chusanhook/slider.h"
#include "chusanhook/led15093.h"

struct chusan_window_config {
    wchar_t title[128];
    wchar_t icon[MAX_PATH];
};

struct chusan_hook_config {
    struct platform_config platform;
    struct aime_config aime;
    struct dvd_config dvd;
    struct io4_config io4;
    struct gfx_config gfx;
    struct chuni_dll_config dll;
    struct slider_config slider;
    struct led_config led;
    struct serial_config serial;
    struct chusan_window_config chusan_window;
};

void chuni_dll_config_load(
        struct chuni_dll_config *cfg,
        const wchar_t *filename);
void slider_config_load(struct slider_config *cfg, const wchar_t *filename);
void led_config_load(struct led_config *cfg, const wchar_t *filename);
void chusan_hook_config_load(
        struct chusan_hook_config *cfg,
        const wchar_t *filename);
