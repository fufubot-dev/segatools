#include <windows.h>

#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <wchar.h>

#include "util/dprintf.h"
#include "util/fg-detect.h"

static HWND fgdet_window_handle;
static const wchar_t *fgdet_window_title;
static bool fgdet_foreground_state = true;
static bool fgdet_partial_match;
static wchar_t fgdet_scanned_title[256];

struct fgdet_shared_state {
    LONG initialized;
    LONG in_foreground;
};

static HANDLE fgdet_shared_mapping;
static struct fgdet_shared_state *fgdet_shared;

static void fgdet_shared_init(void)
{
    char mapping_name[64];

    if (fgdet_shared != NULL) {
        return;
    }

    snprintf(
            mapping_name,
            sizeof(mapping_name),
            "Local\\segatools_fgdet_%lu",
            GetCurrentProcessId());

    fgdet_shared_mapping = CreateFileMappingA(
            INVALID_HANDLE_VALUE,
            NULL,
            PAGE_READWRITE,
            0,
            sizeof(*fgdet_shared),
            mapping_name);

    if (fgdet_shared_mapping == NULL) {
        return;
    }

    fgdet_shared = (struct fgdet_shared_state *) MapViewOfFile(
            fgdet_shared_mapping,
            FILE_MAP_ALL_ACCESS,
            0,
            0,
            sizeof(*fgdet_shared));
}

static void fgdet_publish_state(bool in_foreground)
{
    LONG next_state;
    LONG prev_state;

    fgdet_shared_init();

    if (fgdet_shared == NULL) {
        if (fgdet_foreground_state != in_foreground) {
            dprintf("FG-Detect: %s focus\n", in_foreground ? "Got" : "Lost");
        }

        return;
    }

    next_state = in_foreground ? 1 : 0;

    if (InterlockedCompareExchange(&fgdet_shared->initialized, 1, 0) == 0) {
        InterlockedExchange(&fgdet_shared->in_foreground, next_state);
        return;
    }

    prev_state = InterlockedCompareExchange(
            &fgdet_shared->in_foreground,
            next_state,
            next_state ? 0 : 1);

    if (prev_state != next_state) {
        dprintf("FG-Detect: %s focus\n", in_foreground ? "Got" : "Lost");
    }
}

static HWND fgdet_get_window(void)
{
    HWND hwnd;

    if (fgdet_window_handle != NULL) {
        return fgdet_window_handle;
    }

    hwnd = GetForegroundWindow();

    if (GetWindowTextW(hwnd, fgdet_scanned_title, _countof(fgdet_scanned_title)) == 0) {
        return NULL;
    }

    if (fgdet_partial_match) {
        if (wcsstr(fgdet_scanned_title, fgdet_window_title) == NULL) {
            return NULL;
        }
    } else {
        if (wcscmp(fgdet_scanned_title, fgdet_window_title) != 0) {
            return NULL;
        }
    }

    fgdet_window_handle = hwnd;

    return fgdet_window_handle;
}

void fgdet_init(const wchar_t *wnd_title, bool wnd_partial_match)
{
    assert(wnd_title != NULL);

    fgdet_window_handle = NULL;
    fgdet_window_title = wnd_title;
    fgdet_partial_match = wnd_partial_match;
    fgdet_foreground_state = true;
}

bool fgdet_in_foreground(void)
{
    return fgdet_foreground_state;
}

void fgdet_poll(void)
{
    bool in_foreground;

    if (fgdet_window_title == NULL) {
        return;
    }

    in_foreground = GetForegroundWindow() == fgdet_get_window();

    if (in_foreground == fgdet_foreground_state) {
        return;
    }

    fgdet_publish_state(in_foreground);
    fgdet_foreground_state = in_foreground;
}
