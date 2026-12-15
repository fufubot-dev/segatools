#include <windows.h>
#include <xinput.h>

#include <limits.h>
#include <stdint.h>

#include "mu3io/mu3io.h"
#include "mu3io/config.h"
#include "util/env.h"

static uint8_t mu3_opbtn;
static uint8_t mu3_left_btn;
static uint8_t mu3_right_btn;
static int16_t mu3_lever_pos;
static int16_t mu3_lever_xpos;
static struct mu3_io_config mu3_io_cfg;
static bool mu3_io_coin;

uint16_t mu3_io_get_api_version(void)
{
    return 0x0100;
}

HRESULT mu3_io_init(void)
{
    mu3_io_config_load(&mu3_io_cfg, get_config_path());
    return S_OK;
}

HRESULT mu3_io_poll(void)
{
    int lever;
    int xlever;
    XINPUT_STATE xi;
    WORD xb;

    mu3_opbtn = 0;
    mu3_left_btn = 0;
    mu3_right_btn = 0;

    if (GetAsyncKeyState(mu3_io_cfg.vk_test) & 0x8000)
    {
        mu3_opbtn |= MU3_IO_OPBTN_TEST;
    }

    if (GetAsyncKeyState(mu3_io_cfg.vk_service) & 0x8000)
    {
        mu3_opbtn |= MU3_IO_OPBTN_SERVICE;
    }

    if (GetAsyncKeyState(mu3_io_cfg.vk_coin) & 0x8000)
    {
        if (!mu3_io_coin)
        {
            mu3_io_coin = true;
            mu3_opbtn |= MU3_IO_OPBTN_COIN;
        }
    }
    else
    {
        mu3_io_coin = false;
    }

    memset(&xi, 0, sizeof(xi));
    XInputGetState(0, &xi);
    xb = xi.Gamepad.wButtons;

    if (mu3_io_cfg.input_mode == 1)
    {
        if (xb & XINPUT_GAMEPAD_DPAD_LEFT)
            mu3_left_btn |= MU3_IO_GAMEBTN_1;
        if (xb & XINPUT_GAMEPAD_DPAD_UP)
            mu3_left_btn |= MU3_IO_GAMEBTN_2;
        if (xb & XINPUT_GAMEPAD_DPAD_RIGHT)
            mu3_left_btn |= MU3_IO_GAMEBTN_3;
        if (xb & XINPUT_GAMEPAD_X)
            mu3_right_btn |= MU3_IO_GAMEBTN_1;
        if (xb & XINPUT_GAMEPAD_Y)
            mu3_right_btn |= MU3_IO_GAMEBTN_2;
        if (xb & XINPUT_GAMEPAD_B)
            mu3_right_btn |= MU3_IO_GAMEBTN_3;
        if (xb & XINPUT_GAMEPAD_BACK)
            mu3_left_btn |= MU3_IO_GAMEBTN_MENU;
        if (xb & XINPUT_GAMEPAD_START)
            mu3_right_btn |= MU3_IO_GAMEBTN_MENU;
        if (xb & XINPUT_GAMEPAD_LEFT_SHOULDER)
            mu3_left_btn |= MU3_IO_GAMEBTN_SIDE;
        if (xb & XINPUT_GAMEPAD_RIGHT_SHOULDER)
            mu3_right_btn |= MU3_IO_GAMEBTN_SIDE;
    }
    else if (mu3_io_cfg.input_mode == 2)
    {
        if (GetAsyncKeyState(mu3_io_cfg.vk_la) & 0x8000)
            mu3_left_btn |= MU3_IO_GAMEBTN_1;
        if (GetAsyncKeyState(mu3_io_cfg.vk_lb) & 0x8000)
            mu3_left_btn |= MU3_IO_GAMEBTN_2;
        if (GetAsyncKeyState(mu3_io_cfg.vk_lc) & 0x8000)
            mu3_left_btn |= MU3_IO_GAMEBTN_3;
        if (GetAsyncKeyState(mu3_io_cfg.vk_ra) & 0x8000)
            mu3_right_btn |= MU3_IO_GAMEBTN_1;
        if (GetAsyncKeyState(mu3_io_cfg.vk_rb) & 0x8000)
            mu3_right_btn |= MU3_IO_GAMEBTN_2;
        if (GetAsyncKeyState(mu3_io_cfg.vk_rc) & 0x8000)
            mu3_right_btn |= MU3_IO_GAMEBTN_3;
        if (GetAsyncKeyState(mu3_io_cfg.vk_lm) & 0x8000)
            mu3_left_btn |= MU3_IO_GAMEBTN_MENU;
        if (GetAsyncKeyState(mu3_io_cfg.vk_rm) & 0x8000)
            mu3_right_btn |= MU3_IO_GAMEBTN_MENU;
        if (GetAsyncKeyState(mu3_io_cfg.vk_ls) & 0x8000)
            mu3_left_btn |= MU3_IO_GAMEBTN_SIDE;
        if (GetAsyncKeyState(mu3_io_cfg.vk_rs) & 0x8000)
            mu3_right_btn |= MU3_IO_GAMEBTN_SIDE;
    }

    lever = mu3_lever_pos;

    if (mu3_io_cfg.input_mode == 1)
    {
        if (GetAsyncKeyState(mu3_io_cfg.vk_slider_left) < 0)
            lever -= mu3_io_cfg.slider_speed;
        if (GetAsyncKeyState(mu3_io_cfg.vk_slider_right) < 0)
            lever += mu3_io_cfg.slider_speed;
    }
    else if (mu3_io_cfg.input_mode == 2)
    {
        if (abs(xi.Gamepad.sThumbLX) > XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE)
            lever += xi.Gamepad.sThumbLX / 24;
        if (abs(xi.Gamepad.sThumbRX) > XINPUT_GAMEPAD_RIGHT_THUMB_DEADZONE)
            lever += xi.Gamepad.sThumbRX / 24;
    }

    if (lever < INT16_MIN)
        lever = INT16_MIN;
    if (lever > INT16_MAX)
        lever = INT16_MAX;

    mu3_lever_pos = lever;
    xlever = mu3_lever_pos - xi.Gamepad.bLeftTrigger * 64 + xi.Gamepad.bRightTrigger * 64;

    if (xlever < INT16_MIN)
        xlever = INT16_MIN;
    if (xlever > INT16_MAX)
        xlever = INT16_MAX;

    mu3_lever_xpos = xlever;

    return S_OK;
}

void mu3_io_get_opbtns(uint8_t *opbtn)
{
    if (opbtn != NULL)
    {
        *opbtn = mu3_opbtn;
    }
}

void mu3_io_get_gamebtns(uint8_t *left, uint8_t *right)
{
    if (left != NULL)
    {
        *left = mu3_left_btn;
    }

    if (right != NULL)
    {
        *right = mu3_right_btn;
    }
}

void mu3_io_get_lever(int16_t *pos)
{
    if (pos != NULL)
    {
        *pos = mu3_lever_xpos;
    }
}

HRESULT mu3_io_set_gpio(uint8_t *payload)
{
    return S_OK;
}
