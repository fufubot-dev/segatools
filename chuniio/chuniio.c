#include <windows.h>

#include <process.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "chuniio/chuniio.h"
#include "chuniio/config.h"
#include "chuniio/ledoutput.h"
#include "util/env.h"
#include "util/fg-detect.h"

static struct chuni_io_config chuni_io_cfg;
static bool chuni_io_cfg_loaded;
static bool chuni_io_fgdet_enabled;

static void chuni_io_ensure_config_loaded(void)
{
    if (!chuni_io_cfg_loaded) {
        chuni_io_config_load(&chuni_io_cfg, get_config_path());
        chuni_io_cfg_loaded = true;
    }
}

static void chuni_io_poll_foreground(void)
{
    if (chuni_io_fgdet_enabled) {
        fgdet_poll();
    }
}

static bool check_keys(const uint8_t *keys, int n) {
    for (int i = 0; i < n; i++) {
        if (keys[i] == 0)
            break;
        if (GetAsyncKeyState(keys[i]) & 0x8000)
            return true;
    }
    return false;
}

static bool chuni_io_background_keyboard_block_active(void)
{
    chuni_io_poll_foreground();

    return chuni_io_cfg.foreground_only
            && chuni_io_cfg.foreground_keyboard_only
            && !fgdet_in_foreground();
}

static bool chuni_io_check_keys(const uint8_t *keys, int n)
{
    if (chuni_io_background_keyboard_block_active()) {
        return false;
    }

    return check_keys(keys, n);
}

static unsigned int __stdcall chuni_io_slider_thread_proc(void *ctx);

static bool chuni_io_coin;
static uint16_t chuni_io_coins;
static uint8_t chuni_io_hand_pos;
static HANDLE chuni_io_slider_thread;
static bool chuni_io_slider_stop_flag;

uint16_t chuni_io_get_api_version(void)
{
    return 0x0101;
}

HRESULT chuni_io_jvs_init(void)
{
    chuni_io_ensure_config_loaded();
    chuni_io_fgdet_enabled =
            chuni_io_cfg.foreground_only
            && chuni_io_cfg.foreground_keyboard_only;

    if (chuni_io_fgdet_enabled) {
        fgdet_init(chuni_io_cfg.foreground_window_title, false);
    }

    return S_OK;
}

void chuni_io_jvs_read_coin_counter(uint16_t *out)
{
    if (out == NULL) {
        return;
    }

    if (chuni_io_check_keys(chuni_io_cfg.vk_coin, 8)) {
        if (!chuni_io_coin) {
            chuni_io_coin = true;
            chuni_io_coins++;
        }
    } else {
        chuni_io_coin = false;
    }

    *out = chuni_io_coins;
}

void chuni_io_jvs_poll(uint8_t *opbtn, uint8_t *beams)
{
    static uint32_t ir_emu_timer = 0, ir_emu_last = 0;
    uint32_t now, ir_emu_state;
    size_t i;

    if (chuni_io_check_keys(chuni_io_cfg.vk_test, 8)) {
        *opbtn |= 0x01; /* Test */
    }

    if (chuni_io_check_keys(chuni_io_cfg.vk_service, 8)) {
        *opbtn |= 0x02; /* Service */
    }

    if (chuni_io_cfg.vk_ir_emu[0]) {
        // Use space emulated AIR
        now = GetTickCount(); // millis
        if ((now ^ ir_emu_timer) & 0x80000000) {
            ir_emu_timer = 0;
        }
        ir_emu_state = chuni_io_check_keys(chuni_io_cfg.vk_ir_emu, 8);
        if (ir_emu_state != ir_emu_last || now >= ir_emu_timer) {
            ir_emu_last = ir_emu_state;
            if (ir_emu_state) {
                if (chuni_io_hand_pos < 6) {
                    chuni_io_hand_pos++;
                    ir_emu_timer = now + 10;
                }
            } else {
                if (chuni_io_hand_pos > 0) {
                    chuni_io_hand_pos--;
                    ir_emu_timer = now + 10;
                }
            }
        }

        for (i = 0 ; i < 6 ; i++) {
            if (chuni_io_hand_pos > i) {
                *beams |= (1 << i);
            }
        }
    } else {
        // Use per-ray key-mapped AIR
        for (i = 0 ; i < 6 ; i++) {
            if (GetAsyncKeyState(chuni_io_cfg.vk_ir[i]) & 0x8000) {
                *beams |= (1 << i);
            }
        }
    }
}

HRESULT chuni_io_slider_init(void)
{
    chuni_io_ensure_config_loaded();
    return led_output_init(&chuni_io_cfg);
}

void chuni_io_slider_start(chuni_io_slider_callback_t callback)
{
    if (chuni_io_slider_thread != NULL) {
        return;
    }

    chuni_io_slider_thread = (HANDLE) _beginthreadex(
            NULL,
            0,
            chuni_io_slider_thread_proc,
            callback,
            0,
            NULL);
}

void chuni_io_slider_stop(void)
{
    if (chuni_io_slider_thread == NULL) {
        return;
    }

    chuni_io_slider_stop_flag = true;

    WaitForSingleObject(chuni_io_slider_thread, INFINITE);
    CloseHandle(chuni_io_slider_thread);
    chuni_io_slider_thread = NULL;
    chuni_io_slider_stop_flag = false;
}

void chuni_io_slider_set_leds(const uint8_t *rgb)
{
    led_output_update(2, rgb);
}

HRESULT chuni_io_led_init(uint8_t nth)
{
    (void) nth;
    chuni_io_ensure_config_loaded();
    return led_output_init(&chuni_io_cfg);
}

void chuni_io_led_set_colors(uint8_t nth, const uint8_t *rgb)
{
    led_output_update(nth, rgb);
}

static unsigned int __stdcall chuni_io_slider_thread_proc(void *ctx)
{
    chuni_io_slider_callback_t callback;
    uint8_t pressure[32];
    size_t i;

    callback = ctx;

    while (!chuni_io_slider_stop_flag) {
        if (chuni_io_background_keyboard_block_active()) {
            memset(pressure, 0, sizeof(pressure));
            callback(pressure);
            Sleep(1);
            continue;
        }

        for (i = 0 ; i < _countof(pressure) ; i++) {
            if (GetAsyncKeyState(chuni_io_cfg.vk_cell[i]) & 0x8000) {
                pressure[i] = 128;
            } else {
                pressure[i] = 0;
            }
        }

        callback(pressure);

        Sleep(1);
    }

    return 0;
}
