#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <wchar.h>

#ifdef __cplusplus
extern "C" {
#endif

struct overlay_config {
    bool enable;
    uint16_t toggle_key;
    bool capture_mouse;
    bool show_fps;
    bool show_status;
};

void overlay_config_load(struct overlay_config *cfg, const wchar_t *filename);

#ifdef __cplusplus
}
#endif
