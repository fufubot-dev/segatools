#include "overlay.h"

#include <windows.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "gfxhook/d3d9.h"
#include "gfxhook/screenresize.h"
#include "imgui.h"
#include "backends/imgui_impl_dx9.h"

#include "config.h"
#include "inject_log.h"
#include "util/env.h"

#ifndef _countof
#define _countof(x) (sizeof(x) / sizeof((x)[0]))
#endif

#define OVERLAY_SETTINGS_FILE_NAME L"overlay_settings.ini"
#define OVERLAY_SETTINGS_SECTION_NAME_LEN 24
#define OVERLAY_SETTINGS_PANEL_SECTION_PREFIX L"panel."
#define OVERLAY_SETTINGS_FLUSH_INTERVAL_MS 1000

static void *overlay_imgui_alloc(size_t size, void *user_data)
{
    (void) user_data;

    return malloc(size);
}

static void overlay_imgui_free(void *ptr, void *user_data)
{
    (void) user_data;

    free(ptr);
}

static int overlay_register_panel_internal(const struct overlay_panel *panel);
static void overlay_resolve_settings_path(wchar_t *out, size_t out_count);
static void overlay_load_settings(void);
static void overlay_save_settings(void);
static void overlay_mark_settings_dirty(void);
static void overlay_maybe_save_settings(void);
static void overlay_write_int(
        const wchar_t *section,
        const wchar_t *name,
        int value);
static int overlay_read_int(
        const wchar_t *section,
        const wchar_t *name,
        int default_value);
static void overlay_update_panel_layout(
        size_t index,
        bool force,
        int x,
        int y,
        int width,
        int height);
static void overlay_update_window_layout(
        int *x,
        int *y,
        int *w,
        int *h,
        const ImVec2 &pos,
        const ImVec2 &size,
        bool *dirty);

struct overlay_log_entry {
    char text[512];
};

struct overlay_state {
    struct overlay_config config;
    struct overlay_panel panels[16];
    struct overlay_log_entry logs[512];
    HWND hwnd;
    WNDPROC wndproc;
    IDirect3DDevice9 *d3d9_device;
    LARGE_INTEGER qpc_freq;
    LARGE_INTEGER qpc_prev;
    enum overlay_backend_type backend;
    wchar_t settings_path[MAX_PATH];
    uint32_t settings_last_saved;
    bool settings_loaded;
    bool settings_dirty;
    int main_window_x;
    int main_window_y;
    int main_window_w;
    int main_window_h;
    int log_window_x;
    int log_window_y;
    int log_window_w;
    int log_window_h;
    int panel_window_x[16];
    int panel_window_y[16];
    int panel_window_w[16];
    int panel_window_h[16];
    size_t panel_count;
    size_t log_pos;
    size_t log_count;
    float fps;
    float fps_accum;
    uint32_t fps_frames;
    bool configured;
    bool imgui_ready;
    bool wndproc_hooked;
    bool visible;
    bool main_window_visible;
    bool log_visible;
    bool panel_visible[16];
    char status_text[256];
};

static struct overlay_state overlay;
static void overlay_append_log(const char *tag, const char *msg);
static const char *overlay_get_clipboard_text(void *user_data);
static void overlay_set_clipboard_text(void *user_data, const char *text);
static ImGuiKey overlay_vk_to_imgui_key(WPARAM wparam);
static void overlay_handle_imgui_message(UINT msg, WPARAM wparam, LPARAM lparam);

static char overlay_clipboard_text[4096];

static void overlay_load_settings(void)
{
    overlay_resolve_settings_path(overlay.settings_path, _countof(overlay.settings_path));

    if (overlay.settings_path[0] == L'\0') {
        overlay.settings_loaded = true;
        overlay.main_window_x = 24;
        overlay.main_window_y = 24;
        overlay.main_window_w = 460;
        overlay.main_window_h = 320;
        overlay.log_window_x = 24;
        overlay.log_window_y = 360;
        overlay.log_window_w = 720;
        overlay.log_window_h = 260;
        overlay.log_visible = true;
        return;
    }

    overlay.main_window_visible =
            overlay_read_int(L"main", L"visible", overlay.main_window_visible ? 1 : 0) != 0;
    overlay.main_window_x = overlay_read_int(L"main", L"x", 24);
    overlay.main_window_y = overlay_read_int(L"main", L"y", 24);
    overlay.main_window_w = overlay_read_int(L"main", L"w", 460);
    overlay.main_window_h = overlay_read_int(L"main", L"h", 320);

    overlay.log_visible = overlay_read_int(L"logs", L"visible", 1) != 0;
    overlay.log_window_x = overlay_read_int(L"logs", L"x", 24);
    overlay.log_window_y = overlay_read_int(L"logs", L"y", 360);
    overlay.log_window_w = overlay_read_int(L"logs", L"w", 720);
    overlay.log_window_h = overlay_read_int(L"logs", L"h", 260);

    for (size_t i = 0; i < _countof(overlay.panels); i++) {
        wchar_t section[OVERLAY_SETTINGS_SECTION_NAME_LEN];
        const char *title = overlay.panels[i].title;
        int default_open;
        int x;
        int y;
        int w;
        int h;

        if (i >= overlay.panel_count || title == NULL) {
            overlay.panel_visible[i] = false;
            continue;
        }

        swprintf_s(
                section,
                _countof(section),
                L"%ls%zu",
                OVERLAY_SETTINGS_PANEL_SECTION_PREFIX,
                i);
        default_open = 1;
        overlay.panel_visible[i] = overlay_read_int(section, L"visible", default_open) != 0;
        x = overlay_read_int(section, L"x", (int) (520 + (int) (i % 2) * 380));
        y = overlay_read_int(section, L"y", (int) (24 + (int) (i / 2) * 220));
        w = overlay_read_int(section, L"w", (int) (overlay.panels[i].default_width > 0.0f
                        ? overlay.panels[i].default_width
                        : 360.0f));
        h = overlay_read_int(section, L"h", (int) (overlay.panels[i].default_height > 0.0f
                        ? overlay.panels[i].default_height
                        : 220.0f));

        overlay_update_panel_layout(i, true, x, y, w, h);
    }

    overlay.settings_loaded = true;
    overlay.settings_dirty = false;
    overlay.settings_last_saved = GetTickCount();
}

static void overlay_save_settings(void)
{
    if (overlay.settings_path[0] == L'\0') {
        return;
    }

    overlay_write_int(
            L"main",
            L"visible",
            overlay.main_window_visible ? 1 : 0);
    overlay_write_int(L"main", L"x", overlay.main_window_x);
    overlay_write_int(L"main", L"y", overlay.main_window_y);
    overlay_write_int(L"main", L"w", overlay.main_window_w);
    overlay_write_int(L"main", L"h", overlay.main_window_h);

    overlay_write_int(L"logs", L"visible", overlay.log_visible ? 1 : 0);
    overlay_write_int(L"logs", L"x", overlay.log_window_x);
    overlay_write_int(L"logs", L"y", overlay.log_window_y);
    overlay_write_int(L"logs", L"w", overlay.log_window_w);
    overlay_write_int(L"logs", L"h", overlay.log_window_h);

    for (size_t i = 0; i < overlay.panel_count; i++) {
        wchar_t section[OVERLAY_SETTINGS_SECTION_NAME_LEN];
        const char *title;

        title = overlay.panels[i].title;

        swprintf_s(
                section,
                _countof(section),
                L"%ls%zu",
                OVERLAY_SETTINGS_PANEL_SECTION_PREFIX,
                i);

        if (title != NULL) {
            overlay_write_int(section, L"visible", overlay.panel_visible[i] ? 1 : 0);
            overlay_write_int(section, L"x", overlay.panel_window_x[i]);
            overlay_write_int(section, L"y", overlay.panel_window_y[i]);
            overlay_write_int(section, L"w", overlay.panel_window_w[i]);
            overlay_write_int(section, L"h", overlay.panel_window_h[i]);
        } else {
            WritePrivateProfileSectionW(section, NULL, overlay.settings_path);
        }
    }

    overlay.settings_dirty = false;
    overlay.settings_last_saved = GetTickCount();
}

static void overlay_maybe_save_settings(void)
{
    uint32_t now;

    if (!overlay.settings_dirty || overlay.settings_path[0] == L'\0') {
        return;
    }

    now = GetTickCount();

    if (now - overlay.settings_last_saved < OVERLAY_SETTINGS_FLUSH_INTERVAL_MS) {
        return;
    }

    overlay_save_settings();
}

static void overlay_resolve_settings_path(wchar_t *out, size_t out_count)
{
    const wchar_t *config_path;
    wchar_t dir[MAX_PATH];
    wchar_t *slash;

    if (out == NULL || out_count == 0) {
        return;
    }

    out[0] = L'\0';
    config_path = get_config_path();

    if (config_path == NULL || config_path[0] == L'\0') {
        return;
    }

    wcscpy_s(dir, _countof(dir), config_path);
    slash = wcsrchr(dir, L'\\');

    if (slash == NULL) {
        slash = wcsrchr(dir, L'/');
    }

    if (slash != NULL) {
        *(slash + 1) = L'\0';
    } else {
        wcscpy_s(dir, _countof(dir), L".\\");
    }

    wcscat_s(dir, _countof(dir), OVERLAY_SETTINGS_FILE_NAME);

    wcscpy_s(out, out_count, dir);
}

static int overlay_read_int(
        const wchar_t *section,
        const wchar_t *name,
        int default_value)
{
    if (section == NULL || name == NULL || overlay.settings_path[0] == L'\0') {
        return default_value;
    }

    return (int) GetPrivateProfileIntW(
            section,
            name,
            default_value,
            overlay.settings_path);
}

static void overlay_write_int(
        const wchar_t *section,
        const wchar_t *name,
        int value)
{
    wchar_t text[32];

    if (section == NULL || name == NULL || overlay.settings_path[0] == L'\0') {
        return;
    }

    swprintf_s(text, _countof(text), L"%d", value);
    WritePrivateProfileStringW(section, name, text, overlay.settings_path);
}

static void overlay_mark_settings_dirty(void)
{
    overlay.settings_dirty = true;
}

static void overlay_update_window_layout(
        int *x,
        int *y,
        int *w,
        int *h,
        const ImVec2 &pos,
        const ImVec2 &size,
        bool *dirty)
{
    int new_x;
    int new_y;
    int new_w;
    int new_h;

    if (x == NULL || y == NULL || w == NULL || h == NULL) {
        return;
    }

    new_x = (int) pos.x;
    new_y = (int) pos.y;
    new_w = (int) size.x;
    new_h = (int) size.y;

    if (*x != new_x || *y != new_y || *w != new_w || *h != new_h) {
        *x = new_x;
        *y = new_y;
        *w = new_w;
        *h = new_h;

        if (dirty != NULL) {
            *dirty = true;
        }
    }
}

static void overlay_update_panel_layout(
        size_t index,
        bool force,
        int x,
        int y,
        int w,
        int h)
{
    if (index >= _countof(overlay.panel_window_x)) {
        return;
    }

    if (force || overlay.panel_window_x[index] != x) {
        overlay.panel_window_x[index] = x;
    }

    if (force || overlay.panel_window_y[index] != y) {
        overlay.panel_window_y[index] = y;
    }

    if (force || overlay.panel_window_w[index] != w) {
        overlay.panel_window_w[index] = w;
    }

    if (force || overlay.panel_window_h[index] != h) {
        overlay.panel_window_h[index] = h;
    }
}

static const char *overlay_get_clipboard_text(void *user_data)
{
    HANDLE data;
    wchar_t *wide;
    int needed;

    (void) user_data;

    overlay_clipboard_text[0] = '\0';

    if (!OpenClipboard(NULL)) {
        return overlay_clipboard_text;
    }

    data = GetClipboardData(CF_UNICODETEXT);
    if (data == NULL) {
        CloseClipboard();
        return overlay_clipboard_text;
    }

    wide = (wchar_t *) GlobalLock(data);
    if (wide == NULL) {
        CloseClipboard();
        return overlay_clipboard_text;
    }

    needed = WideCharToMultiByte(
            CP_UTF8,
            0,
            wide,
            -1,
            overlay_clipboard_text,
            (int) sizeof(overlay_clipboard_text),
            NULL,
            NULL);

    if (needed <= 0) {
        overlay_clipboard_text[0] = '\0';
    }

    GlobalUnlock(data);
    CloseClipboard();

    return overlay_clipboard_text;
}

static void overlay_set_clipboard_text(void *user_data, const char *text)
{
    wchar_t wide[4096];
    int needed;
    HGLOBAL global;
    wchar_t *dst;

    (void) user_data;

    if (text == NULL) {
        text = "";
    }

    needed = MultiByteToWideChar(
            CP_UTF8,
            0,
            text,
            -1,
            wide,
            _countof(wide));

    if (needed <= 0) {
        return;
    }

    global = GlobalAlloc(GMEM_MOVEABLE, (SIZE_T) needed * sizeof(wchar_t));
    if (global == NULL) {
        return;
    }

    dst = (wchar_t *) GlobalLock(global);
    if (dst == NULL) {
        GlobalFree(global);
        return;
    }

    memcpy(dst, wide, (SIZE_T) needed * sizeof(wchar_t));
    GlobalUnlock(global);

    if (!OpenClipboard(NULL)) {
        GlobalFree(global);
        return;
    }

    EmptyClipboard();
    SetClipboardData(CF_UNICODETEXT, global);
    CloseClipboard();
}

static ImGuiKey overlay_vk_to_imgui_key(WPARAM wparam)
{
    switch ((int) wparam) {
    case VK_TAB: return ImGuiKey_Tab;
    case VK_LEFT: return ImGuiKey_LeftArrow;
    case VK_RIGHT: return ImGuiKey_RightArrow;
    case VK_UP: return ImGuiKey_UpArrow;
    case VK_DOWN: return ImGuiKey_DownArrow;
    case VK_PRIOR: return ImGuiKey_PageUp;
    case VK_NEXT: return ImGuiKey_PageDown;
    case VK_HOME: return ImGuiKey_Home;
    case VK_END: return ImGuiKey_End;
    case VK_INSERT: return ImGuiKey_Insert;
    case VK_DELETE: return ImGuiKey_Delete;
    case VK_BACK: return ImGuiKey_Backspace;
    case VK_SPACE: return ImGuiKey_Space;
    case VK_RETURN: return ImGuiKey_Enter;
    case VK_ESCAPE: return ImGuiKey_Escape;
    case VK_OEM_7: return ImGuiKey_Apostrophe;
    case VK_OEM_COMMA: return ImGuiKey_Comma;
    case VK_OEM_MINUS: return ImGuiKey_Minus;
    case VK_OEM_PERIOD: return ImGuiKey_Period;
    case VK_OEM_2: return ImGuiKey_Slash;
    case VK_OEM_1: return ImGuiKey_Semicolon;
    case VK_OEM_PLUS: return ImGuiKey_Equal;
    case VK_OEM_4: return ImGuiKey_LeftBracket;
    case VK_OEM_5: return ImGuiKey_Backslash;
    case VK_OEM_6: return ImGuiKey_RightBracket;
    case VK_OEM_3: return ImGuiKey_GraveAccent;
    case VK_CAPITAL: return ImGuiKey_CapsLock;
    case VK_SCROLL: return ImGuiKey_ScrollLock;
    case VK_NUMLOCK: return ImGuiKey_NumLock;
    case VK_SNAPSHOT: return ImGuiKey_PrintScreen;
    case VK_PAUSE: return ImGuiKey_Pause;
    case VK_NUMPAD0: return ImGuiKey_Keypad0;
    case VK_NUMPAD1: return ImGuiKey_Keypad1;
    case VK_NUMPAD2: return ImGuiKey_Keypad2;
    case VK_NUMPAD3: return ImGuiKey_Keypad3;
    case VK_NUMPAD4: return ImGuiKey_Keypad4;
    case VK_NUMPAD5: return ImGuiKey_Keypad5;
    case VK_NUMPAD6: return ImGuiKey_Keypad6;
    case VK_NUMPAD7: return ImGuiKey_Keypad7;
    case VK_NUMPAD8: return ImGuiKey_Keypad8;
    case VK_NUMPAD9: return ImGuiKey_Keypad9;
    case VK_DECIMAL: return ImGuiKey_KeypadDecimal;
    case VK_DIVIDE: return ImGuiKey_KeypadDivide;
    case VK_MULTIPLY: return ImGuiKey_KeypadMultiply;
    case VK_SUBTRACT: return ImGuiKey_KeypadSubtract;
    case VK_ADD: return ImGuiKey_KeypadAdd;
    case VK_F1: return ImGuiKey_F1;
    case VK_F2: return ImGuiKey_F2;
    case VK_F3: return ImGuiKey_F3;
    case VK_F4: return ImGuiKey_F4;
    case VK_F5: return ImGuiKey_F5;
    case VK_F6: return ImGuiKey_F6;
    case VK_F7: return ImGuiKey_F7;
    case VK_F8: return ImGuiKey_F8;
    case VK_F9: return ImGuiKey_F9;
    case VK_F10: return ImGuiKey_F10;
    case VK_F11: return ImGuiKey_F11;
    case VK_F12: return ImGuiKey_F12;
    case '0': return ImGuiKey_0;
    case '1': return ImGuiKey_1;
    case '2': return ImGuiKey_2;
    case '3': return ImGuiKey_3;
    case '4': return ImGuiKey_4;
    case '5': return ImGuiKey_5;
    case '6': return ImGuiKey_6;
    case '7': return ImGuiKey_7;
    case '8': return ImGuiKey_8;
    case '9': return ImGuiKey_9;
    case 'A': return ImGuiKey_A;
    case 'B': return ImGuiKey_B;
    case 'C': return ImGuiKey_C;
    case 'D': return ImGuiKey_D;
    case 'E': return ImGuiKey_E;
    case 'F': return ImGuiKey_F;
    case 'G': return ImGuiKey_G;
    case 'H': return ImGuiKey_H;
    case 'I': return ImGuiKey_I;
    case 'J': return ImGuiKey_J;
    case 'K': return ImGuiKey_K;
    case 'L': return ImGuiKey_L;
    case 'M': return ImGuiKey_M;
    case 'N': return ImGuiKey_N;
    case 'O': return ImGuiKey_O;
    case 'P': return ImGuiKey_P;
    case 'Q': return ImGuiKey_Q;
    case 'R': return ImGuiKey_R;
    case 'S': return ImGuiKey_S;
    case 'T': return ImGuiKey_T;
    case 'U': return ImGuiKey_U;
    case 'V': return ImGuiKey_V;
    case 'W': return ImGuiKey_W;
    case 'X': return ImGuiKey_X;
    case 'Y': return ImGuiKey_Y;
    case 'Z': return ImGuiKey_Z;
    case VK_LSHIFT: return ImGuiKey_LeftShift;
    case VK_RSHIFT: return ImGuiKey_RightShift;
    case VK_LCONTROL: return ImGuiKey_LeftCtrl;
    case VK_RCONTROL: return ImGuiKey_RightCtrl;
    case VK_LMENU: return ImGuiKey_LeftAlt;
    case VK_RMENU: return ImGuiKey_RightAlt;
    case VK_LWIN: return ImGuiKey_LeftSuper;
    case VK_RWIN: return ImGuiKey_RightSuper;
    case VK_APPS: return ImGuiKey_Menu;
    default: return ImGuiKey_None;
    }
}

static void overlay_handle_imgui_message(UINT msg, WPARAM wparam, LPARAM lparam)
{
    ImGuiIO &io = ImGui::GetIO();
    ImGuiKey key;
    bool down;

    if (!overlay.imgui_ready) {
        return;
    }

    switch (msg) {
    case WM_KEYDOWN:
    case WM_SYSKEYDOWN:
    case WM_KEYUP:
    case WM_SYSKEYUP:
        down = msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN;
        key = overlay_vk_to_imgui_key(wparam);
        if (key != ImGuiKey_None) {
            io.AddKeyEvent(key, down);
        }
        break;

    case WM_CHAR:
        if (wparam > 0 && wparam < 0x10000) {
            io.AddInputCharacter((unsigned int) wparam);
        }
        break;

    case WM_MOUSEWHEEL:
        io.AddMouseWheelEvent(0.0f, (float) ((short) HIWORD(wparam)) / (float) WHEEL_DELTA);
        break;

    case WM_MOUSEHWHEEL:
        io.AddMouseWheelEvent((float) ((short) HIWORD(wparam)) / (float) WHEEL_DELTA, 0.0f);
        break;

    case WM_SETFOCUS:
        io.AddFocusEvent(true);
        break;

    case WM_KILLFOCUS:
        io.AddFocusEvent(false);
        break;

    default:
        (void) lparam;
        break;
    }
}

static void overlay_append_log(const char *tag, const char *msg)
{
    char *dst;

    dst = overlay.logs[overlay.log_pos].text;

    if (tag != NULL && tag[0] != '\0') {
        snprintf(
                dst,
                sizeof(overlay.logs[0].text),
                "[%s] %s",
                tag,
                msg != NULL ? msg : "");
    } else {
        snprintf(dst, sizeof(overlay.logs[0].text), "%s", msg != NULL ? msg : "");
    }

    dst[sizeof(overlay.logs[0].text) - 1] = '\0';
    overlay.log_pos = (overlay.log_pos + 1) % _countof(overlay.logs);

    if (overlay.log_count < _countof(overlay.logs)) {
        overlay.log_count++;
    }
}

static void overlay_shutdown_imgui(void)
{
    if (!overlay.imgui_ready) {
        return;
    }

    ImGui_ImplDX9_Shutdown();
    ImGui::DestroyContext();

    overlay.imgui_ready = false;
    overlay.d3d9_device = NULL;
    overlay.backend = OVERLAY_BACKEND_NONE;

    if (overlay.wndproc_hooked
            && overlay.hwnd != NULL
            && overlay.wndproc != NULL
            && IsWindow(overlay.hwnd)) {
        SetWindowLongPtrW(
                overlay.hwnd,
                GWLP_WNDPROC,
                (LONG_PTR) overlay.wndproc);
    }

    overlay.wndproc_hooked = false;
    overlay.wndproc = NULL;
}

static LRESULT CALLBACK overlay_wndproc(
        HWND hwnd,
        UINT msg,
        WPARAM wparam,
        LPARAM lparam)
{
    bool swallow;

    if (overlay.visible) {
        overlay_handle_imgui_message(msg, wparam, lparam);
    }

    swallow = overlay.visible
        && overlay.config.capture_mouse
        && (msg >= WM_MOUSEFIRST && msg <= WM_MOUSELAST);

    if (!swallow && overlay.visible && overlay.config.capture_mouse) {
        swallow = msg == WM_KEYDOWN
            || msg == WM_KEYUP
            || msg == WM_SYSKEYDOWN
            || msg == WM_SYSKEYUP
            || msg == WM_CHAR;
    }

    if (swallow) {
        return 0;
    }

    if (overlay.wndproc != NULL) {
        return CallWindowProcW(overlay.wndproc, hwnd, msg, wparam, lparam);
    }

    return DefWindowProcW(hwnd, msg, wparam, lparam);
}

static void overlay_set_wndproc(HWND hwnd)
{
    if (hwnd == NULL || !IsWindow(hwnd)) {
        return;
    }

    if (overlay.hwnd == hwnd && overlay.wndproc_hooked) {
        return;
    }

    if (overlay.wndproc_hooked
            && overlay.hwnd != NULL
            && overlay.wndproc != NULL
            && IsWindow(overlay.hwnd)) {
        SetWindowLongPtrW(
                overlay.hwnd,
                GWLP_WNDPROC,
                (LONG_PTR) overlay.wndproc);
    }

    overlay.hwnd = hwnd;
    overlay.wndproc = (WNDPROC) SetWindowLongPtrW(
            hwnd,
            GWLP_WNDPROC,
            (LONG_PTR) overlay_wndproc);
    overlay.wndproc_hooked = overlay.wndproc != NULL;
}

static void overlay_update_timing(void)
{
    LARGE_INTEGER now;
    float delta;

    QueryPerformanceCounter(&now);

    if (overlay.qpc_prev.QuadPart == 0) {
        overlay.qpc_prev = now;
    }

    delta = (float) (now.QuadPart - overlay.qpc_prev.QuadPart)
        / (float) overlay.qpc_freq.QuadPart;

    if (delta <= 0.0f) {
        delta = 1.0f / 60.0f;
    }

    overlay.qpc_prev = now;

    ImGui::GetIO().DeltaTime = delta;

    overlay.fps_accum += delta;
    overlay.fps_frames++;

    if (overlay.fps_accum >= 0.5f) {
        overlay.fps = overlay.fps_frames / overlay.fps_accum;
        overlay.fps_accum = 0.0f;
        overlay.fps_frames = 0;
    }
}

/*
 * Overlay runs in logical display-space while the D3D9 device may render into a
 * larger backbuffer. Keep all coordinate conversions in one place so input,
 * layout and final scissor math stay in sync.
 */
static bool overlay_get_resize_status(struct gfx_screen_resize_status *status)
{
    if (status == NULL) {
        return false;
    }

    memset(status, 0, sizeof(*status));

    return gfx_screen_resize_get_runtime_status(status);
}

static void overlay_apply_display_metrics(
        ImGuiIO &io,
        const RECT *client_rect,
        const struct gfx_screen_resize_status *resize_status,
        bool has_resize_status)
{
    if (client_rect == NULL) {
        return;
    }

    if (has_resize_status
            && resize_status != NULL
            && resize_status->content_width > 0
            && resize_status->content_height > 0) {
        io.DisplaySize.x = (float) resize_status->content_width;
        io.DisplaySize.y = (float) resize_status->content_height;

        if (resize_status->display_width > 0 && resize_status->display_height > 0) {
            io.DisplayFramebufferScale.x =
                    (float) resize_status->backbuffer_width
                    / (float) resize_status->display_width;
            io.DisplayFramebufferScale.y =
                    (float) resize_status->backbuffer_height
                    / (float) resize_status->display_height;
        } else {
            io.DisplayFramebufferScale.x = 1.0f;
            io.DisplayFramebufferScale.y = 1.0f;
        }

        return;
    }

    io.DisplaySize.x = (float) (client_rect->right - client_rect->left);
    io.DisplaySize.y = (float) (client_rect->bottom - client_rect->top);
    io.DisplayFramebufferScale.x = 1.0f;
    io.DisplayFramebufferScale.y = 1.0f;
}

static void overlay_apply_mouse_pos(
        ImGuiIO &io,
        const POINT *cursor,
        const struct gfx_screen_resize_status *resize_status,
        bool has_resize_status)
{
    if (cursor == NULL) {
        return;
    }

    if (has_resize_status
            && resize_status != NULL
            && resize_status->content_width > 0
            && resize_status->content_height > 0) {
        if (cursor->x >= resize_status->content_left
                && cursor->x < resize_status->content_left + resize_status->content_width
                && cursor->y >= resize_status->content_top
                && cursor->y < resize_status->content_top + resize_status->content_height) {
            io.AddMousePosEvent(
                    (float) (cursor->x - resize_status->content_left),
                    (float) (cursor->y - resize_status->content_top));
        } else {
            io.AddMousePosEvent(-FLT_MAX, -FLT_MAX);
        }

        return;
    }

    io.AddMousePosEvent((float) cursor->x, (float) cursor->y);
}

static void overlay_update_input(
        const struct gfx_screen_resize_status *resize_status,
        bool has_resize_status)
{
    ImGuiIO &io = ImGui::GetIO();
    RECT rect;
    POINT cursor;
    SHORT toggle_state;
    SHORT main_toggle_state;

    toggle_state = GetAsyncKeyState((int) overlay.config.toggle_key);
    main_toggle_state = GetAsyncKeyState(VK_F11);

    if ((toggle_state & 0x0001) != 0) {
        overlay.visible = !overlay.visible;
        if (overlay.visible) {
            overlay.main_window_visible = true;
        }
    }

    if (overlay.visible && (main_toggle_state & 0x0001) != 0) {
        overlay.main_window_visible = !overlay.main_window_visible;
    }

    memset(&rect, 0, sizeof(rect));

    if (overlay.hwnd != NULL && GetClientRect(overlay.hwnd, &rect)) {
        overlay_apply_display_metrics(io, &rect, resize_status, has_resize_status);
    }

    if (overlay.hwnd != NULL && GetCursorPos(&cursor)) {
        ScreenToClient(overlay.hwnd, &cursor);
        overlay_apply_mouse_pos(io, &cursor, resize_status, has_resize_status);
    }

    io.AddMouseButtonEvent(0, (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0);
    io.AddMouseButtonEvent(1, (GetAsyncKeyState(VK_RBUTTON) & 0x8000) != 0);
    io.AddMouseButtonEvent(2, (GetAsyncKeyState(VK_MBUTTON) & 0x8000) != 0);
    io.AddKeyEvent(ImGuiMod_Ctrl, (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0);
    io.AddKeyEvent(ImGuiMod_Shift, (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0);
    io.AddKeyEvent(ImGuiMod_Alt, (GetAsyncKeyState(VK_MENU) & 0x8000) != 0);
    io.AddKeyEvent(ImGuiMod_Super, false);
}

static bool overlay_map_display_rect_to_backbuffer(
        const struct gfx_screen_resize_status *status,
        int *left,
        int *top,
        int *width,
        int *height)
{
    int right;
    int bottom;

    if (status == NULL
            || left == NULL
            || top == NULL
            || width == NULL
            || height == NULL
            || status->display_width <= 0
            || status->display_height <= 0
            || status->backbuffer_width <= 0
            || status->backbuffer_height <= 0
            || status->content_width <= 0
            || status->content_height <= 0) {
        return false;
    }

    *left = (int) (((long long) status->content_left * status->backbuffer_width)
            / status->display_width);
    *top = (int) (((long long) status->content_top * status->backbuffer_height)
            / status->display_height);
    right = (int) (((long long) (status->content_left + status->content_width)
            * status->backbuffer_width)
            / status->display_width);
    bottom = (int) (((long long) (status->content_top + status->content_height)
            * status->backbuffer_height)
            / status->display_height);

    *width = right - *left;
    *height = bottom - *top;

    /*
     * screenresize status is reported in logical display-space so panels and
     * mouse input stay intuitive. The DX9 backend, however, needs viewport and
     * scissor rectangles in real backbuffer pixels.
     */
    return *width > 0 && *height > 0;
}

static const char *overlay_backend_name(void)
{
    switch (overlay.backend) {
    case OVERLAY_BACKEND_D3D9:
        return "D3D9";

    case OVERLAY_BACKEND_DXGI:
        return "DXGI";

    default:
        return "None";
    }
}

static void overlay_build_builtin_windows(void)
{
    size_t i;
    size_t pos;
    bool dirty;
    bool panel_open;
    ImGuiWindowFlags panel_flags;
    ImGuiCond size_cond;

    if (!overlay.visible) {
        return;
    }

    dirty = false;

    if (overlay.main_window_visible) {
        bool main_visible_before;
        bool main_open;

        main_visible_before = overlay.main_window_visible;
        main_open = true;

        ImGui::SetNextWindowPos(
                ImVec2((float) overlay.main_window_x, (float) overlay.main_window_y),
                ImGuiCond_Once);
        ImGui::SetNextWindowSize(
                ImVec2((float) overlay.main_window_w, (float) overlay.main_window_h),
                ImGuiCond_Once);

        if (ImGui::Begin("Segatools Overlay", &main_open)) {
            ImGui::Text("Backend: %s", overlay_backend_name());
            if (overlay.backend == OVERLAY_BACKEND_D3D9) {
                ImGui::Text(
                        "D3D9 Runtime: %s%s%s%s%s%s",
                        gfx_d3d9_runtime_uses_dxvk() ? "DXVK " : "",
                        (!gfx_d3d9_runtime_uses_dxvk() && gfx_d3d9_runtime_uses_custom())
                                ? "Custom "
                                : "",
                        gfx_d3d9_runtime_uses_ex() ? "D3D9Ex" : "D3D9",
                        gfx_d3d9_runtime_uses_flipex() ? " + FLIPEX" : "",
                        gfx_d3d9_runtime_uses_dxvk()
                                && gfx_d3d9_runtime_version()[0] != '\0'
                                ? " v"
                                : "",
                        gfx_d3d9_runtime_uses_dxvk()
                                && gfx_d3d9_runtime_version()[0] != '\0'
                                ? gfx_d3d9_runtime_version()
                                : "");
                if (gfx_d3d9_runtime_module_name()[0] != '\0') {
                    ImGui::Text("Runtime DLL: %s", gfx_d3d9_runtime_module_name());
                }
                if (gfx_d3d9_runtime_version()[0] != '\0' && !gfx_d3d9_runtime_uses_dxvk()) {
                    ImGui::Text("Runtime Version: %s", gfx_d3d9_runtime_version());
                }
            }
            ImGui::Text("Window: 0x%p", overlay.hwnd);
            ImGui::Text(
                    "Capture Mouse: %s",
                    overlay.config.capture_mouse ? "on" : "off");
            ImGui::Text("Shortcuts: F12 all overlays, F11 main menu");

            if (overlay.config.show_fps) {
                ImGui::Text("FPS: %.1f", overlay.fps);
            }

            if (overlay.config.show_status) {
                ImGui::Separator();
                ImGui::TextWrapped(
                        "%s",
                        overlay.status_text[0] != '\0'
                            ? overlay.status_text
                            : "Overlay initialized");
            }

            ImGui::Separator();
            ImGui::TextUnformatted("Windows");
            ImGui::Indent();
            bool prev_log_visible;

            prev_log_visible = overlay.log_visible;
            ImGui::Checkbox("Logs", &overlay.log_visible);
            if (prev_log_visible != overlay.log_visible) {
                dirty = true;
            }

            for (i = 0; i < overlay.panel_count; i++) {
                if (overlay.panels[i].title != NULL) {
                    bool prev_panel_visible;

                    prev_panel_visible = overlay.panel_visible[i];
                    ImGui::Checkbox(overlay.panels[i].title, &overlay.panel_visible[i]);
                    if (prev_panel_visible != overlay.panel_visible[i]) {
                        dirty = true;
                    }
                }
            }
            ImGui::Unindent();
        }

        ImGui::End();
        if (main_open != main_visible_before) {
            dirty = true;
            overlay.main_window_visible = main_open;
        }
        if (main_open) {
            overlay_update_window_layout(
                    &overlay.main_window_x,
                    &overlay.main_window_y,
                    &overlay.main_window_w,
                    &overlay.main_window_h,
                    ImGui::GetWindowPos(),
                    ImGui::GetWindowSize(),
                    &dirty);
        }
    }

    if (overlay.log_visible) {
        bool log_open_before;
        bool log_open;

        log_open_before = overlay.log_visible;
        log_open = true;
        ImGui::SetNextWindowPos(
                ImVec2((float) overlay.log_window_x, (float) overlay.log_window_y),
                ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize(
                ImVec2((float) overlay.log_window_w, (float) overlay.log_window_h),
                ImGuiCond_FirstUseEver);

        if (ImGui::Begin("Segatools Logs", &log_open)) {
            if (ImGui::Button("Clear")) {
                overlay.log_pos = 0;
                overlay.log_count = 0;
            }

            ImGui::Separator();

            if (ImGui::BeginChild("overlay_log", ImVec2(0.0f, 0.0f), true)) {
                pos = (overlay.log_pos + _countof(overlay.logs) - overlay.log_count)
                    % _countof(overlay.logs);

                for (i = 0; i < overlay.log_count; i++) {
                    ImGui::TextUnformatted(overlay.logs[pos].text);
                    pos = (pos + 1) % _countof(overlay.logs);
                }

                if (overlay.log_count > 0) {
                    ImGui::SetScrollHereY(1.0f);
                }
            }

            ImGui::EndChild();
        }

        if (log_open != log_open_before) {
            dirty = true;
            overlay.log_visible = log_open;
        }

        if (log_open) {
            overlay_update_window_layout(
                    &overlay.log_window_x,
                    &overlay.log_window_y,
                    &overlay.log_window_w,
                    &overlay.log_window_h,
                    ImGui::GetWindowPos(),
                    ImGui::GetWindowSize(),
                    &dirty);
        }

        ImGui::End();
    }

    for (i = 0; i < overlay.panel_count; i++) {
        if (!overlay.panel_visible[i] || overlay.panels[i].draw == NULL) {
            continue;
        }

        panel_open = true;
        panel_flags = 0;
        size_cond = ImGuiCond_FirstUseEver;

        if (!overlay.panels[i].resizable) {
            panel_flags |= ImGuiWindowFlags_NoResize;
            size_cond = ImGuiCond_Always;
        }

        if (overlay.panel_window_x[i] < 0 || overlay.panel_window_y[i] < 0
                || overlay.panel_window_w[i] < 80 || overlay.panel_window_h[i] < 40) {
            overlay.panel_window_x[i] = 520 + (int) (i % 2) * 380;
            overlay.panel_window_y[i] = 24 + (int) (i / 2) * 220;
            overlay.panel_window_w[i] = (int) (overlay.panels[i].default_width > 0.0f
                    ? overlay.panels[i].default_width
                    : 360.0f);
            overlay.panel_window_h[i] = (int) (overlay.panels[i].default_height > 0.0f
                    ? overlay.panels[i].default_height
                    : 220.0f);
            dirty = true;
        }

        ImGui::SetNextWindowPos(
                ImVec2((float) overlay.panel_window_x[i], (float) overlay.panel_window_y[i]),
                ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize(
                ImVec2(
                        (float) overlay.panel_window_w[i],
                        (float) overlay.panel_window_h[i]),
                size_cond);

        if (ImGui::Begin(
                overlay.panels[i].title != NULL ? overlay.panels[i].title : "Overlay Panel",
                &panel_open,
                panel_flags)) {
            overlay.panels[i].draw(overlay.panels[i].ctx);
        }

        ImGui::End();
        if (panel_open != overlay.panel_visible[i]) {
            dirty = true;
        }
        overlay.panel_visible[i] = panel_open;
        if (panel_open) {
            overlay_update_window_layout(
                    &overlay.panel_window_x[i],
                    &overlay.panel_window_y[i],
                    &overlay.panel_window_w[i],
                    &overlay.panel_window_h[i],
                    ImGui::GetWindowPos(),
                    ImGui::GetWindowSize(),
                    &dirty);
        }
    }

    if (dirty) {
        overlay_mark_settings_dirty();
    }
}

static void overlay_ensure_imgui(IDirect3DDevice9 *device)
{
    ImGuiIO *io;

    if (overlay.imgui_ready || device == NULL) {
        return;
    }

    IMGUI_CHECKVERSION();
    ImGui::SetAllocatorFunctions(overlay_imgui_alloc, overlay_imgui_free, NULL);
    ImGui::CreateContext();
    ImGui::StyleColorsDark();

    io = &ImGui::GetIO();
    io->IniFilename = NULL;
    io->LogFilename = NULL;
    io->BackendPlatformName = "segatools_overlay";
    io->ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io->SetClipboardTextFn = overlay_set_clipboard_text;
    io->GetClipboardTextFn = overlay_get_clipboard_text;
    io->ClipboardUserData = NULL;

    if (!ImGui_ImplDX9_Init(device)) {
        ImGui::DestroyContext();
        overlay_append_log("overlay", "Failed to initialize imgui_impl_dx9");

        return;
    }

    overlay.d3d9_device = device;
    overlay.backend = OVERLAY_BACKEND_D3D9;
    overlay.imgui_ready = true;
    overlay_append_log("overlay", "D3D9 renderer initialized");
}

void overlay_hook_init(void)
{
    if (overlay.configured) {
        return;
    }

    memset(&overlay, 0, sizeof(overlay));
    overlay_config_load(&overlay.config, get_config_path());
    QueryPerformanceFrequency(&overlay.qpc_freq);
    overlay.configured = true;
    overlay.visible = false;
    overlay.main_window_visible = true;
    overlay.log_visible = true;
    overlay.main_window_x = 24;
    overlay.main_window_y = 24;
    overlay.main_window_w = 460;
    overlay.main_window_h = 320;
    overlay.log_window_x = 24;
    overlay.log_window_y = 360;
    overlay.log_window_w = 720;
    overlay.log_window_h = 260;
    overlay.settings_loaded = false;
    overlay.settings_dirty = false;

    overlay_load_settings();

    if (overlay.config.enable) {
        overlay_inject_log_init();
        overlay_append_log("overlay", "Overlay enabled by configuration");
    }
}

bool overlay_is_enabled(void)
{
    overlay_hook_init();

    return overlay.config.enable;
}

bool overlay_panel_is_active(void)
{
    overlay_hook_init();

    return overlay.config.enable && overlay.imgui_ready && overlay.visible;
}

int overlay_panel_register(const struct overlay_panel *panel)
{
    return overlay_register_panel_internal(panel);
}

void overlay_set_main_window(HWND hwnd)
{
    overlay_hook_init();

    if (!overlay.config.enable) {
        return;
    }

    overlay_set_wndproc(hwnd);
}

void overlay_set_status_text(const char *text)
{
    overlay_hook_init();

    if (text == NULL) {
        overlay.status_text[0] = '\0';

        return;
    }

    snprintf(overlay.status_text, sizeof(overlay.status_text), "%s", text);
    overlay.status_text[sizeof(overlay.status_text) - 1] = '\0';
}

void overlay_log_message(const char *tag, const char *msg)
{
    overlay_hook_init();
    overlay_append_log(tag, msg);
}

static int overlay_register_panel_internal(const struct overlay_panel *panel)
{
    overlay_hook_init();
    size_t panel_index;

    if (panel == NULL || panel->draw == NULL) {
        return -1;
    }

    if (overlay.panel_count >= _countof(overlay.panels)) {
        return -1;
    }

    panel_index = overlay.panel_count;
    overlay.panels[panel_index] = *panel;
    overlay.panel_visible[panel_index] = true;
    overlay.panel_window_x[panel_index] =
            (int) (520.0f + (float) (panel_index % 2) * 380.0f);
    overlay.panel_window_y[panel_index] =
            (int) (24.0f + (float) (panel_index / 2) * 220.0f);
    overlay.panel_window_w[panel_index] =
            (int) (panel->default_width > 0.0f ? panel->default_width : 360.0f);
    overlay.panel_window_h[panel_index] =
            (int) (panel->default_height > 0.0f ? panel->default_height : 220.0f);

    overlay.panel_count++;
    overlay_load_settings();

    return 0;
}

void overlay_d3d9_attach_device(IDirect3DDevice9 *device, HWND hwnd)
{
    overlay_hook_init();

    if (!overlay.config.enable || device == NULL) {
        return;
    }

    overlay_set_main_window(hwnd);

    if (overlay.imgui_ready && overlay.d3d9_device == device) {
        return;
    }

    if (overlay.imgui_ready && overlay.d3d9_device != device) {
        overlay_shutdown_imgui();
    }

    overlay_ensure_imgui(device);
}

void overlay_d3d9_pre_reset(IDirect3DDevice9 *device)
{
    if (!overlay.imgui_ready || overlay.d3d9_device != device) {
        return;
    }

    ImGui_ImplDX9_InvalidateDeviceObjects();
}

void overlay_d3d9_post_reset(IDirect3DDevice9 *device, HRESULT hr)
{
    if (!overlay.imgui_ready || overlay.d3d9_device != device) {
        return;
    }

    if (SUCCEEDED(hr)) {
        ImGui_ImplDX9_CreateDeviceObjects();
    }
}

void overlay_d3d9_render(IDirect3DDevice9 *device)
{
    struct gfx_screen_resize_status resize_status;
    int render_left;
    int render_top;
    int render_width;
    int render_height;
    bool has_resize_status;

    if (!overlay.imgui_ready || overlay.d3d9_device != device) {
        return;
    }

    overlay_inject_log_poll();

    /*
     * 这里一帧只查询一次 screenresize 运行时状态，输入映射和渲染矩形共用，
     * 避免重复走 GetRenderTarget / GetViewport 这类相对更重的查询。
     */
    has_resize_status = overlay_get_resize_status(&resize_status);

    ImGui_ImplDX9_NewFrame();
    overlay_update_timing();
    overlay_update_input(&resize_status, has_resize_status);
    ImGui::NewFrame();
    overlay_build_builtin_windows();
    ImGui::Render();
    overlay_maybe_save_settings();

    if (overlay.visible) {
        if (has_resize_status
                && overlay_map_display_rect_to_backbuffer(
                        &resize_status,
                        &render_left,
                        &render_top,
                        &render_width,
                        &render_height)) {
            ImGui_ImplDX9_SetRenderRect(
                    render_left,
                    render_top,
                    render_width,
                    render_height);
        } else {
            ImGui_ImplDX9_SetRenderRect(0, 0, 0, 0);
        }

        ImGui_ImplDX9_RenderDrawData(ImGui::GetDrawData());
        ImGui_ImplDX9_SetRenderRect(0, 0, 0, 0);
    }
}
