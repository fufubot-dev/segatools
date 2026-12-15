#include <windows.h>

#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "board/aime-dll.h"
#include "board/config.h"
#include "board/sg-reader.h"

static void aime_dll_config_load(struct aime_dll_config *cfg, const wchar_t *filename)
{
    assert(cfg != NULL);
    assert(filename != NULL);

    GetPrivateProfileStringW(
            L"aimeio",
            L"path",
            L"",
            cfg->path,
            _countof(cfg->path),
            filename);
}

void aime_config_load(struct aime_config *cfg, const wchar_t *filename)
{
    wchar_t fw_version[16];
    wchar_t hw_version[10];

    assert(cfg != NULL);
    assert(filename != NULL);

    memset(cfg, 0, sizeof(*cfg));
    aime_dll_config_load(&cfg->dll, filename);
    cfg->enable = GetPrivateProfileIntW(L"aime", L"enable", 2, filename);
    cfg->disable_lookup = GetPrivateProfileIntW(L"aime", L"disablelookup", 0, filename);
    GetPrivateProfileStringW(
            L"aime",
            L"fwVersion",
            L"",
            fw_version,
            _countof(fw_version),
            filename);
    if (fw_version[0] != L'\0') {
        wchar_t *end;
        unsigned long value;

        value = wcstoul(fw_version, &end, 0);

        if (end != fw_version && *end == L'\0' && value <= UINT8_MAX) {
            cfg->fw_version = (uint8_t) value;
            cfg->fw_version_set = true;
        }
    }
    GetPrivateProfileStringW(
            L"aime",
            L"hwVersion",
            L"",
            hw_version,
            _countof(hw_version),
            filename);
    WideCharToMultiByte(
            CP_ACP,
            0,
            hw_version,
            -1,
            cfg->hw_version,
            _countof(cfg->hw_version),
            NULL,
            NULL);
    cfg->hw_version[_countof(cfg->hw_version) - 1] = '\0';
    cfg->hw_version_set = cfg->hw_version[0] != '\0';

}

void io4_config_load(struct io4_config *cfg, const wchar_t *filename)
{
    assert(cfg != NULL);
    assert(filename != NULL);

    cfg->enable = GetPrivateProfileIntW(L"io4", L"enable", 1, filename);
    cfg->foreground_only = GetPrivateProfileIntW(L"io4", L"foreground", 0, filename);
    cfg->foreground_keyboard_only = GetPrivateProfileIntW(
            L"io4",
            L"foregroundKeyboardOnly",
            0,
            filename);
    cfg->passthrough = GetPrivateProfileIntW(
            L"io4",
            L"passthrough",
            0,
            filename);
}
