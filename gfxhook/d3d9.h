#pragma once

#include <windows.h>

#include "gfxhook/gfx.h"

#ifdef __cplusplus
extern "C" {
#endif

void gfx_d3d9_hook_init(const struct gfx_config *cfg, HINSTANCE self);
bool gfx_d3d9_runtime_uses_ex(void);
bool gfx_d3d9_runtime_uses_flipex(void);
bool gfx_d3d9_runtime_uses_custom(void);
bool gfx_d3d9_runtime_uses_dxvk(void);
const char *gfx_d3d9_runtime_version(void);
const char *gfx_d3d9_runtime_module_name(void);

#ifdef __cplusplus
}
#endif
