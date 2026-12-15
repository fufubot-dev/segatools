#include <windows.h>

#include <windows.h>

#include <assert.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "chuniio/config.h"

static const int chuni_io_default_cells[] = {
    'L', 'L', 'L', 'L',
    'K', 'K', 'K', 'K',
    'J', 'J', 'J', 'J',
    'H', 'H', 'H', 'H',
    'G', 'G', 'G', 'G',
    'F', 'F', 'F', 'F',
    'D', 'D', 'D', 'D',
    'S', 'S', 'S', 'S',
};

static const int chuni_io_default_ir[] = {
    '4', '5', '6', '7', '8', '9'
};

static void parse_keys(const wchar_t *str, uint8_t *out, int max) {
    memset(out, 0, max);
    if (!str || !str[0])
        return;

    wchar_t buffer[256];
    wcscpy_s(buffer, _countof(buffer), str);

    wchar_t *next_token = NULL;
    wchar_t *token = wcstok_s(buffer, L"|", &next_token);
    int count = 0;

    while (token != NULL && count < max) {
        // Skip spaces
        while (*token == L' ')
            token++;
        if (*token == L'\0') {
            token = wcstok_s(NULL, L"|", &next_token);
            continue;
        }

        if (wcsncmp(token, L"0x", 2) == 0 || wcsncmp(token, L"0X", 2) == 0) {
            out[count++] = (uint8_t)wcstoul(token, NULL, 16);
        } else {
            out[count++] = (uint8_t)wcstoul(token, NULL, 10);
        }
        token = wcstok_s(NULL, L"|", &next_token);
    }
}


void chuni_io_config_load(
        struct chuni_io_config *cfg,
        const wchar_t *filename)
{
    wchar_t key[16];
    wchar_t val[256];
    int i;

    assert(cfg != NULL);
    assert(filename != NULL);

    GetPrivateProfileStringW(L"io3", L"test", L"0x31", val, _countof(val), filename);
    parse_keys(val, cfg->vk_test, 8);

    GetPrivateProfileStringW(L"io3", L"service", L"0x32", val, _countof(val), filename);
    parse_keys(val, cfg->vk_service, 8);

    GetPrivateProfileStringW(L"io3", L"coin", L"0x33", val, _countof(val), filename);
    parse_keys(val, cfg->vk_coin, 8);

    GetPrivateProfileStringW(L"io3", L"ir", L"0x20", val, _countof(val), filename);
    parse_keys(val, cfg->vk_ir_emu, 8);

    for (i = 0 ; i < 6 ; i++) {
        swprintf_s(key, _countof(key), L"ir%i", i + 1);
        cfg->vk_ir[i] = GetPrivateProfileIntW(
                L"ir",
                key,
                chuni_io_default_ir[i],
                filename);
    }

    for (i = 0 ; i < 32 ; i++) {
        swprintf_s(key, _countof(key), L"cell%i", i + 1);
        cfg->vk_cell[i] = GetPrivateProfileIntW(
                L"slider",
                key,
                chuni_io_default_cells[i],
                filename);
    }

    cfg->led_port = GetPrivateProfileIntW(L"led", L"port", 0, filename);
    cfg->led_rate = GetPrivateProfileIntW(L"led", L"rate", 1000000, filename);
    cfg->cab_led_output_pipe = GetPrivateProfileIntW(L"led", L"cabLedOutputPipe", 1, filename) != 0;
    cfg->cab_led_output_serial = GetPrivateProfileIntW(L"led", L"cabLedOutputSerial", 0, filename) != 0;
    cfg->controller_led_output_pipe = GetPrivateProfileIntW(L"led", L"controllerLedOutputPipe", 1, filename) != 0;
    cfg->controller_led_output_serial = GetPrivateProfileIntW(L"led", L"controllerLedOutputSerial", 0, filename) != 0;
    cfg->controller_led_output_openithm = GetPrivateProfileIntW(L"led", L"controllerLedOutputOpeNITHM", 0, filename) != 0;
    cfg->led_serial_baud = (int32_t) GetPrivateProfileIntW(L"led", L"serialBaud", 921600, filename);
    {
        wchar_t port_input[16];
        GetPrivateProfileStringW(L"led", L"serialPort", L"COM5", port_input, _countof(port_input), filename);
        if (wcsncmp(port_input, L"\\\\.\\", 4) == 0) {
            wcsncpy_s(cfg->led_serial_port, _countof(cfg->led_serial_port), port_input, _TRUNCATE);
        } else {
            swprintf_s(cfg->led_serial_port, _countof(cfg->led_serial_port), L"\\\\.\\%ls", port_input);
        }
    }
    cfg->brokenithm_udp = GetPrivateProfileIntW(
            L"brokenithm",
            L"udp",
            0,
            filename) != 0;
    cfg->brokenithm_udp_port = (uint16_t) GetPrivateProfileIntW(
            L"brokenithm",
            L"udpPort",
            52468,
            filename);
    cfg->brokenithm_ios = GetPrivateProfileIntW(
            L"brokenithm",
            L"ios",
            0,
            filename) != 0;
    cfg->brokenithm_web_server = GetPrivateProfileIntW(
            L"brokenithm",
            L"webServer",
            0,
            filename) != 0;
    cfg->brokenithm_web_port = (uint16_t) GetPrivateProfileIntW(
            L"brokenithm",
            L"port",
            4420,
            filename);
    cfg->brokenithm_bind_local_only = GetPrivateProfileIntW(
            L"brokenithm",
            L"bindLocalOnly",
            0,
            filename) != 0;
    cfg->foreground_only = GetPrivateProfileIntW(
            L"io4",
            L"foreground",
            0,
            filename) != 0;
    cfg->foreground_keyboard_only = GetPrivateProfileIntW(
            L"io4",
            L"foregroundKeyboardOnly",
            0,
            filename) != 0;
    GetPrivateProfileStringW(
            L"window",
            L"chusanTitle",
            L"teaGfx DirectX Release",
            cfg->foreground_window_title,
            _countof(cfg->foreground_window_title),
            filename);
}
