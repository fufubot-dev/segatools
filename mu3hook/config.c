#include <assert.h>
#include <stddef.h>

#include "board/config.h"

#include "gfxhook/config.h"

#include "hooklib/config.h"
#include "hooklib/dvd.h"

#include "mu3hook/config.h"

#include "platform/config.h"

void mu3_dll_config_load(
        struct mu3_dll_config *cfg,
        const wchar_t *filename)
{
    assert(cfg != NULL);
    assert(filename != NULL);

    GetPrivateProfileStringW(
            L"mu3io",
            L"path",
            L"",
            cfg->path,
            _countof(cfg->path),
            filename);
}

void mu3_hook_config_load(
        struct mu3_hook_config *cfg,
        const wchar_t *filename)
{
    assert(cfg != NULL);
    assert(filename != NULL);

    platform_config_load(&cfg->platform, filename);
    cfg->platform.vfs.is_alls = true;
    aime_config_load(&cfg->aime, filename);
    dvd_config_load(&cfg->dvd, filename);
    gfx_config_load(&cfg->gfx, filename);
    io4_config_load(&cfg->io4, filename);
    mu3_dll_config_load(&cfg->dll, filename);
    serial_config_load(&cfg->serial, filename);
    unity_config_load(&cfg->unity, filename);
}
