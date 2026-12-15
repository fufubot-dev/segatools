#include <windows.h>

#include <assert.h>
#include <stdlib.h>
#include <string.h>

#include "gfxhook/gfx.h"

#include "overlay/overlay.h"

#include "hook/table.h"

#include "util/dprintf.h"

typedef BOOL (WINAPI *ShowWindow_t)(HWND hWnd, int nCmdShow);
typedef HWND (WINAPI *CreateWindowExA_t)(
        DWORD dwExStyle,
        LPCSTR lpClassName,
        LPCSTR lpWindowName,
        DWORD dwStyle,
        int X,
        int Y,
        int nWidth,
        int nHeight,
        HWND hWndParent,
        HMENU hMenu,
        HINSTANCE hInstance,
        LPVOID lpParam);

static BOOL WINAPI hook_ShowWindow(HWND hWnd, int nCmdShow);
static HWND WINAPI hook_CreateWindowExA(
        DWORD dwExStyle,
        LPCSTR lpClassName,
        LPCSTR lpWindowName,
        DWORD dwStyle,
        int X,
        int Y,
        int nWidth,
        int nHeight,
        HWND hWndParent,
        HMENU hMenu,
        HINSTANCE hInstance,
        LPVOID lpParam);

struct gfx_config gfx_config;
static ShowWindow_t next_ShowWindow;
static CreateWindowExA_t next_CreateWindowExA;

static const struct hook_symbol gfx_hooks[] = {
    {
        .name = "ShowWindow",
        .patch = hook_ShowWindow,
        .link = (void **) &next_ShowWindow,
    }, {
        .name = "CreateWindowExA",
        .patch = hook_CreateWindowExA,
        .link = (void **) &next_CreateWindowExA,
    },
};

void gfx_hook_init(const struct gfx_config *cfg)
{
    assert(cfg != NULL);

    if (!cfg->enable) {
        return;
    }

    overlay_hook_init();
    memcpy(&gfx_config, cfg, sizeof(*cfg));
    hook_table_apply(NULL, "user32.dll", gfx_hooks, _countof(gfx_hooks));
}

static BOOL WINAPI hook_ShowWindow(HWND hWnd, int nCmdShow)
{
    dprintf("Gfx: ShowWindow hook hit\n");

    if ((!gfx_config.framed || gfx_config.borderless_windowed)
            && nCmdShow == SW_RESTORE) {
        nCmdShow = SW_SHOW;
    }

    return next_ShowWindow(hWnd, nCmdShow);
}

static HWND WINAPI hook_CreateWindowExA(
        DWORD dwExStyle,
        LPCSTR lpClassName,
        LPCSTR lpWindowName,
        DWORD dwStyle,
        int X,
        int Y,
        int nWidth,
        int nHeight,
        HWND hWndParent,
        HMENU hMenu,
        HINSTANCE hInstance,
        LPVOID lpParam)
{
    RECT rect;
    HWND hwnd;

    dprintf("Gfx: CreateWindowExA hook hit\n");

    if (gfx_config.windowed || gfx_config.borderless_windowed) {
        // borderless_windowed 会忽略 framed 和 resizable
        if (gfx_config.borderless_windowed) {
            dwStyle = WS_POPUP;
        } else if (gfx_config.framed) {
            dwStyle |= WS_BORDER | WS_CAPTION | WS_MINIMIZEBOX | WS_SYSMENU;

            if (gfx_config.resizable) {
                dwStyle |= WS_THICKFRAME | WS_MAXIMIZEBOX;
            } else {
                dwStyle &= ~(WS_THICKFRAME | WS_MAXIMIZEBOX);
            }
        } else {
            dwStyle = WS_POPUP;
        }

        rect.left = ((X == CW_USEDEFAULT) ? 0 : X);
        rect.top = ((Y == CW_USEDEFAULT) ? 0 : Y);
        rect.right = rect.left + nWidth;
        rect.bottom = rect.top + nHeight;

        AdjustWindowRect(&rect, dwStyle, !!hMenu);

        X = ((X == CW_USEDEFAULT) ? X : rect.left);
        Y = ((Y == CW_USEDEFAULT) ? Y : rect.top);
        nWidth = rect.right - rect.left;
        nHeight = rect.bottom - rect.top;
    }

    hwnd = next_CreateWindowExA(
            dwExStyle,
            lpClassName,
            lpWindowName,
            dwStyle,
            X,
            Y,
            nWidth,
            nHeight,
            hWndParent,
            hMenu,
            hInstance,
            lpParam);

    if (hwnd != NULL) {
        overlay_set_main_window(hwnd);
    }

    return hwnd;
}
