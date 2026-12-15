#include <windows.h>

#include <assert.h>

#include "config.h"

void overlay_config_load(struct overlay_config *cfg, const wchar_t *filename)
{
    assert(cfg != NULL);
    assert(filename != NULL);

    cfg->enable = GetPrivateProfileIntW(L"overlay", L"enable", 0, filename);
    cfg->toggle_key = (uint16_t) GetPrivateProfileIntW(
            L"overlay",
            L"toggleKey",
            VK_F12,
            filename);
    cfg->capture_mouse = GetPrivateProfileIntW(
            L"overlay",
            L"captureMouse",
            0,
            filename);
    cfg->show_fps = GetPrivateProfileIntW(L"overlay", L"showFps", 1, filename);
    cfg->show_status = GetPrivateProfileIntW(
            L"overlay",
            L"showStatus",
            1,
            filename);
}
