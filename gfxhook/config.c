#include <windows.h>

#include <assert.h>
#include <stddef.h>

#include "gfxhook/config.h"

static unsigned int gfx_config_get_int_with_fallback(
        const wchar_t *primary_section,
        const wchar_t *primary_key,
        const wchar_t *fallback_section,
        const wchar_t *fallback_key,
        unsigned int default_value,
        const wchar_t *filename)
{
    wchar_t value[32];

    assert(primary_section != NULL);
    assert(primary_key != NULL);
    assert(fallback_section != NULL);
    assert(fallback_key != NULL);
    assert(filename != NULL);

    GetPrivateProfileStringW(
            primary_section,
            primary_key,
            L"",
            value,
            _countof(value),
            filename);

    if (value[0] != L'\0') {
        return GetPrivateProfileIntW(
                primary_section,
                primary_key,
                default_value,
                filename);
    }

    return GetPrivateProfileIntW(
            fallback_section,
            fallback_key,
            default_value,
            filename);
}

static void gfx_config_get_string_with_fallback(
        const wchar_t *primary_section,
        const wchar_t *primary_key,
        const wchar_t *fallback_section,
        const wchar_t *fallback_key,
        const wchar_t *default_value,
        wchar_t *buffer,
        size_t buffer_count,
        const wchar_t *filename)
{
    wchar_t value[MAX_PATH];

    assert(primary_section != NULL);
    assert(primary_key != NULL);
    assert(fallback_section != NULL);
    assert(fallback_key != NULL);
    assert(default_value != NULL);
    assert(buffer != NULL);
    assert(buffer_count > 0);
    assert(filename != NULL);

    GetPrivateProfileStringW(
            primary_section,
            primary_key,
            L"",
            value,
            _countof(value),
            filename);

    if (value[0] != L'\0') {
        GetPrivateProfileStringW(
                primary_section,
                primary_key,
                default_value,
                buffer,
                (DWORD) buffer_count,
                filename);
        return;
    }

    GetPrivateProfileStringW(
            fallback_section,
            fallback_key,
            default_value,
            buffer,
            (DWORD) buffer_count,
            filename);
}

void gfx_config_load(struct gfx_config *cfg, const wchar_t *filename)
{
    assert(cfg != NULL);
    assert(filename != NULL);

    cfg->enable = GetPrivateProfileIntW(L"gfx", L"enable", 1, filename);
    cfg->windowed = GetPrivateProfileIntW(L"gfx", L"windowed", 0, filename);
    cfg->framed = GetPrivateProfileIntW(L"gfx", L"framed", 1, filename);
    cfg->resizable = GetPrivateProfileIntW(L"gfx", L"resizable", 0, filename);
    cfg->force_d3d9ex = GetPrivateProfileIntW(L"gfx", L"force_d3d9ex", 0, filename);
    cfg->force_d3d9ex_flipex = GetPrivateProfileIntW(
            L"gfx",
            L"force_d3d9ex_flipex",
            0,
            filename);
    cfg->custom_d3d9 = gfx_config_get_int_with_fallback(
            L"gfx",
            L"custom_d3d9",
            L"gfx",
            L"dxvk",
            0,
            filename);
    cfg->borderless_windowed = GetPrivateProfileIntW(
            L"gfx",
            L"borderless_windowed",
            0,
            filename);
    gfx_config_get_string_with_fallback(
            L"gfx",
            L"custom_d3d9_path",
            L"gfx",
            L"dxvk_d3d9",
            L"d3d9_dxvk.dll",
            cfg->custom_d3d9_path,
            _countof(cfg->custom_d3d9_path),
            filename);

    if (cfg->borderless_windowed) {
        cfg->windowed = true;
        cfg->framed = false;
    }

    cfg->monitor = GetPrivateProfileIntW(L"gfx", L"monitor", 0, filename);
    cfg->overlay_compat = gfx_config_get_int_with_fallback(
            L"overlay",
            L"compat",
            L"gfx",
            L"overlay_compat",
            1,
            filename);

    gfx_screen_resize_config_load(&cfg->screenresize, filename);
}
