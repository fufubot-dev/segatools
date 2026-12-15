#include <windows.h>
#include <shellapi.h>

#include <string>
#include <vector>

#include <string.h>
#include <stdio.h>

#include "external/imgui/imgui.h"

extern "C" {
#include "board/io4.h"
#include "board/sg-reader.h"
#include "chusanhook/chuni-dll.h"
#include "chusanhook/chusan-play-stats.h"
#include "chusanhook/led15093.h"
#include "chusanhook/chusan-panel.h"
#include "chusanhook/jvsio.h"
#include "chusanhook/slider.h"
#include "gfxhook/screenresize.h"
#include "overlay/overlay-panel.h"
#include "util/card_overlay_ipc.h"
#include "util/dprintf.h"
#include "util/env.h"
#include "util/overlay_controls_ipc.h"
#include "util/reader_led_ipc.h"
#include "util/segatools-version.h"
}

struct chusan_card_panel_state {
    HANDLE mapping;
    struct card_overlay_ipc_shared *shared;
    LONG last_status_seq;
    char manual_text[CARD_OVERLAY_TEXT_LEN];
    LONG reader_control_text_ids[OVERLAY_CONTROLS_MAX_ITEMS];
    char reader_control_text[OVERLAY_CONTROLS_MAX_ITEMS][OVERLAY_CONTROLS_TEXT_LEN];
    bool initialized;
};

static struct chusan_card_panel_state chusan_card_panel;

struct chusan_controls_panel_state {
    HANDLE mapping;
    struct overlay_controls_ipc_shared *shared;
    char mapping_name[64];
    LONG text_ids[OVERLAY_CONTROLS_MAX_ITEMS];
    char text_value[OVERLAY_CONTROLS_MAX_ITEMS][OVERLAY_CONTROLS_TEXT_LEN];
    LONG slider_ids[OVERLAY_CONTROLS_MAX_ITEMS];
    LONG slider_value[OVERLAY_CONTROLS_MAX_ITEMS];
    LONG slider_source_value[OVERLAY_CONTROLS_MAX_ITEMS];
    DWORD last_auto_refresh_tick;
    bool window_focused;
    bool initialized;
};

static struct chusan_controls_panel_state chusan_controls_panel;

struct chusan_reader_led_state {
    HANDLE mapping;
    struct reader_led_ipc_shared *shared;
    bool initialized;
};

static struct chusan_reader_led_state chusan_reader_led;

static void chusan_card_panel_init(void);
static void chusan_card_panel_get_key_path(char *path, size_t count);
static void chusan_card_panel_send_command(LONG command_type, const char *text);
static void chusan_card_panel_send_reader_control_command(
        LONG id,
        LONG value,
        const char *text);
static void chusan_reader_led_init(void);
static void chusan_reader_led_get_key_path(char *path, size_t count);
static void chusan_controls_panel_init(void);
static void chusan_controls_panel_get_key_path(char *path, size_t count);
static void chusan_controls_panel_get_mapping_name(char *name, size_t count);
static void chusan_controls_panel_send_command(
        LONG id,
        LONG value,
        const char *text);
static char *chusan_card_panel_get_reader_text_value(
        LONG id,
        const char *initial_text);
static char *chusan_controls_panel_get_text_value(
        LONG id,
        const char *initial_text);
static LONG *chusan_controls_panel_get_slider_value(
        LONG id,
        LONG initial_value);
static bool chusan_controls_panel_split_group(
        const char *label,
        char *group,
        size_t group_count,
        const char **body);
static std::vector<std::string> chusan_controls_panel_split_options(
        const char *options);
static void chusan_controls_panel_draw(void *ctx);
static void screen_resize_panel_draw(void *ctx);
static const char *chusan_card_type_name(LONG type);
static const char *chusan_card_source_name(LONG source);
static const char *chusan_card_primary_label(LONG type, LONG source);
static const char *chusan_card_secondary_label(LONG type, LONG source);
static ImVec4 chusan_card_type_color(LONG type);
static bool chusan_card_file_text_visible(const char *text);
static void chusan_card_panel_draw_vfd_display(
        const char *text,
        bool screen_on,
        uint8_t brightness);
static void chusan_card_panel_draw(void *ctx);
static bool chusan_restart_via_start_bat(void);
static void chusan_exit_game(void);

static bool chusan_restart_pending;

static void chusan_reader_led_init(void)
{
    char key_path[MAX_PATH];
    char mapping_name[64];
    DWORD error;

    if (chusan_reader_led.initialized) {
        return;
    }

    memset(&chusan_reader_led, 0, sizeof(chusan_reader_led));
    chusan_reader_led_get_key_path(key_path, sizeof(key_path));
    reader_led_ipc_format_name(mapping_name, sizeof(mapping_name), key_path);

    chusan_reader_led.mapping = CreateFileMappingA(
            INVALID_HANDLE_VALUE,
            NULL,
            PAGE_READWRITE,
            0,
            sizeof(*chusan_reader_led.shared),
            mapping_name);

    if (chusan_reader_led.mapping == NULL) {
        chusan_reader_led.initialized = true;
        return;
    }

    error = GetLastError();
    chusan_reader_led.shared = (struct reader_led_ipc_shared *) MapViewOfFile(
                chusan_reader_led.mapping,
                FILE_MAP_ALL_ACCESS,
                0,
                0,
                sizeof(*chusan_reader_led.shared));

    if (chusan_reader_led.shared == NULL) {
        CloseHandle(chusan_reader_led.mapping);
        chusan_reader_led.mapping = NULL;
        chusan_reader_led.initialized = true;
        return;
    }

    if (error != ERROR_ALREADY_EXISTS) {
        memset(chusan_reader_led.shared, 0, sizeof(*chusan_reader_led.shared));
    }

    chusan_reader_led.initialized = true;
}

static void chusan_reader_led_get_key_path(char *path, size_t count)
{
    DWORD result;

    if (path == NULL || count == 0) {
        return;
    }

    result = GetCurrentDirectoryA((DWORD) count, path);

    if (result == 0 || result >= count) {
        strncpy(path, ".", count - 1);
        path[count - 1] = '\0';
    }
}

static bool chusan_restart_via_start_bat(void)
{
    wchar_t cwd[MAX_PATH];
    wchar_t batch_path[MAX_PATH];
    wchar_t command[1024];
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    DWORD attrs;
    BOOL ok;

    if (chusan_restart_pending) {
        dprintf("Restart already queued");
        return true;
    }

    if (GetCurrentDirectoryW(_countof(cwd), cwd) == 0) {
        dprintf("Overlay: Restart failed, GetCurrentDirectoryW error=%lu\n",
                (unsigned long) GetLastError());
        return false;
    }

    if (_snwprintf_s(
                batch_path,
                _countof(batch_path),
                _TRUNCATE,
                L"%s\\start.bat",
                cwd) < 0) {
        dprintf("Restart failed: start.bat path is too long");
        return false;
    }

    attrs = GetFileAttributesW(batch_path);

    if (attrs == INVALID_FILE_ATTRIBUTES || (attrs & FILE_ATTRIBUTE_DIRECTORY) != 0) {
        dprintf("Overlay: Restart failed, missing %S\n", batch_path);
        return false;
    }

    ZeroMemory(&si, sizeof(si));
    ZeroMemory(&pi, sizeof(pi));
    si.cb = sizeof(si);

    if (_snwprintf_s(
                command,
                _countof(command),
                _TRUNCATE,
                L"cmd.exe /c ping 127.0.0.1 -n 2 >nul && taskkill /f /pid %lu >nul 2>&1 && start \"\" \"%s\"",
                (unsigned long) GetCurrentProcessId(),
                batch_path) < 0) {
        dprintf("Restart failed: command line is too long");
        return false;
    }

    ok = CreateProcessW(
            NULL,
            command,
            NULL,
            NULL,
            FALSE,
            CREATE_NEW_CONSOLE,
            NULL,
            cwd,
            &si,
            &pi);

    if (!ok) {
        dprintf("Overlay: Restart helper launch failed for %S: %lx\n",
                batch_path,
                (unsigned long) GetLastError());
        return false;
    }

    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);

    chusan_restart_pending = true;
    dprintf("Overlay: Restart queued via %S\n", batch_path);

    return true;
}

static void chusan_exit_game(void)
{
    dprintf("Overlay: Exit requested\n");
    ExitProcess(0);
}

static const char *chusan_dipsw1_desc(int value)
{
    return value == 0 ? "LAN Install: Client" : "LAN Install: Server";
}

static const char *chusan_dipsw2_desc(int value)
{
    return value == 0 ? "120" : "60";
}

static const char *chusan_dipsw3_desc(int value)
{
    return value == 0 ? "SP" : "CVT";
}

static void chusan_status_panel_draw(void *ctx)
{
    const char *dll_path;
    const char *dll_status;
    const char *ipc_status;
    const volatile struct io4_state *state;
    bool test;
    bool svc;
    uint16_t coin_raw;
    uint16_t coins;
    int dipsw1;
    int dipsw2;
    int dipsw3;

    (void) ctx;

    dipsw1 = GetPrivateProfileIntW(L"gpio", L"dipsw1", 1, get_config_path());
    dipsw2 = GetPrivateProfileIntW(L"gpio", L"dipsw2", 1, get_config_path());
    dipsw3 = GetPrivateProfileIntW(L"gpio", L"dipsw3", 1, get_config_path());

    dll_path = chuni_dll_get_path();
    dll_status = chuni_dll_is_loaded() ? "Loaded" : "Not loaded";
    state = chusan_jvsio_get_ipc_state();
    test = state != NULL && (state->buttons[0] & IO4_BUTTON_TEST) != 0;
    svc = state != NULL && (state->buttons[0] & IO4_BUTTON_SERVICE) != 0;
    coin_raw = state != NULL ? state->chutes[0] : 0;
    coins = (uint16_t) ((coin_raw << 8) | (coin_raw >> 8));

    ImGui::TextUnformatted("IO DLL");
    ImGui::Indent();
    ImGui::Text("Segatools: %s", SEGATOOLS_VERSION_STRING);
    ImGui::Text("Status: %s", dll_status);
    ImGui::Text(
            "Path: %s",
            dll_path != NULL && dll_path[0] != '\0' ? dll_path : "(built-in)");
    ImGui::Text("API version: 0x%04x", chuni_dll.api_version);
    ImGui::Unindent();

    ImGui::Separator();
    ImGui::TextUnformatted("Cabinet DIPSW");
    ImGui::Indent();
    ImGui::Text("DIPSW 1:  %d  (%s)", dipsw1, chusan_dipsw1_desc(dipsw1));
    ImGui::Text("DIPSW 2:  %d  (%s)", dipsw2, chusan_dipsw2_desc(dipsw2));
    ImGui::Text("DIPSW 3:  %d  (%s)", dipsw3, chusan_dipsw3_desc(dipsw3));
    ImGui::Unindent();

    ImGui::Separator();

    ImGui::TextUnformatted("Modules");
    ImGui::Indent();
    ImGui::Text("JVS I/O:   %s", chusan_jvsio_is_active() ? "Active" : "Inactive");
    ImGui::Text("Slider:    %s", chuni_dll.slider_init != NULL ? "Bound" : "Not bound");
    ImGui::Text("LED Board: %s", chuni_dll.led_init != NULL ? "Bound" : "Not bound");
    ipc_status = chusan_jvsio_ipc_is_connected() ? "Connected" : "Disconnected";
    ImGui::Text("IPC:       %s", ipc_status);
    ImGui::Unindent();

    ImGui::Separator();
    ImGui::TextUnformatted("JVS Controls");
    ImGui::Indent();
    ImGui::Text("TEST:     %s", test ? "PRESSED" : "-");
    if (test) {
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0, 1, 0, 1), "[ON]");
    }
    ImGui::Text("SERVICE:  %s", svc ? "PRESSED" : "-");
    if (svc) {
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0, 1, 0, 1), "[ON]");
    }
    ImGui::Text("COIN:     %u", (unsigned int) coins);
    if (ImGui::Button("TEST")) {
        chusan_jvsio_pulse_test();
    }
    ImGui::SameLine();
    if (ImGui::Button("SERVICE")) {
        chusan_jvsio_pulse_service();
    }
    ImGui::SameLine();
    if (ImGui::Button("COIN")) {
        chusan_jvsio_add_coin();
    }
    ImGui::Unindent();

    ImGui::Separator();
    ImGui::TextUnformatted("Actions");
    ImGui::Indent();
    if (ImGui::Button("Restart Game")) {
        chusan_restart_via_start_bat();
    }
    ImGui::SameLine();
    if (ImGui::Button("Exit Game")) {
        chusan_exit_game();
    }
    if (chusan_restart_pending) {
        ImGui::TextDisabled("restart queued...");
    }
    ImGui::Unindent();
}

static const struct overlay_panel chusan_status_panel = {
    "Chusan Status",
    chusan_status_panel_draw,
    NULL,
    460.0f,
    390.0f,
    false,
};

static void jvs_input_panel_draw(void *ctx)
{
    const volatile struct io4_state *state;
    uint8_t beams;
    bool test;
    bool svc;
    uint16_t coin_raw;
    uint16_t coins;
    int i;

    (void) ctx;

    state = chusan_jvsio_get_ipc_state();
    beams = chusan_jvsio_get_beams();

    if (state == NULL) {
        ImGui::TextUnformatted("IPC not connected");
        return;
    }

    test = (state->buttons[0] & IO4_BUTTON_TEST) != 0;
    svc = (state->buttons[0] & IO4_BUTTON_SERVICE) != 0;
    coin_raw = state->chutes[0];
    coins = (uint16_t) ((coin_raw << 8) | (coin_raw >> 8));

    ImGui::TextUnformatted("System Buttons");
    ImGui::Indent();
    ImGui::Text("TEST:     %s", test ? "PRESSED" : "\xE2\x80\x94");
    if (test) {
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0, 1, 0, 1), "[ON]");
    }
    ImGui::Text("SERVICE:  %s", svc ? "PRESSED" : "\xE2\x80\x94");
    if (svc) {
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0, 1, 0, 1), "[ON]");
    }
    ImGui::Text("COIN:     %u", (unsigned int) coins);
    ImGui::Unindent();

    ImGui::Separator();
    ImGui::TextUnformatted("IR Beams (6 lanes)");
    ImGui::Indent();

    for (i = 5; i >= 0; i--) {
        bool blocked;

        blocked = (~beams & (1 << i)) != 0;
        ImGui::Text("Beam %d: %s", i + 1, blocked ? "Clear" : "BLOCKED");
        if (!blocked) {
            ImGui::SameLine();
            ImGui::TextColored(ImVec4(1, 0.4f, 0, 1), "[!]");
        }
    }

    ImGui::Unindent();
}

static const struct overlay_panel jvs_input_panel = {
    "JVS Input",
    jvs_input_panel_draw,
    NULL,
    420.0f,
    280.0f,
    false,
};

static int slider_pair_top_key_idx(int pair_idx)
{
    return 31 - pair_idx * 2;
}

static int slider_pair_bottom_key_idx(int pair_idx)
{
    return 30 - pair_idx * 2;
}

static int slider_gap_key_idx(int col)
{
    return 31 - col * 2;
}

static ImVec4 slider_bgr_to_imgui(const uint8_t *rgb, int byte_idx)
{
    return ImVec4(
            rgb[byte_idx + 1] / 255.0f,
            rgb[byte_idx + 2] / 255.0f,
            rgb[byte_idx + 0] / 255.0f,
            1.0f);
}

static ImVec4 slider_main_led_color(const uint8_t *led_rgb, int pair_idx)
{
    return slider_bgr_to_imgui(led_rgb, slider_pair_bottom_key_idx(pair_idx) * 3);
}

static ImVec4 slider_gap_led_color(const uint8_t *led_rgb, int col)
{
    return slider_bgr_to_imgui(led_rgb, slider_gap_key_idx(col) * 3);
}

static ImVec4 slider_rgb_to_imgui(uint8_t r, uint8_t g, uint8_t b)
{
    return ImVec4(
            r / 255.0f,
            g / 255.0f,
            b / 255.0f,
            1.0f);
}

static ImVec4 slider_led15093_color(const uint8_t *colors, size_t led_idx)
{
    size_t offset;

    offset = led_idx * 3;
    if (offset + 2 >= 198) {
        return ImVec4(0.0f, 0.0f, 0.0f, 1.0f);
    }

    return slider_rgb_to_imgui(
            colors[offset + 0],
            colors[offset + 1],
            colors[offset + 2]);
}

static ImVec4 slider_reader_led_color(void)
{
    uint8_t rgb[3];

    chusan_reader_led_init();

    if (chusan_reader_led.shared != NULL) {
        rgb[0] = chusan_reader_led.shared->rgb[0];
        rgb[1] = chusan_reader_led.shared->rgb[1];
        rgb[2] = chusan_reader_led.shared->rgb[2];

        return slider_rgb_to_imgui(rgb[0], rgb[1], rgb[2]);
    }

    sg_reader_get_latest_led_color(rgb, sizeof(rgb));

    return slider_rgb_to_imgui(rgb[0], rgb[1], rgb[2]);
}

static void slider_draw_frame(
        ImDrawList *draw_list,
        ImVec2 min,
        ImVec2 max,
        const char *label)
{
    draw_list->AddRectFilled(min, max, IM_COL32(18, 20, 24, 220), 6.0f);
    draw_list->AddRect(min, max, IM_COL32(255, 255, 255, 80), 6.0f);

    if (label != NULL && label[0] != '\0') {
        draw_list->AddText(
                ImVec2(min.x + 10.0f, min.y + 8.0f),
                IM_COL32(220, 220, 220, 220),
                label);
    }
}

static void slider_draw_pressure_bar(
        ImDrawList *draw_list,
        ImVec2 min,
        ImVec2 size,
        uint8_t value,
        bool show_label)
{
    ImVec2 max;
    ImVec2 fill_max;
    float progress;
    char label[8];

    max = ImVec2(min.x + size.x, min.y + size.y);
    progress = value / 255.0f;
    if (progress > 1.0f) {
        progress = 1.0f;
    }

    draw_list->AddRectFilled(min, max, IM_COL32(20, 24, 30, 220), 4.0f);

    if (progress > 0.0f) {
        fill_max = ImVec2(min.x + size.x * progress, max.y);
        draw_list->AddRectFilled(
                min,
                fill_max,
                IM_COL32(86, 162, 255, 220),
                4.0f);
    }

    draw_list->AddRect(min, max, IM_COL32(255, 255, 255, 72), 4.0f);

    if (show_label) {
        ImVec2 text_size;
        ImVec2 text_pos;

        snprintf(label, sizeof(label), "%u", value);
        text_size = ImGui::CalcTextSize(label);
        text_pos = ImVec2(
                min.x + (size.x - text_size.x) * 0.5f,
                min.y + (size.y - text_size.y) * 0.5f);
        draw_list->AddText(text_pos, IM_COL32(255, 255, 255, 230), label);
    }
}

static void slider_draw_tower(
        ImDrawList *draw_list,
        ImVec2 min,
        ImVec2 max,
        const uint8_t *colors,
        size_t base_led_idx,
        float scale)
{
    const float gap = 4.0f * scale;
    float inner_h;
    float segment_h;

    draw_list->AddRectFilled(min, max, IM_COL32(14, 16, 20, 220), 5.0f);
    draw_list->AddRect(min, max, IM_COL32(255, 255, 255, 64), 5.0f);

    inner_h = (max.y - min.y) - gap * 4.0f;
    segment_h = inner_h / 3.0f;

    for (size_t i = 0; i < 3; i++) {
        ImVec2 seg_min;
        ImVec2 seg_max;

        seg_min = ImVec2(min.x + gap, min.y + gap + i * (segment_h + gap));
        seg_max = ImVec2(max.x - gap, seg_min.y + segment_h);

        draw_list->AddRectFilled(
                seg_min,
                seg_max,
                ImGui::ColorConvertFloat4ToU32(
                        slider_led15093_color(colors, base_led_idx + i)),
                3.0f);
        draw_list->AddRect(seg_min, seg_max, IM_COL32(255, 255, 255, 48), 3.0f);
    }
}

static void slider_draw_billboard(
        ImDrawList *draw_list,
        ImVec2 min,
        const uint8_t *left_colors,
        const uint8_t *right_colors,
        float scale)
{
    const float cell_w = 10.0f * scale;
    const float cell_h = 8.0f * scale;
    const float gap = 2.0f * scale;

    for (int col = 0; col < 11; col++) {
        for (int row = 0; row < 10; row++) {
            ImVec2 cell_min;
            ImVec2 cell_max;
            ImVec4 color;

            cell_min = ImVec2(
                    min.x + col * (cell_w + gap),
                    min.y + row * (cell_h + gap));
            cell_max = ImVec2(cell_min.x + cell_w, cell_min.y + cell_h);

            if (col < 5) {
                color = slider_led15093_color(left_colors, (size_t) (col * 10 + row));
            } else {
                color = slider_led15093_color(right_colors, (size_t) ((col - 5) * 10 + row));
            }

            draw_list->AddRectFilled(
                    cell_min,
                    cell_max,
                    ImGui::ColorConvertFloat4ToU32(color),
                    2.0f);
            draw_list->AddRect(cell_min, cell_max, IM_COL32(255, 255, 255, 24), 2.0f);
        }
    }
}

static void cab_leds_panel_draw(void *ctx)
{
    uint8_t cab_left[198];
    uint8_t cab_right[198];
    ImDrawList *draw_list;
    ImVec2 avail;
    ImVec2 cab_frame_min;
    ImVec2 cab_frame_max;
    ImVec2 billboard_min;
    ImVec2 scene_min;
    float content_w;
    float frame_h;
    float cab_frame_h;
    float base_scene_w;
    float base_scene_h;
    float scene_w;
    float scene_h;
    float scene_top;
    float scene_left;
    float scale;
    float tower_w;
    float tower_h;
    float billboard_w;
    float billboard_h;
    const float tower_gap = 18.0f;
    const float frame_pad = 12.0f;
    const float title_h = 30.0f;

    (void) ctx;

    led15093_get_latest_colors(0, cab_left, sizeof(cab_left));
    led15093_get_latest_colors(1, cab_right, sizeof(cab_right));

    avail = ImGui::GetContentRegionAvail();
    content_w = avail.x > 420.0f ? avail.x : 420.0f;
    frame_h = avail.y > 140.0f ? avail.y : 140.0f;

    tower_w = 30.0f;
    tower_h = 98.0f;
    billboard_w = 11.0f * 10.0f + 10.0f * 2.0f;
    billboard_h = 10.0f * 8.0f + 9.0f * 2.0f;
    base_scene_w = tower_w * 2.0f + tower_gap * 2.0f + billboard_w;
    base_scene_h = tower_h > billboard_h ? tower_h : billboard_h;
    scale = (content_w - frame_pad * 2.0f) / base_scene_w;

    if (frame_h - title_h - frame_pad * 2.0f < base_scene_h * scale) {
        scale = (frame_h - title_h - frame_pad * 2.0f) / base_scene_h;
    }

    if (scale < 0.55f) {
        scale = 0.55f;
    }

    scene_w = base_scene_w * scale;
    scene_h = base_scene_h * scale;
    cab_frame_h = frame_h;

    draw_list = ImGui::GetWindowDrawList();

    cab_frame_min = ImGui::GetCursorScreenPos();
    cab_frame_max = ImVec2(cab_frame_min.x + content_w, cab_frame_min.y + cab_frame_h);
    ImGui::InvisibleButton("##cab_led_frame", ImVec2(content_w, cab_frame_h));
    slider_draw_frame(draw_list, cab_frame_min, cab_frame_max, "Cab LEDs");

    scene_left = cab_frame_min.x + (content_w - scene_w) * 0.5f;
    scene_top = cab_frame_min.y + title_h
            + ((cab_frame_h - title_h) - scene_h) * 0.5f;
    scene_min = ImVec2(scene_left, scene_top);

    slider_draw_tower(
            draw_list,
            ImVec2(
                    scene_min.x,
                    scene_min.y + (scene_h - tower_h * scale) * 0.5f),
            ImVec2(
                    scene_min.x + tower_w * scale,
                    scene_min.y + (scene_h - tower_h * scale) * 0.5f + tower_h * scale),
            cab_left,
            50,
            scale);
    slider_draw_tower(
            draw_list,
            ImVec2(
                    scene_min.x + (tower_w + tower_gap + billboard_w + tower_gap) * scale,
                    scene_min.y + (scene_h - tower_h * scale) * 0.5f),
            ImVec2(
                    scene_min.x + (tower_w + tower_gap + billboard_w + tower_gap) * scale
                        + tower_w * scale,
                    scene_min.y + (scene_h - tower_h * scale) * 0.5f + tower_h * scale),
            cab_right,
            60,
            scale);

    billboard_min = ImVec2(
            scene_min.x + (tower_w + tower_gap) * scale,
            scene_min.y + (scene_h - billboard_h * scale) * 0.5f);
    slider_draw_billboard(draw_list, billboard_min, cab_left, cab_right, scale);
}

static const struct overlay_panel cab_leds_panel = {
    "Cab LEDs",
    cab_leds_panel_draw,
    NULL,
    760.0f,
    220.0f,
    true,
};

static void slider_panel_draw(void *ctx)
{
    const uint8_t *pressure;
    const uint8_t *led_rgb;
    bool scanning;
    int col;
    ImDrawList *draw_list;
    ImVec2 avail;
    ImVec2 slider_frame_min;
    ImVec2 slider_frame_max;
    ImVec2 slider_led_min;
    ImVec2 slider_led_max;
    ImVec2 scene_min;
    float content_w;
    float content_h;
    float frame_h;
    float main_content_w;
    float scale;
    float scene_w;
    float scene_h;
    float scene_top;
    float scene_x;
    float main_led_w;
    float gap_led_w;
    float slider_frame_h;
    const float frame_pad = 12.0f;
    const float gap_weight = 0.45f;
    const float segment_spacing = 2.0f;
    const float led_h = 26.0f;
    const float pressure_h = 24.0f;
    const float led_gap_y = 12.0f;
    const float pressure_row_gap = 4.0f;
    const float title_h = 30.0f;
    const float base_content_w = 1096.0f;
    const float base_scene_h = led_h + led_gap_y + pressure_h * 2.0f + pressure_row_gap;
    const float scene_align_ratio = 0.42f;

    (void) ctx;

    scanning = slider_is_scanning();
    pressure = slider_get_latest_pressure();
    led_rgb = slider_get_latest_led_rgb();

    ImGui::Text("Scanning: %s", scanning ? "Active" : "Idle");
    ImGui::Separator();
    ImGui::Indent();
    avail = ImGui::GetContentRegionAvail();
    content_w = avail.x > 720.0f ? avail.x : 720.0f;
    content_h = avail.y > 126.0f ? avail.y : 126.0f;

    scale = (content_w - frame_pad * 2.0f) / base_content_w;

    if (content_h - title_h - frame_pad * 2.0f < base_scene_h * scale) {
        scale = (content_h - title_h - frame_pad * 2.0f) / base_scene_h;
    }

    if (scale < 0.55f) {
        scale = 0.55f;
    }

    main_content_w = base_content_w * scale;
    scene_w = main_content_w;
    scene_h = base_scene_h * scale;
    frame_h = title_h + frame_pad * 2.0f + scene_h;

    if (frame_h > content_h) {
        frame_h = content_h;
        scale = (frame_h - title_h - frame_pad * 2.0f) / base_scene_h;
        if (scale < 0.55f) {
            scale = 0.55f;
        }
        main_content_w = base_content_w * scale;
        scene_w = main_content_w;
        scene_h = base_scene_h * scale;
        frame_h = title_h + frame_pad * 2.0f + scene_h;
    }

    slider_frame_h = frame_h;

    main_led_w = (base_content_w - segment_spacing * 30.0f)
            / (16.0f + 15.0f * gap_weight);
    gap_led_w = main_led_w * gap_weight * scale;
    main_led_w *= scale;

    draw_list = ImGui::GetWindowDrawList();

    slider_frame_min = ImGui::GetCursorScreenPos();
    slider_frame_max = ImVec2(
            slider_frame_min.x + content_w,
            slider_frame_min.y + slider_frame_h);
    ImGui::InvisibleButton("##slider_frame", ImVec2(content_w, slider_frame_h));
    slider_draw_frame(draw_list, slider_frame_min, slider_frame_max, "Slider");

    scene_top = slider_frame_min.y + title_h
            + ((slider_frame_h - title_h) - scene_h) * 0.5f;
    scene_x = slider_frame_min.x + (content_w - scene_w) * scene_align_ratio;
    scene_min = ImVec2(
            scene_x,
            scene_top);
    slider_led_min = scene_min;
    slider_led_max = ImVec2(slider_led_min.x + main_content_w, slider_led_min.y + led_h * scale);

    for (col = 0; col < 16; col++) {
        float x;
        ImVec2 main_min;
        ImVec2 main_max;
        ImU32 main_color;

        x = slider_led_min.x + col * (main_led_w + segment_spacing * scale);
        if (col > 0) {
            x += col * (gap_led_w + segment_spacing * scale);
        }

        main_min = ImVec2(x, slider_led_min.y);
        main_max = ImVec2(x + main_led_w, slider_led_max.y);
        main_color = ImGui::ColorConvertFloat4ToU32(slider_main_led_color(led_rgb, col));

        draw_list->AddRectFilled(main_min, main_max, main_color, 3.0f);
        draw_list->AddRect(main_min, main_max, IM_COL32(255, 255, 255, 64), 3.0f);

        if (col < 15) {
            ImVec2 gap_min;
            ImVec2 gap_max;
            ImU32 gap_color;

            gap_min = ImVec2(
                    main_max.x + segment_spacing * scale,
                    slider_led_min.y + 4.0f * scale);
            gap_max = ImVec2(
                    gap_min.x + gap_led_w,
                    slider_led_max.y - 4.0f * scale);
            gap_color = ImGui::ColorConvertFloat4ToU32(slider_gap_led_color(led_rgb, col + 1));

            draw_list->AddRectFilled(gap_min, gap_max, gap_color, 3.0f);
            draw_list->AddRect(gap_min, gap_max, IM_COL32(255, 255, 255, 64), 3.0f);
        }
    }

    for (col = 0; col < 16; col++) {
        float x;
        ImVec2 top_min;
        ImVec2 bar_size;

        x = slider_led_min.x + col * (main_led_w + segment_spacing * scale);
        if (col > 0) {
            x += col * (gap_led_w + segment_spacing * scale);
        }

        top_min = ImVec2(
                x,
                slider_led_max.y + led_gap_y * scale);
        bar_size = ImVec2(main_led_w, pressure_h * scale);

        slider_draw_pressure_bar(
                draw_list,
                top_min,
                bar_size,
                pressure[slider_pair_bottom_key_idx(col)],
                scale >= 0.75f);
        slider_draw_pressure_bar(
                draw_list,
                ImVec2(
                        x,
                        top_min.y + pressure_h * scale + pressure_row_gap * scale),
                bar_size,
                pressure[slider_pair_top_key_idx(col)],
                scale >= 0.75f);
    }

    ImGui::SetCursorScreenPos(ImVec2(
            slider_frame_min.x,
            slider_frame_max.y));
    ImGui::Spacing();
    ImGui::Unindent();
}

static const struct overlay_panel slider_panel = {
    "Slider",
    slider_panel_draw,
    NULL,
    1420.0f,
    220.0f,
    true,
};

static void led_boards_panel_draw(void *ctx)
{
    (void) ctx;

    ImGui::TextUnformatted("LED 15093 Boards");
    ImGui::Separator();

    ImGui::Text("Board 1: %s", chuni_dll.led_init != NULL ? "Bound" : "Not bound");
    ImGui::Text("Board 2: %s", chuni_dll.led_set_colors != NULL ? "Bound" : "Not bound");
    ImGui::Text("API version: 0x%04x", chuni_dll.api_version);

    if (chuni_dll.led_init == NULL && chuni_dll.led_set_colors == NULL) {
        ImGui::Separator();
        ImGui::TextColored(ImVec4(1, 0.5f, 0, 1), "LED functions not available");
    }
}

static const struct overlay_panel led_boards_panel = {
    "LED Boards",
    led_boards_panel_draw,
    NULL,
    300.0f,
    180.0f,
    false,
};

static void screen_resize_panel_draw(void *ctx)
{
    struct gfx_screen_resize_config *screenresize;
    struct gfx_screen_resize_status status;

    (void) ctx;

    screenresize = gfx_screen_resize_get_runtime_config();

    if (!gfx_screen_resize_runtime_is_available() || screenresize == NULL) {
        ImGui::TextUnformatted("Screen resize not available");
        return;
    }

    memset(&status, 0, sizeof(status));

    if (gfx_screen_resize_get_runtime_status(&status)) {
        ImGui::Text(
                "BackBuffer: %d x %d",
                status.backbuffer_width,
                status.backbuffer_height);
        ImGui::Text(
                "Display:    %d x %d",
                status.display_width,
                status.display_height);
        ImGui::Text(
                "Content:    %d x %d @ (%d, %d)",
                status.content_width,
                status.content_height,
                status.content_left,
                status.content_top);

        if (status.auto_fit_active) {
            ImGui::TextColored(
                    ImVec4(0.4f, 0.8f, 1.0f, 1.0f),
                    "Auto fit active while Screen Resize is disabled");
        }

        ImGui::Separator();
    }

    ImGui::Checkbox("Enable##screenresize", &screenresize->enable);
    ImGui::Checkbox(
            "Keep Aspect##screenresize",
            &screenresize->keep_aspect_ratio);

    if (screenresize->keep_aspect_ratio) {
        if (ImGui::DragFloat(
                    "Scale",
                    &screenresize->scale_x,
                    0.01f,
                    1.0f / 3.0f,
                    3.0f,
                    "%.2f",
                    ImGuiSliderFlags_AlwaysClamp)) {
            screenresize->scale_y = screenresize->scale_x;
        }
    } else {
        ImGui::DragFloat(
                "Scale X",
                &screenresize->scale_x,
                0.01f,
                1.0f / 3.0f,
                3.0f,
                "%.2f",
                ImGuiSliderFlags_AlwaysClamp);
        ImGui::DragFloat(
                "Scale Y",
                &screenresize->scale_y,
                0.01f,
                1.0f / 3.0f,
                3.0f,
                "%.2f",
                ImGuiSliderFlags_AlwaysClamp);
    }

    ImGui::DragInt("Offset X", &screenresize->offset_x, 1.0f, -2048, 2048);
    ImGui::DragInt("Offset Y", &screenresize->offset_y, 1.0f, -2048, 2048);
    ImGui::Checkbox(
            "Linear Filter##screenresize",
            &screenresize->linear_filter);

    if (ImGui::Button("Reset Resize")) {
        screenresize->enable = false;
        screenresize->scale_x = 1.0f;
        screenresize->scale_y = 1.0f;
        screenresize->offset_x = 0;
        screenresize->offset_y = 0;
        screenresize->linear_filter = true;
        screenresize->keep_aspect_ratio = false;
    }
}

static const struct overlay_panel screen_resize_panel = {
    "Screen Resize",
    screen_resize_panel_draw,
    NULL,
    380.0f,
    260.0f,
    false,
};

static void chusan_card_panel_init(void)
{
    char key_path[MAX_PATH];
    char mapping_name[64];
    DWORD error;

    if (chusan_card_panel.initialized) {
        return;
    }

    memset(&chusan_card_panel, 0, sizeof(chusan_card_panel));
    chusan_card_panel_get_key_path(key_path, sizeof(key_path));
    card_overlay_ipc_format_name(mapping_name, sizeof(mapping_name), key_path);

    chusan_card_panel.mapping = CreateFileMappingA(
            INVALID_HANDLE_VALUE,
            NULL,
            PAGE_READWRITE,
            0,
            sizeof(*chusan_card_panel.shared),
            mapping_name);

    if (chusan_card_panel.mapping == NULL) {
        chusan_card_panel.initialized = true;
        return;
    }

    error = GetLastError();
    chusan_card_panel.shared = (struct card_overlay_ipc_shared *) MapViewOfFile(
            chusan_card_panel.mapping,
            FILE_MAP_ALL_ACCESS,
            0,
            0,
            sizeof(*chusan_card_panel.shared));

    if (chusan_card_panel.shared == NULL) {
        CloseHandle(chusan_card_panel.mapping);
        chusan_card_panel.mapping = NULL;
        chusan_card_panel.initialized = true;
        return;
    }

    if (error != ERROR_ALREADY_EXISTS) {
        memset(chusan_card_panel.shared, 0, sizeof(*chusan_card_panel.shared));
    }

    chusan_card_panel.last_status_seq = chusan_card_panel.shared->status_seq;
    chusan_card_panel.initialized = true;
}

static void chusan_card_panel_get_key_path(char *path, size_t count)
{
    DWORD result;

    if (path == NULL || count == 0) {
        return;
    }

    result = GetCurrentDirectoryA((DWORD) count, path);

    if (result == 0 || result >= count) {
        strncpy(path, ".", count - 1);
        path[count - 1] = '\0';
    }
}

static void chusan_card_panel_send_command(LONG command_type, const char *text)
{
    LONG seq;

    chusan_card_panel_init();

    if (chusan_card_panel.shared == NULL) {
        dprintf("Chusan overlay: Card panel shared memory unavailable\n");
        return;
    }

    chusan_card_panel.shared->command_type = command_type;

    if (text != NULL) {
        strncpy(
                chusan_card_panel.shared->command_text,
                text,
                sizeof(chusan_card_panel.shared->command_text) - 1);
        chusan_card_panel.shared->command_text[
                sizeof(chusan_card_panel.shared->command_text) - 1] = '\0';
    } else {
        chusan_card_panel.shared->command_text[0] = '\0';
    }

    seq = InterlockedIncrement(&chusan_card_panel.shared->command_seq);
    InterlockedExchange(&chusan_card_panel.shared->command_ack, seq - 1);
}

static void chusan_card_panel_send_reader_control_command(
        LONG id,
        LONG value,
        const char *text)
{
    LONG seq;

    chusan_card_panel_init();

    if (chusan_card_panel.shared == NULL) {
        dprintf("Chusan overlay: Card panel shared memory unavailable\n");
        return;
    }

    chusan_card_panel.shared->reader_control_command_id = id;
    chusan_card_panel.shared->reader_control_command_value = value;
    if (text != NULL) {
        strncpy(
                chusan_card_panel.shared->reader_control_command_text,
                text,
                sizeof(chusan_card_panel.shared->reader_control_command_text) - 1);
        chusan_card_panel.shared->reader_control_command_text[
                sizeof(chusan_card_panel.shared->reader_control_command_text) - 1] = '\0';
    } else {
        chusan_card_panel.shared->reader_control_command_text[0] = '\0';
    }
    seq = InterlockedIncrement(&chusan_card_panel.shared->reader_control_command_seq);
    InterlockedExchange(&chusan_card_panel.shared->reader_control_command_ack, seq - 1);
}

static char *chusan_card_panel_get_reader_text_value(
        LONG id,
        const char *initial_text)
{
    size_t slot;

    for (slot = 0; slot < _countof(chusan_card_panel.reader_control_text_ids); slot++) {
        if (chusan_card_panel.reader_control_text_ids[slot] == id) {
            return chusan_card_panel.reader_control_text[slot];
        }
    }

    for (slot = 0; slot < _countof(chusan_card_panel.reader_control_text_ids); slot++) {
        if (chusan_card_panel.reader_control_text_ids[slot] == 0) {
            chusan_card_panel.reader_control_text_ids[slot] = id;
            if (initial_text != NULL) {
                strncpy(
                        chusan_card_panel.reader_control_text[slot],
                        initial_text,
                        sizeof(chusan_card_panel.reader_control_text[slot]) - 1);
                chusan_card_panel.reader_control_text[slot][
                        sizeof(chusan_card_panel.reader_control_text[slot]) - 1] = '\0';
            } else {
                chusan_card_panel.reader_control_text[slot][0] = '\0';
            }
            return chusan_card_panel.reader_control_text[slot];
        }
    }

    if (initial_text != NULL) {
        strncpy(
                chusan_card_panel.reader_control_text[0],
                initial_text,
                sizeof(chusan_card_panel.reader_control_text[0]) - 1);
        chusan_card_panel.reader_control_text[0][
                sizeof(chusan_card_panel.reader_control_text[0]) - 1] = '\0';
    } else {
        chusan_card_panel.reader_control_text[0][0] = '\0';
    }

    chusan_card_panel.reader_control_text_ids[0] = id;
    return chusan_card_panel.reader_control_text[0];
}

static const char *chusan_card_type_name(LONG type)
{
    switch (type) {
    case CARD_OVERLAY_CARD_AIME:
        return "Aime";

    case CARD_OVERLAY_CARD_FELICA:
        return "FeliCa";

    case CARD_OVERLAY_CARD_MIFARE:
        return "Mifare";

    default:
        return "Idle";
    }
}

static const char *chusan_card_source_name(LONG source)
{
    switch (source) {
    case CARD_OVERLAY_SOURCE_FILE:
        return "File";

    case CARD_OVERLAY_SOURCE_REMOTE:
        return "Remote";

    case CARD_OVERLAY_SOURCE_MANUAL:
        return "Manual";

    case CARD_OVERLAY_SOURCE_GENERATED:
        return "Random";

    case CARD_OVERLAY_SOURCE_IO:
        return "IO";

    default:
        return "None";
    }
}

static const char *chusan_card_primary_label(LONG type, LONG source)
{
    (void) source;

    switch (type) {
    case CARD_OVERLAY_CARD_FELICA:
        return "IDm";

    case CARD_OVERLAY_CARD_MIFARE:
        return "Card ID";

    case CARD_OVERLAY_CARD_AIME:
        return "Card ID";

    default:
        return "Primary";
    }
}

static const char *chusan_card_secondary_label(LONG type, LONG source)
{
    (void) source;

    if (type == CARD_OVERLAY_CARD_FELICA) {
        return "PMm";
    }

    return NULL;
}

static ImVec4 chusan_card_type_color(LONG type)
{
    switch (type) {
    case CARD_OVERLAY_CARD_AIME:
        return ImVec4(0.20f, 0.75f, 1.0f, 1.0f);

    case CARD_OVERLAY_CARD_FELICA:
        return ImVec4(1.0f, 0.35f, 0.55f, 1.0f);

    case CARD_OVERLAY_CARD_MIFARE:
        return ImVec4(0.55f, 1.0f, 0.35f, 1.0f);

    default:
        return ImVec4(0.70f, 0.70f, 0.70f, 1.0f);
    }
}

static bool chusan_card_file_text_visible(const char *text)
{
    if (text == NULL || text[0] == '\0') {
        return false;
    }

    return strcmp(text, "(missing)") != 0
        && strcmp(text, "(unknown)") != 0;
}

static void chusan_card_panel_draw_vfd_display(
        const char *text,
        bool screen_on,
        uint8_t brightness)
{
    ImDrawList *draw_list;
    ImVec2 origin;
    ImVec2 size;
    ImVec2 max;
    ImVec2 text_min;
    ImVec2 text_max;
    ImU32 frame_col;
    ImU32 bg_col;
    ImU32 dot_col;
    ImU32 glow_col;
    ImU32 text_col;
    ImU32 divider_col;
    float alpha;
    float x;
    float y;
    const char *display_text;
    const char *line2;
    char line1_buf[81];
    char line2_buf[81];
    size_t text_len;
    size_t split;
    float line_height;

    size = ImVec2(ImGui::GetContentRegionAvail().x, 96.0f);

    if (size.x < 180.0f) {
        size.x = 180.0f;
    }

    origin = ImGui::GetCursorScreenPos();
    max = ImVec2(origin.x + size.x, origin.y + size.y);
    draw_list = ImGui::GetWindowDrawList();
    display_text = (text != NULL && text[0] != '\0') ? text : "NO SIGNAL";
    line2 = NULL;
    line1_buf[0] = '\0';
    line2_buf[0] = '\0';

    alpha = screen_on ? (0.25f + (brightness > 4 ? 4.0f : brightness) * 0.15f) : 0.10f;

    if (alpha > 0.90f) {
        alpha = 0.90f;
    }

    frame_col = IM_COL32(60, 88, 70, 255);
    bg_col = IM_COL32(6, 20, 12, screen_on ? 255 : 230);
    dot_col = IM_COL32(
            90,
            255,
            150,
            screen_on ? (int) (alpha * 44.0f) : 10);
    glow_col = IM_COL32(
            60,
            160,
            100,
            screen_on ? (int) (alpha * 84.0f) : 10);
    text_col = IM_COL32(
            190,
            255,
            220,
            screen_on ? (int) (alpha * 255.0f) : 56);
    divider_col = IM_COL32(
            100,
            220,
            150,
            screen_on ? (int) (alpha * 72.0f) : 14);

    text_len = strlen(display_text);
    split = text_len;

    if (split > 40) {
        split = 40;

        while (split > 0 && display_text[split] != ' ') {
            split--;
        }

        if (split == 0) {
            split = 40;
        }
    }

    if (split < text_len) {
        memcpy(line1_buf, display_text, split);
        line1_buf[split] = '\0';

        while (display_text[split] == ' ') {
            split++;
        }

        strncpy(line2_buf, display_text + split, sizeof(line2_buf) - 1);
        line2_buf[sizeof(line2_buf) - 1] = '\0';
        display_text = line1_buf;
        line2 = line2_buf;
    }

    draw_list->AddRectFilled(origin, max, bg_col, 6.0f);
    draw_list->AddRect(origin, max, frame_col, 6.0f, 0, 1.5f);
    draw_list->AddRectFilled(
            ImVec2(origin.x + 10.0f, origin.y + 12.0f),
            ImVec2(max.x - 10.0f, max.y - 12.0f),
            glow_col,
            4.0f);

    for (y = origin.y + 8.0f; y < max.y - 8.0f; y += 8.0f) {
        for (x = origin.x + 8.0f; x < max.x - 8.0f; x += 8.0f) {
            draw_list->AddCircleFilled(ImVec2(x, y), 1.1f, dot_col);
        }
    }

    text_min = ImVec2(origin.x + 16.0f, origin.y + 18.0f);
    text_max = ImVec2(max.x - 16.0f, max.y - 18.0f);
    line_height = ImGui::GetTextLineHeight();

    draw_list->AddLine(
            ImVec2(text_min.x, origin.y + size.y * 0.5f),
            ImVec2(text_max.x, origin.y + size.y * 0.5f),
            divider_col,
            1.0f);

    ImGui::PushClipRect(text_min, text_max, true);
    draw_list->AddText(text_min, text_col, display_text);
    if (line2 != NULL && line2[0] != '\0') {
        draw_list->AddText(
                ImVec2(text_min.x, text_min.y + line_height + 12.0f),
                text_col,
                line2);
    }
    ImGui::PopClipRect();

    ImGui::InvisibleButton("##vfd_display", size);
}

static void chusan_card_panel_draw(void *ctx)
{
    LONG active_type;
    LONG active_source;
    LONG active_present;
    LONG capabilities;
    LONG actions;
    LONG command_seq;
    LONG command_ack;
    LONG reader_control_command_seq;
    LONG reader_control_command_ack;
    LONG reader_control_count;
    bool has_declared_reader_controls;
    bool has_declared_reader_input;
    bool has_quick_actions;
    bool has_manual_actions;
    bool reader_radio_on;
    const char *primary_label;
    const char *secondary_label;
    const char *felica_idm;
    const char *felica_pmm;
    const char *felica_minime;
    const char *felica_real;
    const char *group_label;
    char current_group[OVERLAY_CONTROLS_GROUP_LEN];
    bool same_line;
    bool show_felica_rows;

    (void) ctx;

    chusan_card_panel_init();

    if (chusan_card_panel.shared == NULL) {
        ImGui::TextUnformatted("Card panel shared memory unavailable");
        return;
    }

    active_type = chusan_card_panel.shared->active_type;
    active_source = chusan_card_panel.shared->active_source;
    active_present = chusan_card_panel.shared->active_present;
    capabilities = chusan_card_panel.shared->capabilities;
    actions = chusan_card_panel.shared->actions;
    command_seq = chusan_card_panel.shared->command_seq;
    command_ack = chusan_card_panel.shared->command_ack;
    reader_control_command_seq = chusan_card_panel.shared->reader_control_command_seq;
    reader_control_command_ack = chusan_card_panel.shared->reader_control_command_ack;
    reader_control_count = chusan_card_panel.shared->reader_control_item_count;
    if (reader_control_count > OVERLAY_CONTROLS_MAX_ITEMS) {
        reader_control_count = OVERLAY_CONTROLS_MAX_ITEMS;
    }
    has_declared_reader_controls = reader_control_count > 0;
    has_declared_reader_input =
            chusan_card_panel.shared->reader_control_input_flags != 0
            || chusan_card_panel.shared->reader_control_input_label[0] != '\0'
            || chusan_card_panel.shared->reader_control_input_help[0] != '\0';
    reader_radio_on = chusan_card_panel.shared->aime_radio_on != 0;
    has_quick_actions = (actions & (CARD_OVERLAY_ACTION_SCAN_AIME_FILE
            | CARD_OVERLAY_ACTION_SCAN_FELICA_FILE
            | CARD_OVERLAY_ACTION_SCAN_MIFARE_FILE
            | CARD_OVERLAY_ACTION_RANDOM_FELICA)) != 0 && !has_declared_reader_controls;
    has_manual_actions = (actions & (CARD_OVERLAY_ACTION_SCAN_AUTO
            | CARD_OVERLAY_ACTION_SCAN_MANUAL_AIME
            | CARD_OVERLAY_ACTION_SCAN_MANUAL_FELICA
            | CARD_OVERLAY_ACTION_SCAN_MANUAL_MIFARE)) != 0 && !has_declared_reader_input;
    primary_label = chusan_card_primary_label(active_type, active_source);
    secondary_label = chusan_card_secondary_label(active_type, active_source);
    felica_idm = NULL;
    felica_pmm = NULL;
    felica_minime = NULL;
    felica_real = NULL;
    current_group[0] = '\0';
    show_felica_rows = active_type == CARD_OVERLAY_CARD_FELICA;

    if (show_felica_rows) {
        if (chusan_card_panel.shared->felica_idm[0] != '\0') {
            felica_idm = chusan_card_panel.shared->felica_idm;
        } else if (chusan_card_panel.shared->active_primary[0] != '\0') {
            felica_idm = chusan_card_panel.shared->active_primary;
        }

        if (chusan_card_panel.shared->felica_pmm[0] != '\0') {
            felica_pmm = chusan_card_panel.shared->felica_pmm;
        } else if (chusan_card_panel.shared->active_secondary[0] != '\0') {
            felica_pmm = chusan_card_panel.shared->active_secondary;
        }

        if (chusan_card_panel.shared->felica_minime_access_code[0] != '\0') {
            felica_minime = chusan_card_panel.shared->felica_minime_access_code;
        }

        if (chusan_card_panel.shared->felica_real_access_code[0] != '\0') {
            felica_real = chusan_card_panel.shared->felica_real_access_code;
        }
    }

    ImGui::TextUnformatted("Last Swipe");
    ImGui::Indent();
    ImGui::Text("Type:");
    ImGui::SameLine();
    ImGui::TextColored(chusan_card_type_color(active_type), "%s", chusan_card_type_name(active_type));
    ImGui::SameLine();
    ImGui::TextDisabled("[%s]", chusan_card_source_name(active_source));
    ImGui::Text("Present: %s", active_present ? "Yes" : "No");
    ImGui::Text("Reader LED:");
    ImGui::SameLine();
    ImGui::ColorButton(
            "##card_reader_led",
            slider_reader_led_color(),
            ImGuiColorEditFlags_NoTooltip | ImGuiColorEditFlags_NoPicker,
            ImVec2(28.0f, 18.0f));
    if (show_felica_rows) {
        ImGui::TextWrapped("IDm: %s", felica_idm != NULL ? felica_idm : "—");
        ImGui::TextWrapped("PMm: %s", felica_pmm != NULL ? felica_pmm : "—");
        if (felica_minime != NULL && felica_minime[0] != '\0') {
            ImGui::TextWrapped("Minime Access Code: %s", felica_minime);
        }
        if (felica_real != NULL && felica_real[0] != '\0') {
            ImGui::TextWrapped("Real Access Code: %s", felica_real);
        }
    } else {
        ImGui::TextWrapped(
                "%s: %s",
                primary_label,
                chusan_card_panel.shared->active_primary[0] != '\0'
                        ? chusan_card_panel.shared->active_primary
                        : "—");
        if (secondary_label != NULL
                && chusan_card_panel.shared->active_secondary[0] != '\0') {
            ImGui::TextWrapped(
                    "%s: %s",
                    secondary_label,
                    chusan_card_panel.shared->active_secondary);
        }
    }
    ImGui::Unindent();

    ImGui::Separator();
    if ((capabilities & CARD_OVERLAY_CAP_COMMANDS) != 0
            || has_declared_reader_controls
            || has_declared_reader_input) {
        if (has_declared_reader_input) {
            const char *reader_input_label;
            ImGuiInputTextFlags input_flags;

            reader_input_label =
                    chusan_card_panel.shared->reader_control_input_label[0] != '\0'
                    ? chusan_card_panel.shared->reader_control_input_label
                    : "Manual Swipe";
            input_flags = 0;

            if ((chusan_card_panel.shared->reader_control_input_flags
                    & CARD_OVERLAY_READER_INPUT_FLAG_HEX) != 0) {
                input_flags |= ImGuiInputTextFlags_CharsHexadecimal;
            }

            ImGui::TextUnformatted(reader_input_label);
            if (chusan_card_panel.shared->reader_control_input_help[0] != '\0') {
                ImGui::TextDisabled("%s", chusan_card_panel.shared->reader_control_input_help);
            }
            ImGui::SetNextItemWidth(-120.0f);
            ImGui::InputText(
                    "##reader_control_input",
                    chusan_card_panel.manual_text,
                    sizeof(chusan_card_panel.manual_text),
                    input_flags);
            ImGui::SameLine();
            if (ImGui::Button("Clear")) {
                chusan_card_panel.manual_text[0] = '\0';
            }
        }

        if (has_declared_reader_controls) {
            const char *reader_control_title;

            reader_control_title = chusan_card_panel.shared->reader_control_title[0] != '\0'
                    ? chusan_card_panel.shared->reader_control_title
                    : "Reader Controls";

            if (has_declared_reader_input) {
                ImGui::Separator();
            }
            ImGui::TextUnformatted(reader_control_title);
            same_line = false;

            for (LONG i = 0; i < reader_control_count; i++) {
                const struct overlay_control_item *item;

                item = &chusan_card_panel.shared->reader_controls[i];

                if (item->id == 0
                        || item->kind == OVERLAY_CONTROL_KIND_NONE
                        || item->label[0] == '\0') {
                    continue;
                }

                group_label = item->group[0] != '\0' ? item->group : NULL;

                if (group_label != NULL && strcmp(current_group, group_label) != 0) {
                    if (current_group[0] != '\0') {
                        ImGui::Spacing();
                    }

                    ImGui::SeparatorText(group_label);
                    strncpy(current_group, group_label, sizeof(current_group) - 1);
                    current_group[sizeof(current_group) - 1] = '\0';
                    same_line = false;
                }

                ImGui::PushID(item->id != 0 ? item->id : i + 1);

                if (same_line) {
                    ImGui::SameLine();
                }

                if (item->kind == OVERLAY_CONTROL_KIND_BUTTON) {
                    if (ImGui::Button(item->label)) {
                        chusan_card_panel_send_reader_control_command(
                                item->id,
                                1,
                                has_declared_reader_input ? chusan_card_panel.manual_text : NULL);
                    }
                } else if (item->kind == OVERLAY_CONTROL_KIND_TOGGLE) {
                    bool value;

                    value = item->value != 0;

                    if (ImGui::Checkbox(item->label, &value)) {
                        chusan_card_panel_send_reader_control_command(
                                item->id,
                                value ? 1 : 0,
                                has_declared_reader_input ? chusan_card_panel.manual_text : NULL);
                    }
                } else if (item->kind == OVERLAY_CONTROL_KIND_RADIO) {
                    std::vector<std::string> options;

                    options = chusan_controls_panel_split_options(item->text);

                    if (!options.empty()) {
                        int value;

                        value = item->value;

                        if (value < item->min_value) {
                            value = item->min_value;
                        }

                        if (value > item->max_value) {
                            value = item->max_value;
                        }

                        if ((size_t) (value - item->min_value) >= options.size()) {
                            value = item->min_value;
                        }

                        ImGui::SetNextItemWidth(220.0f);
                        if (ImGui::BeginCombo(
                                    item->label,
                                    options[(size_t) (value - item->min_value)].c_str())) {
                            for (LONG option_index = item->min_value;
                                    option_index <= item->max_value;
                                    option_index++) {
                                size_t text_index;
                                bool selected;

                                text_index = (size_t) (option_index - item->min_value);

                                if (text_index >= options.size()) {
                                    break;
                                }

                                selected = option_index == value;

                                if (ImGui::Selectable(options[text_index].c_str(), selected)) {
                                    chusan_card_panel_send_reader_control_command(
                                            item->id,
                                            option_index,
                                            has_declared_reader_input ?
                                                    chusan_card_panel.manual_text :
                                                    NULL);
                                    value = option_index;
                                }

                                if (selected) {
                                    ImGui::SetItemDefaultFocus();
                                }
                            }

                            ImGui::EndCombo();
                        }
                    } else if (ImGui::RadioButton(item->label, item->value != 0)) {
                        chusan_card_panel_send_reader_control_command(
                                item->id,
                                1,
                                has_declared_reader_input ? chusan_card_panel.manual_text : NULL);
                    }
                } else if (item->kind == OVERLAY_CONTROL_KIND_SLIDER) {
                    int value;
                    int min_value;
                    int max_value;

                    value = item->value;
                    min_value = item->min_value;
                    max_value = item->max_value;

                    if (min_value == max_value) {
                        min_value = 0;
                        max_value = 100;
                    } else if (min_value > max_value) {
                        int tmp = min_value;
                        min_value = max_value;
                        max_value = tmp;
                    }

                    ImGui::SetNextItemWidth(220.0f);
                    if (ImGui::SliderInt(item->label, &value, min_value, max_value)) {
                        chusan_card_panel_send_reader_control_command(
                                item->id,
                                value,
                                has_declared_reader_input ? chusan_card_panel.manual_text : NULL);
                    }
                } else if (item->kind == OVERLAY_CONTROL_KIND_TEXT) {
                    char *text_value;
                    ImGuiInputTextFlags input_flags;
                    bool read_only;

                    text_value = chusan_card_panel_get_reader_text_value(item->id, item->text);
                    input_flags = 0;
                    read_only = (item->flags & OVERLAY_CONTROL_FLAG_READ_ONLY) != 0;

                    if ((item->flags & OVERLAY_CONTROL_FLAG_HEX) != 0) {
                        input_flags |= ImGuiInputTextFlags_CharsHexadecimal;
                    }

                    if (read_only) {
                        input_flags |= ImGuiInputTextFlags_ReadOnly;
                    }

                    ImGui::SetNextItemWidth(-90.0f);
                    ImGui::InputText("##reader_text", text_value, OVERLAY_CONTROLS_TEXT_LEN, input_flags);

                    if (!read_only) {
                        ImGui::SameLine();
                        if (ImGui::Button(item->label)) {
                            chusan_card_panel_send_reader_control_command(item->id, 0, text_value);
                        }
                    } else {
                        ImGui::SameLine();
                        ImGui::TextDisabled("%s", item->label);
                    }
                }

                if (item->help[0] != '\0') {
                    ImGui::TextDisabled("%s", item->help);
                    ImGui::PopID();
                    same_line = false;
                    continue;
                }

                ImGui::PopID();
                same_line = item->kind == OVERLAY_CONTROL_KIND_BUTTON
                        || item->kind == OVERLAY_CONTROL_KIND_TOGGLE
                        || item->kind == OVERLAY_CONTROL_KIND_RADIO;
            }

            if (reader_control_command_seq != reader_control_command_ack) {
                if (same_line) {
                    ImGui::SameLine();
                }

                ImGui::TextDisabled("pending...");
            }

            if (chusan_card_panel.shared->reader_control_status[0] != '\0') {
                ImGui::TextWrapped("%s", chusan_card_panel.shared->reader_control_status);
            }
        }

        if (has_quick_actions) {
            if (has_declared_reader_controls) {
                ImGui::Separator();
            }

            ImGui::TextUnformatted("Quick Swipe");
            same_line = false;
            if (!reader_radio_on) {
                ImGui::BeginDisabled();
            }
            if ((actions & CARD_OVERLAY_ACTION_SCAN_AIME_FILE) != 0) {
                if (same_line) {
                    ImGui::SameLine();
                }
                if (ImGui::Button("Aime File")) {
                    chusan_card_panel_send_command(CARD_OVERLAY_CMD_SCAN_AIME_FILE, NULL);
                }
                same_line = true;
            }
            if ((actions & CARD_OVERLAY_ACTION_SCAN_FELICA_FILE) != 0) {
                if (same_line) {
                    ImGui::SameLine();
                }
                if (ImGui::Button("FeliCa File")) {
                    chusan_card_panel_send_command(CARD_OVERLAY_CMD_SCAN_FELICA_FILE, NULL);
                }
                same_line = true;
            }
            if ((actions & CARD_OVERLAY_ACTION_SCAN_MIFARE_FILE) != 0) {
                if (same_line) {
                    ImGui::SameLine();
                }
                if (ImGui::Button("Mifare File")) {
                    chusan_card_panel_send_command(CARD_OVERLAY_CMD_SCAN_MIFARE_FILE, NULL);
                }
                same_line = true;
            }
            if ((actions & CARD_OVERLAY_ACTION_RANDOM_FELICA) != 0) {
                if (same_line) {
                    ImGui::SameLine();
                }
                if (ImGui::Button("Rand FeliCa")) {
                    chusan_card_panel_send_command(CARD_OVERLAY_CMD_RANDOM_FELICA, NULL);
                }
                same_line = true;
            }
            if (!reader_radio_on) {
                ImGui::EndDisabled();
            }
        }

        if (has_manual_actions) {
            ImGui::Separator();
            ImGui::TextUnformatted("Manual Swipe");
            if (!reader_radio_on) {
                ImGui::BeginDisabled();
            }
            ImGui::SetNextItemWidth(-120.0f);
            ImGui::InputText(
                    "##manual_card_hex",
                    chusan_card_panel.manual_text,
                    sizeof(chusan_card_panel.manual_text),
                    ImGuiInputTextFlags_CharsHexadecimal);
            if (!reader_radio_on) {
                ImGui::EndDisabled();
            }
        }
        if (has_manual_actions) {
            same_line = false;
            if (!reader_radio_on) {
                ImGui::BeginDisabled();
            }
            if ((actions & CARD_OVERLAY_ACTION_SCAN_AUTO) != 0) {
                ImGui::SameLine();
                if (ImGui::Button("Swipe Auto")) {
                    chusan_card_panel_send_command(
                            CARD_OVERLAY_CMD_SCAN_AUTO,
                            chusan_card_panel.manual_text);
                }
                same_line = true;
            }
            if ((actions & CARD_OVERLAY_ACTION_SCAN_MANUAL_AIME) != 0) {
                if (same_line) {
                    ImGui::SameLine();
                }
                if (ImGui::Button("Manual Aime")) {
                    chusan_card_panel_send_command(
                            CARD_OVERLAY_CMD_SCAN_MANUAL_AIME,
                            chusan_card_panel.manual_text);
                }
                same_line = true;
            }
            if ((actions & CARD_OVERLAY_ACTION_SCAN_MANUAL_FELICA) != 0) {
                if (same_line) {
                    ImGui::SameLine();
                }
                if (ImGui::Button("Manual FeliCa")) {
                    chusan_card_panel_send_command(
                            CARD_OVERLAY_CMD_SCAN_MANUAL_FELICA,
                            chusan_card_panel.manual_text);
                }
                same_line = true;
            }
            if ((actions & CARD_OVERLAY_ACTION_SCAN_MANUAL_MIFARE) != 0) {
                if (same_line) {
                    ImGui::SameLine();
                }
                if (ImGui::Button("Manual Mifare")) {
                    chusan_card_panel_send_command(
                            CARD_OVERLAY_CMD_SCAN_MANUAL_MIFARE,
                            chusan_card_panel.manual_text);
                }
                same_line = true;
            }
            if (same_line) {
                ImGui::SameLine();
            }
            if (ImGui::Button("Clear")) {
                chusan_card_panel.manual_text[0] = '\0';
            }
            same_line = true;
            if (!reader_radio_on) {
                ImGui::EndDisabled();
                ImGui::TextDisabled("Reader radio is off");
            }
        }
        if ((has_quick_actions || has_manual_actions) && command_seq != command_ack) {
            ImGui::SameLine();
            ImGui::TextDisabled("pending...");
        }
    } else {
        ImGui::TextDisabled("This Aime plugin is display-only. Swipe buttons are hidden.");
    }

    ImGui::Separator();
    ImGui::TextUnformatted("Configured Files");
    ImGui::Indent();
    if (chusan_card_file_text_visible(chusan_card_panel.shared->aime_file)) {
        ImGui::TextWrapped("Aime Path: %s", chusan_card_panel.shared->aime_path);
        ImGui::TextWrapped("Aime: %s", chusan_card_panel.shared->aime_file);
    }
    if (chusan_card_file_text_visible(chusan_card_panel.shared->felica_file)) {
        ImGui::TextWrapped("FeliCa Path: %s", chusan_card_panel.shared->felica_path);
        ImGui::TextWrapped("FeliCa: %s", chusan_card_panel.shared->felica_file);
    }
    if (chusan_card_file_text_visible(chusan_card_panel.shared->mifare_file)) {
        ImGui::TextWrapped("Mifare Path: %s", chusan_card_panel.shared->mifare_path);
        ImGui::TextWrapped("Mifare: %s", chusan_card_panel.shared->mifare_file);
    }
    ImGui::Unindent();

    if (chusan_card_panel.shared->message[0] != '\0' && !show_felica_rows) {
        ImGui::Separator();
        ImGui::TextWrapped("Status: %s", chusan_card_panel.shared->message);
    }

    if (chusan_card_panel.shared->vfd_text[0] != '\0'
            || chusan_card_panel.shared->vfd_status_seq != 0) {
        ImGui::Separator();
        ImGui::TextUnformatted("VFD");
        chusan_card_panel_draw_vfd_display(
                chusan_card_panel.shared->vfd_text,
                chusan_card_panel.shared->vfd_screen_on != 0,
                (uint8_t) chusan_card_panel.shared->vfd_brightness);
        ImGui::Indent();
        ImGui::Text(
                "Encoding=%u Brightness=%u Screen=%u Scroll=%u Speed=%u",
                (unsigned int) chusan_card_panel.shared->vfd_encoding,
                (unsigned int) chusan_card_panel.shared->vfd_brightness,
                (unsigned int) chusan_card_panel.shared->vfd_screen_on,
                (unsigned int) chusan_card_panel.shared->vfd_scroll_enabled,
                (unsigned int) chusan_card_panel.shared->vfd_text_speed);
        ImGui::Text(
                "Cursor=(%u,%u) Window=(%u,%u)-(%u,%u)",
                (unsigned int) chusan_card_panel.shared->vfd_cursor_x,
                (unsigned int) chusan_card_panel.shared->vfd_cursor_y,
                (unsigned int) chusan_card_panel.shared->vfd_wnd_x0,
                (unsigned int) chusan_card_panel.shared->vfd_wnd_y0,
                (unsigned int) chusan_card_panel.shared->vfd_wnd_x1,
                (unsigned int) chusan_card_panel.shared->vfd_wnd_y1);
        ImGui::Unindent();
    }

    if (chusan_card_panel.shared->aime_extra_status_seq != 0) {
        ImGui::Separator();
        ImGui::TextUnformatted("Reader Extras");
        ImGui::Indent();
        ImGui::Text(
                "Radio=%s UpdateMode=%s HexStatus=0x%02X",
                chusan_card_panel.shared->aime_radio_on != 0 ? "ON" : "OFF",
                chusan_card_panel.shared->aime_update_mode != 0 ? "ON" : "OFF",
                (unsigned int) chusan_card_panel.shared->aime_hex_status);
        if (chusan_card_panel.shared->aime_last_hex[0] != '\0') {
            ImGui::TextWrapped("Last Hex: %s", chusan_card_panel.shared->aime_last_hex);
        }
        ImGui::Unindent();
    }
}

static const struct overlay_panel card_panel = {
    "Cards",
    chusan_card_panel_draw,
    NULL,
    520.0f,
    320.0f,
    false,
};

static void chusan_controls_panel_init(void)
{
    char mapping_name[64];

    chusan_controls_panel_get_mapping_name(mapping_name, sizeof(mapping_name));

    if (chusan_controls_panel.initialized
            && chusan_controls_panel.shared != NULL
            && strcmp(chusan_controls_panel.mapping_name, mapping_name) == 0) {
        return;
    }

    if (chusan_controls_panel.shared != NULL) {
        UnmapViewOfFile(chusan_controls_panel.shared);
        chusan_controls_panel.shared = NULL;
    }

    if (chusan_controls_panel.mapping != NULL) {
        CloseHandle(chusan_controls_panel.mapping);
        chusan_controls_panel.mapping = NULL;
    }

    memset(&chusan_controls_panel, 0, sizeof(chusan_controls_panel));
    strncpy(
            chusan_controls_panel.mapping_name,
            mapping_name,
            sizeof(chusan_controls_panel.mapping_name) - 1);
    chusan_controls_panel.mapping_name[
            sizeof(chusan_controls_panel.mapping_name) - 1] = '\0';

    chusan_controls_panel.mapping = OpenFileMappingA(
            FILE_MAP_ALL_ACCESS,
            FALSE,
            mapping_name);

    if (chusan_controls_panel.mapping == NULL) {
        chusan_controls_panel.initialized = false;
        return;
    }

    chusan_controls_panel.shared = (struct overlay_controls_ipc_shared *) MapViewOfFile(
            chusan_controls_panel.mapping,
            FILE_MAP_ALL_ACCESS,
            0,
            0,
            sizeof(*chusan_controls_panel.shared));

    if (chusan_controls_panel.shared == NULL) {
        CloseHandle(chusan_controls_panel.mapping);
        chusan_controls_panel.mapping = NULL;
        chusan_controls_panel.initialized = false;
        return;
    }

    chusan_controls_panel.initialized = true;
}

static void chusan_controls_panel_get_mapping_name(char *name, size_t count)
{
    const wchar_t *dll_path_w;
    char key_path[MAX_PATH];

    if (name == NULL || count == 0) {
        return;
    }

    dll_path_w = chuni_dll_get_path_w();

    if (dll_path_w != NULL && dll_path_w[0] != L'\0') {
        overlay_controls_ipc_format_name_w(name, count, dll_path_w);
        return;
    }

    chusan_controls_panel_get_key_path(key_path, sizeof(key_path));
    overlay_controls_ipc_format_name(name, count, key_path);
}

static void chusan_controls_panel_get_key_path(char *path, size_t count)
{
    DWORD result;

    if (path == NULL || count == 0) {
        return;
    }

    result = GetCurrentDirectoryA((DWORD) count, path);

    if (result == 0 || result >= count) {
        strncpy(path, ".", count - 1);
        path[count - 1] = '\0';
    }
}

static void chusan_controls_panel_send_command(
        LONG id,
        LONG value,
        const char *text)
{
    LONG seq;
    DWORD start;

    chusan_controls_panel_init();

    if (chusan_controls_panel.shared == NULL) {
        dprintf("Chusan overlay: Controls panel shared memory unavailable\n");
        return;
    }

    start = GetTickCount();
    while (chusan_controls_panel.shared->command_seq !=
            chusan_controls_panel.shared->command_ack) {
        if (GetTickCount() - start >= 250) {
            dprintf(
                    "Chusan overlay: plugin command overwrite after ack timeout "
                    "mapping=%s pending_seq=%ld pending_ack=%ld id=%ld value=%ld\n",
                    chusan_controls_panel.mapping_name,
                    chusan_controls_panel.shared->command_seq,
                    chusan_controls_panel.shared->command_ack,
                    id,
                    value);
            break;
        }

        Sleep(1);
    }

    chusan_controls_panel.shared->command_id = id;
    chusan_controls_panel.shared->command_value = value;
    if (text != NULL) {
        strncpy(
                chusan_controls_panel.shared->command_text,
                text,
                sizeof(chusan_controls_panel.shared->command_text) - 1);
        chusan_controls_panel.shared->command_text[
                sizeof(chusan_controls_panel.shared->command_text) - 1] = '\0';
    } else {
        chusan_controls_panel.shared->command_text[0] = '\0';
    }
    seq = InterlockedIncrement(&chusan_controls_panel.shared->command_seq);
    InterlockedExchange(&chusan_controls_panel.shared->command_ack, seq - 1);
    chusan_controls_panel.last_auto_refresh_tick = GetTickCount();
    dprintf(
            "Chusan overlay: plugin command mapping=%s id=%ld value=%ld seq=%ld\n",
            chusan_controls_panel.mapping_name,
            id,
            value,
            seq);
}

static char *chusan_controls_panel_get_text_value(
        LONG id,
        const char *initial_text)
{
    size_t slot;

    for (slot = 0; slot < _countof(chusan_controls_panel.text_ids); slot++) {
        if (chusan_controls_panel.text_ids[slot] == id) {
            return chusan_controls_panel.text_value[slot];
        }
    }

    for (slot = 0; slot < _countof(chusan_controls_panel.text_ids); slot++) {
        if (chusan_controls_panel.text_ids[slot] == 0) {
            chusan_controls_panel.text_ids[slot] = id;
            if (initial_text != NULL) {
                strncpy(
                        chusan_controls_panel.text_value[slot],
                        initial_text,
                        sizeof(chusan_controls_panel.text_value[slot]) - 1);
                chusan_controls_panel.text_value[slot][
                        sizeof(chusan_controls_panel.text_value[slot]) - 1] = '\0';
            } else {
                chusan_controls_panel.text_value[slot][0] = '\0';
            }
            return chusan_controls_panel.text_value[slot];
        }
    }

    if (initial_text != NULL) {
        strncpy(
                chusan_controls_panel.text_value[0],
                initial_text,
                sizeof(chusan_controls_panel.text_value[0]) - 1);
        chusan_controls_panel.text_value[0][
                sizeof(chusan_controls_panel.text_value[0]) - 1] = '\0';
    } else {
        chusan_controls_panel.text_value[0][0] = '\0';
    }

    chusan_controls_panel.text_ids[0] = id;
    return chusan_controls_panel.text_value[0];
}

static LONG *chusan_controls_panel_get_slider_value(
        LONG id,
        LONG source_value)
{
    size_t slot;

    for (slot = 0; slot < _countof(chusan_controls_panel.slider_ids); slot++) {
        if (chusan_controls_panel.slider_ids[slot] == id) {
            if (chusan_controls_panel.slider_source_value[slot] != source_value &&
                    chusan_controls_panel.slider_value[slot] ==
                            chusan_controls_panel.slider_source_value[slot]) {
                chusan_controls_panel.slider_value[slot] = source_value;
            }

            chusan_controls_panel.slider_source_value[slot] = source_value;
            return &chusan_controls_panel.slider_value[slot];
        }
    }

    for (slot = 0; slot < _countof(chusan_controls_panel.slider_ids); slot++) {
        if (chusan_controls_panel.slider_ids[slot] == 0) {
            chusan_controls_panel.slider_ids[slot] = id;
            chusan_controls_panel.slider_value[slot] = source_value;
            chusan_controls_panel.slider_source_value[slot] = source_value;
            return &chusan_controls_panel.slider_value[slot];
        }
    }

    chusan_controls_panel.slider_ids[0] = id;
    chusan_controls_panel.slider_value[0] = source_value;
    chusan_controls_panel.slider_source_value[0] = source_value;
    return &chusan_controls_panel.slider_value[0];
}

static bool chusan_controls_panel_split_group(
        const char *label,
        char *group,
        size_t group_count,
        const char **body)
{
    const char *sep;
    size_t group_len;

    if (group != NULL && group_count > 0) {
        group[0] = '\0';
    }

    if (body != NULL) {
        *body = label;
    }

    if (label == NULL || group == NULL || group_count == 0 || body == NULL) {
        return false;
    }

    sep = strstr(label, ": ");

    if (sep == NULL || sep == label) {
        return false;
    }

    group_len = (size_t) (sep - label);

    if (group_len >= group_count) {
        group_len = group_count - 1;
    }

    memcpy(group, label, group_len);
    group[group_len] = '\0';
    *body = sep + 2;

    return group[0] != '\0' && (*body)[0] != '\0';
}

static std::vector<std::string> chusan_controls_panel_split_options(
        const char *options)
{
    std::vector<std::string> result;
    const char *start;
    const char *cursor;

    if (options == NULL || options[0] == '\0') {
        return result;
    }

    start = options;
    cursor = options;

    while (true) {
        if (*cursor == '|' || *cursor == '\0') {
            if (cursor > start) {
                result.emplace_back(start, cursor - start);
            } else {
                result.emplace_back("");
            }

            if (*cursor == '\0') {
                break;
            }

            start = cursor + 1;
        }

        cursor++;
    }

    return result;
}

static void chusan_controls_panel_draw(void *ctx)
{
    LONG count;
    bool any;
    bool grouped_mux;
    bool warned_version;
    char current_group[OVERLAY_CONTROLS_GROUP_LEN];

    (void) ctx;

    chusan_controls_panel_init();

    if (chusan_controls_panel.shared == NULL) {
        ImGui::TextUnformatted("Plugin controls shared memory unavailable");
        return;
    }

    warned_version = chusan_controls_panel.shared->api_version != 0
            && chusan_controls_panel.shared->api_version != OVERLAY_CONTROLS_API_VERSION;
    grouped_mux = strcmp(chusan_controls_panel.shared->provider, "chuniio-mux") == 0;
    current_group[0] = '\0';

    if (chusan_controls_panel.shared->title[0] != '\0') {
        ImGui::TextUnformatted(chusan_controls_panel.shared->title);
        ImGui::Separator();
    }

    if (chusan_controls_panel.shared->provider[0] != '\0') {
        ImGui::Text("Source: %s", chusan_controls_panel.shared->provider);
    }

    if (warned_version) {
        ImGui::TextColored(
                ImVec4(1.0f, 0.85f, 0.2f, 1.0f),
                "Protocol version mismatch: overlay=%d plugin=%ld",
                OVERLAY_CONTROLS_API_VERSION,
                chusan_controls_panel.shared->api_version);
    }

    if (chusan_controls_panel.shared->provider[0] != '\0' || warned_version) {
        ImGui::Separator();
    }

    count = chusan_controls_panel.shared->item_count;

    if (count <= 0) {
        ImGui::TextUnformatted("No plugin-declared controls");
        return;
    }

    if (count > OVERLAY_CONTROLS_MAX_ITEMS) {
        count = OVERLAY_CONTROLS_MAX_ITEMS;
    }

    {
        bool focused;
        bool should_refresh;
        DWORD now;

        focused = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows);
        should_refresh = ImGui::IsWindowAppearing() ||
                (focused && !chusan_controls_panel.window_focused);
        now = GetTickCount();

        if (should_refresh &&
                now - chusan_controls_panel.last_auto_refresh_tick > 1000) {
            for (LONG i = 0; i < count; i++) {
                const struct overlay_control_item *item;

                item = &chusan_controls_panel.shared->items[i];

                if (item->kind == OVERLAY_CONTROL_KIND_BUTTON &&
                        strcmp(item->label, "Refresh Settings") == 0) {
                    chusan_controls_panel_send_command(item->id, 1, NULL);
                    chusan_controls_panel.last_auto_refresh_tick = now;
                    break;
                }
            }
        }

        chusan_controls_panel.window_focused = focused;
    }

    any = false;
    current_group[0] = '\0';

    for (LONG i = 0; i < count; i++) {
        const char *display_label;
        const char *group;
        const char *label;
        const struct overlay_control_item *item;
        char parsed_group[OVERLAY_CONTROLS_GROUP_LEN];
        bool read_only;

        item = &chusan_controls_panel.shared->items[i];

        if (item->id == 0 || item->kind == OVERLAY_CONTROL_KIND_NONE || item->label[0] == '\0') {
            continue;
        }

        any = true;
        label = item->label;
        display_label = label[0] != '\0' ? label : "(unnamed)";
        group = item->group[0] != '\0' ? item->group : NULL;
        parsed_group[0] = '\0';
        read_only = (item->flags & OVERLAY_CONTROL_FLAG_READ_ONLY) != 0;

        if (group == NULL &&
                grouped_mux &&
                chusan_controls_panel_split_group(
                        item->label,
                        parsed_group,
                        sizeof(parsed_group),
                        &label)) {
            group = parsed_group;
            display_label = label[0] != '\0' ? label : "(unnamed)";
        }

        if (group != NULL && group[0] != '\0') {
            if (strcmp(current_group, group) != 0) {
                if (current_group[0] != '\0') {
                    ImGui::Spacing();
                }

                ImGui::SeparatorText(group);
                strncpy(current_group, group, sizeof(current_group) - 1);
                current_group[sizeof(current_group) - 1] = '\0';
            }
        }

        ImGui::PushID(item->id != 0 ? item->id : i + 1);

        if (item->kind == OVERLAY_CONTROL_KIND_BUTTON) {
            if (read_only) {
                ImGui::BeginDisabled();
            }

            if (ImGui::Button(display_label) && !read_only) {
                chusan_controls_panel_send_command(item->id, 1, NULL);
            }

            if (read_only) {
                ImGui::EndDisabled();
            }
        } else if (item->kind == OVERLAY_CONTROL_KIND_TOGGLE) {
            bool value;

            value = item->value != 0;

            if (read_only) {
                ImGui::BeginDisabled();
            }

            if (ImGui::Checkbox(display_label, &value) && !read_only) {
                chusan_controls_panel_send_command(item->id, value ? 1 : 0, NULL);
            }

            if (read_only) {
                ImGui::EndDisabled();
            }
        } else if (item->kind == OVERLAY_CONTROL_KIND_RADIO) {
            std::vector<std::string> options;

            if (read_only) {
                ImGui::BeginDisabled();
            }

            options = chusan_controls_panel_split_options(item->text);

            if (!options.empty()) {
                int value;

                value = item->value;

                if (value < item->min_value) {
                    value = item->min_value;
                }

                if (value > item->max_value) {
                    value = item->max_value;
                }

                if ((size_t) (value - item->min_value) >= options.size()) {
                    value = item->min_value;
                }

                ImGui::SetNextItemWidth(220.0f);
                if (ImGui::BeginCombo(
                            display_label,
                            options[(size_t) (value - item->min_value)].c_str())) {
                    for (LONG option_index = item->min_value;
                            option_index <= item->max_value;
                            option_index++) {
                        size_t text_index;
                        bool selected;

                        text_index = (size_t) (option_index - item->min_value);

                        if (text_index >= options.size()) {
                            break;
                        }

                        selected = option_index == value;

                        if (ImGui::Selectable(options[text_index].c_str(), selected) &&
                                !read_only) {
                            chusan_controls_panel_send_command(
                                    item->id,
                                    option_index,
                                    NULL);
                            value = option_index;
                        }

                        if (selected) {
                            ImGui::SetItemDefaultFocus();
                        }
                    }

                    ImGui::EndCombo();
                }
            } else if (ImGui::RadioButton(display_label, item->value != 0) && !read_only) {
                chusan_controls_panel_send_command(item->id, 1, NULL);
            }

            if (read_only) {
                ImGui::EndDisabled();
            }
        } else if (item->kind == OVERLAY_CONTROL_KIND_SLIDER) {
            LONG *pending_value;
            int value;
            int min_value;
            int max_value;

            pending_value = chusan_controls_panel_get_slider_value(
                    item->id,
                    item->value);
            value = (int) *pending_value;
            min_value = item->min_value;
            max_value = item->max_value;

            if (min_value == max_value) {
                min_value = 0;
                max_value = 100;
            } else if (min_value > max_value) {
                int tmp = min_value;
                min_value = max_value;
                max_value = tmp;
            }

            if (read_only) {
                ImGui::BeginDisabled();
            }

            ImGui::SetNextItemWidth(220.0f);
            if (ImGui::SliderInt(display_label, &value, min_value, max_value) && !read_only) {
                *pending_value = value;
            }

            if (!read_only &&
                    ImGui::IsItemDeactivatedAfterEdit() &&
                    *pending_value != item->value) {
                chusan_controls_panel_send_command(item->id, *pending_value, NULL);
            } else if (!ImGui::IsItemActive() && !ImGui::IsItemDeactivated()) {
                *pending_value = item->value;
            }

            if (read_only) {
                ImGui::EndDisabled();
            }
        } else if (item->kind == OVERLAY_CONTROL_KIND_TEXT) {
            char *text_value;
            ImGuiInputTextFlags input_flags;

            text_value = chusan_controls_panel_get_text_value(item->id, item->text);
            input_flags = 0;

            if ((item->flags & OVERLAY_CONTROL_FLAG_HEX) != 0) {
                input_flags |= ImGuiInputTextFlags_CharsHexadecimal;
            }

            if (read_only) {
                input_flags |= ImGuiInputTextFlags_ReadOnly;
            }

            ImGui::TextUnformatted(display_label);
            ImGui::SetNextItemWidth(-90.0f);
            ImGui::InputText("##plugin_text", text_value, OVERLAY_CONTROLS_TEXT_LEN, input_flags);

            if (!read_only) {
                ImGui::SameLine();
                if (ImGui::Button("Apply")) {
                    chusan_controls_panel_send_command(item->id, 0, text_value);
                }
            }
        } else {
            ImGui::TextDisabled("Unsupported control kind %ld: %s", item->kind, display_label);
        }

        if (item->help[0] != '\0') {
            ImGui::TextDisabled("%s", item->help);
        }

        ImGui::PopID();
    }

    if (!any) {
        ImGui::TextUnformatted("No plugin-declared controls");
    }

    if (chusan_controls_panel.shared->status[0] != '\0') {
        ImGui::Separator();
        ImGui::TextWrapped("Status: %s", chusan_controls_panel.shared->status);
    }
}

static const struct overlay_panel controls_panel = {
    "Plugin Controls",
    chusan_controls_panel_draw,
    NULL,
    420.0f,
    220.0f,
    false,
};

extern "C" void chusan_panel_register(void)
{
    overlay_panel_register(&chusan_status_panel);
    overlay_panel_register(&jvs_input_panel);
    overlay_panel_register(&cab_leds_panel);
    overlay_panel_register(&slider_panel);
    overlay_panel_register(&led_boards_panel);
    overlay_panel_register(&screen_resize_panel);
    overlay_panel_register(&card_panel);
    overlay_panel_register(&controls_panel);
    chusan_play_stats_register_panel();
}
