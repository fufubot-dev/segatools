#pragma once

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

struct overlay_panel {
    const char *title;
    void (*draw)(void *ctx);
    void *ctx;
    float default_width;
    float default_height;
    bool resizable;
};

/*
 * 注册panel
 * 成功返回 0，失败返回负值。
 */
int overlay_panel_register(const struct overlay_panel *panel);

bool overlay_panel_is_active(void);
void overlay_log_message(const char *tag, const char *msg);

#ifdef __cplusplus
}
#endif
