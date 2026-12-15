#include <windows.h>

#include <process.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#include "chusanhook/window-customize.h"

#include "util/dprintf.h"

struct chusan_window_customize_state {
    DWORD process_id;
    wchar_t title[128];
    wchar_t icon[MAX_PATH];
    HICON icon_handle;
    bool icon_load_attempted;
};

static BOOL CALLBACK chusan_window_customize_enum(HWND hwnd, LPARAM param)
{
    struct chusan_window_customize_state *state;
    DWORD window_process_id;

    state = (struct chusan_window_customize_state *) param;
    window_process_id = 0;
    GetWindowThreadProcessId(hwnd, &window_process_id);

    if (window_process_id != state->process_id ||
            GetWindow(hwnd, GW_OWNER) != NULL ||
            !IsWindowVisible(hwnd)) {
        return TRUE;
    }

    if (state->title[0] != L'\0') {
        SetWindowTextW(hwnd, state->title);
    }

    if (state->icon[0] != L'\0') {
        if (!state->icon_load_attempted) {
            state->icon_load_attempted = true;
            state->icon_handle = (HICON) LoadImageW(
                    NULL,
                    state->icon,
                    IMAGE_ICON,
                    0,
                    0,
                    LR_LOADFROMFILE | LR_DEFAULTSIZE);

            if (state->icon_handle == NULL) {
                dprintf(
                        "Window customize: failed to load icon %S: %lu\n",
                        state->icon,
                        GetLastError());
            }
        }

        if (state->icon_handle != NULL) {
            SendMessageW(hwnd, WM_SETICON, ICON_BIG, (LPARAM) state->icon_handle);
            SendMessageW(hwnd, WM_SETICON, ICON_SMALL, (LPARAM) state->icon_handle);
        }
    }

    return FALSE;
}

static unsigned int __stdcall chusan_window_customize_thread(void *ctx)
{
    struct chusan_window_customize_state *state;
    DWORD started;

    state = (struct chusan_window_customize_state *) ctx;
    started = GetTickCount();

    while (GetTickCount() - started < 10000) {
        EnumWindows(chusan_window_customize_enum, (LPARAM) state);
        Sleep(250);
    }

    free(state);
    return 0;
}

void chusan_window_customize_init(const struct chusan_window_config *cfg)
{
    struct chusan_window_customize_state *state;
    uintptr_t thread;

    if (cfg == NULL || (cfg->title[0] == L'\0' && cfg->icon[0] == L'\0')) {
        return;
    }

    state = malloc(sizeof(*state));

    if (state == NULL) {
        return;
    }

    memset(state, 0, sizeof(*state));
    state->process_id = GetCurrentProcessId();
    wcsncpy(state->title, cfg->title, _countof(state->title) - 1);
    wcsncpy(state->icon, cfg->icon, _countof(state->icon) - 1);

    thread = _beginthreadex(
            NULL,
            0,
            chusan_window_customize_thread,
            state,
            0,
            NULL);

    if (thread != 0) {
        CloseHandle((HANDLE) thread);
    } else {
        free(state);
    }
}
