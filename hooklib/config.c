#include <windows.h>

#include <assert.h>
#include <stdbool.h>
#include <stddef.h>

#include "hooklib/config.h"
#include "hooklib/dvd.h"
#include "hooklib/touch.h"

void serial_config_load(struct serial_config *cfg, const wchar_t *filename)
{
    wchar_t passthrough[256];
    size_t i;

    assert(cfg != NULL);
    assert(filename != NULL);

    cfg->enable = GetPrivateProfileIntW(L"serial", L"enable", 1, filename);
    GetPrivateProfileStringW(
        L"serial",
        L"passthrough",
        L"",
        passthrough,
        _countof(passthrough),
        filename);

    for (i = 0; i < 255; i++) {
        cfg->passthrough[i] = (char) passthrough[i];
    }
}

void dvd_config_load(struct dvd_config *cfg, const wchar_t *filename)
{
    assert(cfg != NULL);
    assert(filename != NULL);

    cfg->enable = GetPrivateProfileIntW(L"dvd", L"enable", 1, filename);
}

void touch_config_load(struct touch_config *cfg, const wchar_t *filename)
{
    assert(cfg != NULL);
    assert(filename != NULL);

    cfg->enable = GetPrivateProfileIntW(L"touch", L"enable", 1, filename);
}