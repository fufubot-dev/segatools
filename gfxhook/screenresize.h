#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

struct gfx_screen_resize_config {
    bool enable;
    uint16_t toggle_key;
    float scale_x;
    float scale_y;
    int offset_x;
    int offset_y;
    bool linear_filter;
    bool keep_aspect_ratio;
};

struct gfx_screen_resize_status {
    int backbuffer_width;
    int backbuffer_height;
    int display_width;
    int display_height;
    int content_left;
    int content_top;
    int content_width;
    int content_height;
    bool auto_fit_active;
};

void gfx_screen_resize_config_load(
        struct gfx_screen_resize_config *cfg,
        const wchar_t *filename);

void gfx_screen_resize_config_set_defaults(struct gfx_screen_resize_config *cfg);

void gfx_screen_resize_handle_hotkey(void);

struct gfx_screen_resize_config *gfx_screen_resize_get_runtime_config(void);

bool gfx_screen_resize_runtime_is_available(void);

bool gfx_screen_resize_get_runtime_status(struct gfx_screen_resize_status *status);

void gfx_screen_resize_publish_runtime_status(
        const struct gfx_screen_resize_status *status,
        bool valid);

#ifdef __cplusplus
}
#endif
