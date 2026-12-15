#include <assert.h>
#include <stddef.h>

#include "board/config.h"

#include "hooklib/config.h"
#include "hooklib/dvd.h"

#include "gfxhook/config.h"

#include "platform/config.h"

#include "util/dprintf.h"

#include "chusanhook/config.h"

static unsigned int chusan_config_get_int_with_fallback(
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

void chuni_dll_config_load(
    struct chuni_dll_config *cfg,
    const wchar_t *filename)
{
    assert(cfg != NULL);
    assert(filename != NULL);

    GetPrivateProfileStringW(
        L"chuniio",
        L"path",
        L"",
        cfg->path,
        _countof(cfg->path),
        filename);
}

void slider_config_load(struct slider_config *cfg, const wchar_t *filename)
{
    assert(cfg != NULL);
    assert(filename != NULL);

    cfg->enable = GetPrivateProfileIntW(L"slider", L"enable", 1, filename);
}

void led_config_load(struct led_config *cfg, const wchar_t *filename)
{
    assert(cfg != NULL);
    assert(filename != NULL);

    cfg->enable = GetPrivateProfileIntW(L"led", L"enable", 1, filename);

    /* Support legacy/community configs that moved dipsw1-3 under [system]. */
    int dipsw2 = (int) chusan_config_get_int_with_fallback(
        L"gpio",
        L"dipsw2",
        L"system",
        L"dipsw2",
        1,
        filename);
    int dipsw3 = (int) chusan_config_get_int_with_fallback(
        L"gpio",
        L"dipsw3",
        L"system",
        L"dipsw3",
        1,
        filename);

    if (dipsw2 != dipsw3)
    {
        dprintf("Chusan: WARNING!!! dipsw2 and dipsw3 is not same,please check your gpio config!!!\n");
        exit(1);
    }
    cfg->cab_mode = dipsw2;
    if (cfg->cab_mode == 1)
    {
        dprintf("Chusan: cab mode is CVT (60hz)\n");
        cfg->com0 = GetPrivateProfileIntW(L"led", L"com0", 2, filename);
        cfg->com1 = GetPrivateProfileIntW(L"led", L"com1", 3, filename);
    }
    else if (cfg->cab_mode == 0)
    {
        dprintf("Chusan: cab mode is SP (120hz)\n");
        cfg->com0 = GetPrivateProfileIntW(L"led", L"com0", 20, filename);
        cfg->com1 = GetPrivateProfileIntW(L"led", L"com1", 21, filename);
    }
    else
    {
        dprintf("Chusan: WARNING!!! dipsw2 is not 0 or 1,please check your gpio config!!!\n");
        exit(1);
    }
    if (cfg->enable == 1)
    {
        dprintf("Chusan: LED1 COM is %d\n", cfg->com0);
        dprintf("Chusan: LED2 COM is %d\n", cfg->com1);
    }
}

static void chusan_window_config_load(
        struct chusan_window_config *cfg,
        const wchar_t *filename,
        const wchar_t *title_key,
        const wchar_t *icon_key)
{
    assert(cfg != NULL);
    assert(filename != NULL);
    assert(title_key != NULL);
    assert(icon_key != NULL);

    GetPrivateProfileStringW(
            L"window",
            title_key,
            L"",
            cfg->title,
            _countof(cfg->title),
            filename);
    GetPrivateProfileStringW(
            L"window",
            icon_key,
            L"",
            cfg->icon,
            _countof(cfg->icon),
            filename);
}

void chusan_hook_config_load(
    struct chusan_hook_config *cfg,
    const wchar_t *filename)
{
    assert(cfg != NULL);
    assert(filename != NULL);

    memset(cfg, 0, sizeof(*cfg));

    platform_config_load(&cfg->platform, filename);
    cfg->platform.vfs.is_alls = true;
    aime_config_load(&cfg->aime, filename);
    dvd_config_load(&cfg->dvd, filename);
    io4_config_load(&cfg->io4, filename);
    gfx_config_load(&cfg->gfx, filename);
    chuni_dll_config_load(&cfg->dll, filename);
    slider_config_load(&cfg->slider, filename);
    led_config_load(&cfg->led, filename);
    serial_config_load(&cfg->serial, filename);
    chusan_window_config_load(
            &cfg->chusan_window,
            filename,
            L"chusanTitle",
            L"chusanIcon");
}
