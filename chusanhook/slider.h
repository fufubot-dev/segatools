#pragma once

#include <windows.h>

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

struct slider_config {
    bool enable;
};

HRESULT slider_hook_init(const struct slider_config *cfg);

bool slider_is_scanning(void);
const uint8_t *slider_get_latest_pressure(void);
const uint8_t *slider_get_latest_led_rgb(void);

#ifdef __cplusplus
}
#endif
