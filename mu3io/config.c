#include <windows.h>

#include <assert.h>
#include <stddef.h>
#include <stdio.h>

#include "mu3io/config.h"

void mu3_io_config_load(
        struct mu3_io_config *cfg,
        const wchar_t *filename)
{
    assert(cfg != NULL);
    assert(filename != NULL);

    cfg->vk_test = GetPrivateProfileIntW(L"io4", L"test", '1', filename);
    cfg->vk_service = GetPrivateProfileIntW(L"io4", L"service", '2', filename);
    cfg->vk_coin = GetPrivateProfileIntW(L"io4", L"coin", '3', filename);

    cfg->vk_la = GetPrivateProfileIntW(L"dinput", L"LEFT_A", 'S', filename);
    cfg->vk_lb = GetPrivateProfileIntW(L"dinput", L"LEFT_B", 'D', filename);
    cfg->vk_lc = GetPrivateProfileIntW(L"dinput", L"LEFT_C", 'F', filename);
    cfg->vk_lm = GetPrivateProfileIntW(L"dinput", L"LEFT_MENU", 'Q', filename);
    cfg->vk_ls = GetPrivateProfileIntW(L"dinput", L"LEFT_SIDE", 'R', filename);
    cfg->vk_ra = GetPrivateProfileIntW(L"dinput", L"RIGHT_A", 'J', filename);
    cfg->vk_rb = GetPrivateProfileIntW(L"dinput", L"RIGHT_B", 'K', filename);
    cfg->vk_rc = GetPrivateProfileIntW(L"dinput", L"RIGHT_C", 'L', filename);
    cfg->vk_rm = GetPrivateProfileIntW(L"dinput", L"RIGHT_MENU", 'P', filename);
    cfg->vk_rs = GetPrivateProfileIntW(L"dinput", L"RIGHT_SIDE", 'U', filename);

    cfg->vk_slider_left = GetPrivateProfileIntW(L"dinput", L"SLIDER_LEFT", 'T', filename);
    cfg->vk_slider_right = GetPrivateProfileIntW(L"dinput", L"SLIDER_RIGHT", 'Y', filename);
    cfg->slider_speed = GetPrivateProfileIntW(L"dinput", L"SLIDER_SPEED", 1000, filename);
}
