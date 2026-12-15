#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

#include <stdarg.h>
#include "util/dprintf.h"
#include "util/cab_led_ipc.h"
#include "util/card_overlay_ipc.h"
#include "util/env.h"
#include "util/inject_log_ipc.h"
#include "util/overlay_controls_ipc.h"
#include "util/reader_led_ipc.h"
#include "util/screen_resize_ipc.h"
#include "util/segatools-version.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>

#include <process.h>
#include <stdbool.h>
#include <stdint.h>

#include "chuniio/chuniio.h"
#include "chuniio/config.h"
#include "chuniio/brokenithm-web-client.h"
#include "chuniio/brokenithm-web-default-layout.h"
#include "chuniio/brokenithm-web-json5.h"
#include "chuniio/brokenithm-web-obs.h"
#include "chuniio/brokenithm-web-shell.h"

#ifdef HAVE_IMOBILEDEVICE
#include <libimobiledevice/libimobiledevice.h>
#endif

static bool check_keys(const uint8_t *keys, int n) {
    for (int i = 0; i < n; i++) {
        if (keys[i] == 0)
            break;
        if (GetAsyncKeyState(keys[i]) & 0x8000)
            return true;
    }
    return false;
}

static unsigned int __stdcall chuni_io_slider_thread_proc(void *ctx);
static unsigned int __stdcall chuni_io_android_thread_proc(void *ctx);
static unsigned int __stdcall chuni_io_web_thread_proc(void *ctx);
static void update_merged_inputs(void);
#ifdef HAVE_IMOBILEDEVICE
static void idevice_connection_handler(void *ctx);
static unsigned int __stdcall chuni_io_idevice_thread_proc(void *ctx);
#endif

static bool chuni_io_coin;
static uint16_t chuni_io_coins;
static HANDLE chuni_io_slider_thread;
static bool chuni_io_slider_stop_flag;
static HANDLE chuni_io_web_thread;
static struct chuni_io_config chuni_io_cfg;

#include "board/brokenithm-shm.h"
typedef struct IPCMemoryInfo IPCMemoryInfo;


enum BNI_FUNCTION_KEYS {
    COIN = 1,
    CARD = 2
};

static HANDLE FileMappingHandle;
IPCMemoryInfo *FileMapping;

struct brokenithm_overlay_controls_state {
    HANDLE mapping;
    struct overlay_controls_ipc_shared *shared;
    LONG last_command_seq;
    LONG command_busy;
    bool initialized;
};

static struct brokenithm_overlay_controls_state brokenithm_overlay_controls;

struct brokenithm_card_overlay_state {
    HANDLE mapping;
    struct card_overlay_ipc_shared *shared;
    char mapping_name[64];
    bool initialized;
};

struct brokenithm_reader_led_state {
    HANDLE mapping;
    struct reader_led_ipc_shared *shared;
    char mapping_name[64];
    bool initialized;
};

struct brokenithm_cab_led_state {
    HANDLE mapping;
    struct cab_led_ipc_shared *shared;
    char mapping_name[64];
    bool initialized;
};

struct brokenithm_plugin_controls_state {
    HANDLE mapping;
    struct overlay_controls_ipc_shared *shared;
    char mapping_name[64];
};

struct brokenithm_screen_resize_state {
    HANDLE mapping;
    struct screen_resize_ipc_shared *shared;
    char mapping_name[64];
    bool initialized;
};

struct brokenithm_log_state {
    HANDLE mapping;
    struct inject_log_ipc_shared *shared;
    char mapping_name[64];
    bool initialized;
};

struct brokenithm_json_writer {
    char *buf;
    size_t cap;
    size_t len;
};

static struct brokenithm_card_overlay_state brokenithm_card_overlay;
static struct brokenithm_reader_led_state brokenithm_reader_led;
static struct brokenithm_cab_led_state brokenithm_cab_led;
static struct brokenithm_plugin_controls_state brokenithm_plugin_controls;
static struct brokenithm_screen_resize_state brokenithm_screen_resize;
static struct brokenithm_log_state brokenithm_logs;

enum brokenithm_overlay_command_id {
    BROKENITHM_CMD_UDP_TOGGLE = 1,
    BROKENITHM_CMD_IOS_TOGGLE = 2,
    BROKENITHM_CMD_WEB_TOGGLE = 3,
    BROKENITHM_CMD_UDP_PORT_DEC = 4,
    BROKENITHM_CMD_UDP_PORT_INC = 5,
    BROKENITHM_CMD_WEB_PORT_DEC = 6,
    BROKENITHM_CMD_WEB_PORT_INC = 7,
    BROKENITHM_CMD_APPLY_NETWORK = 8,
};

static bool brokenithm_udp_enabled;
static bool brokenithm_ios_enabled;
static bool brokenithm_web_enabled;
static uint16_t brokenithm_udp_port;
static uint16_t brokenithm_web_port;
static bool brokenithm_bind_local_only;
static bool brokenithm_network_dirty;
static LONG brokenithm_network_apply_pending;
static DWORD brokenithm_test_release_tick;
static DWORD brokenithm_service_release_tick;
static SOCKET brokenithm_udp_socket = INVALID_SOCKET;
static SOCKET brokenithm_web_socket = INVALID_SOCKET;
static HANDLE brokenithm_udp_thread;
static bool brokenithm_udp_stop_flag;
static bool brokenithm_web_stop_flag;
static uint8_t android_slider[32];
static uint8_t android_air[6];
static uint8_t android_test;
static uint8_t android_service;
#ifdef HAVE_IMOBILEDEVICE
static bool brokenithm_ios_thread_started;
#endif

static uint8_t web_slider[32];
static uint8_t web_air[6];
static uint8_t web_test;
static uint8_t web_service;
static DWORD web_last_input_tick;

#define BROKENITHM_JUDGE_VALUE_OFFSET 0x238
#define BROKENITHM_JUDGE_MARKER_OFFSET (BROKENITHM_JUDGE_VALUE_OFFSET - 4)
#define BROKENITHM_JUDGE_SCAN_MIN_ADDR ((uintptr_t) 0x50000000u)
#define BROKENITHM_JUDGE_SCAN_MAX_REGION (64u * 1024u * 1024u)

struct brokenithm_judgement_signature {
    const char *name;
    const char *sig;
    size_t sig_len;
};

struct brokenithm_judgement_state {
    HANDLE thread;
    CRITICAL_SECTION lock;
    bool initialized;
    bool stop_flag;
    LONG critical;
    LONG justice;
    LONG attack;
    LONG miss;
    char status[32];
};

static struct brokenithm_judgement_state brokenithm_judgement;

static void brokenithm_get_current_dir_key_path(char *path, size_t count);
static void brokenithm_overlay_get_key_path(wchar_t *path, size_t count);
static void brokenithm_overlay_controls_init(void);
static void brokenithm_overlay_controls_publish(const char *message);
static void brokenithm_network_apply(void);
static void brokenithm_network_request_apply(void);
static void brokenithm_network_pump(void);
static void brokenithm_format_web_remote_url(
        char *out,
        size_t out_len,
        uint16_t port);
static void brokenithm_card_overlay_init(void);
static void brokenithm_reader_led_init(void);
static void brokenithm_cab_led_init(void);
static void brokenithm_screen_resize_init(void);
static void brokenithm_logs_init(void);
static void brokenithm_plugin_controls_refresh(void);
static bool brokenithm_plugin_controls_send_command(
        LONG id,
        LONG value,
        const char *text);
static bool brokenithm_restart_via_start_bat(void);
static void brokenithm_exit_game(void);
static void brokenithm_update_momentary_buttons(void);
static const char *brokenithm_card_type_name(LONG type);
static const char *brokenithm_card_source_name(LONG source);
static const char *brokenithm_active_card_label(LONG type, LONG source);
static void brokenithm_send_card_overlay_command(LONG command_type, const char *text);
static void brokenithm_send_reader_control_command(LONG id, LONG value, const char *text);
static void brokenithm_send_screen_resize_command(
        LONG enable,
        float scale_x,
        float scale_y,
        LONG offset_x,
        LONG offset_y,
        LONG linear_filter,
        LONG keep_aspect_ratio,
        LONG reset);
static void brokenithm_json_init(
        struct brokenithm_json_writer *writer,
        char *buf,
        size_t cap);
static void brokenithm_json_append(
        struct brokenithm_json_writer *writer,
        const char *fmt,
        ...);
static void brokenithm_json_append_escaped(
        struct brokenithm_json_writer *writer,
        const char *text);
static void brokenithm_json_append_control_items(
        struct brokenithm_json_writer *writer,
        const struct overlay_control_item *items,
        LONG count);
static void brokenithm_build_remote_state_json(char *out, size_t out_len);
static void brokenithm_build_log_state_json(char *out, size_t out_len);
static void brokenithm_build_billboard_state_json(char *out, size_t out_len);
static void brokenithm_build_judgement_json(char *out, size_t out_len);
static void brokenithm_send_judgement_sse(SOCKET client);
static void brokenithm_send_http_response(
        SOCKET client,
        int status,
        const char *status_text,
        const char *content_type,
        const char *body);
static void brokenithm_handle_screen_resize_request(const char *query);
static void brokenithm_judgement_init(void);
static unsigned int __stdcall brokenithm_judgement_thread_proc(void *ctx);

static void brokenithm_web_refresh_timeout(void)
{
    if (web_last_input_tick == 0) {
        return;
    }

    if (GetTickCount() - web_last_input_tick < 250) {
        return;
    }

    memset(web_slider, 0, sizeof(web_slider));
    memset(web_air, 0, sizeof(web_air));
    web_test = 0;
    web_service = 0;
    web_last_input_tick = 0;
}

static void brokenithm_get_current_dir_key_path(char *path, size_t count)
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

static void brokenithm_card_overlay_init(void)
{
    char key_path[MAX_PATH];
    char mapping_name[64];
    DWORD error;

    brokenithm_get_current_dir_key_path(key_path, sizeof(key_path));
    card_overlay_ipc_format_name(mapping_name, sizeof(mapping_name), key_path);

    if (brokenithm_card_overlay.shared != NULL
            && strcmp(brokenithm_card_overlay.mapping_name, mapping_name) == 0) {
        return;
    }

    if (brokenithm_card_overlay.shared != NULL) {
        UnmapViewOfFile(brokenithm_card_overlay.shared);
        brokenithm_card_overlay.shared = NULL;
    }

    if (brokenithm_card_overlay.mapping != NULL) {
        CloseHandle(brokenithm_card_overlay.mapping);
        brokenithm_card_overlay.mapping = NULL;
    }

    brokenithm_card_overlay.mapping = CreateFileMappingA(
            INVALID_HANDLE_VALUE,
            NULL,
            PAGE_READWRITE,
            0,
            sizeof(*brokenithm_card_overlay.shared),
            mapping_name);

    strncpy(
            brokenithm_card_overlay.mapping_name,
            mapping_name,
            sizeof(brokenithm_card_overlay.mapping_name) - 1);
    brokenithm_card_overlay.mapping_name[
            sizeof(brokenithm_card_overlay.mapping_name) - 1] = '\0';

    if (brokenithm_card_overlay.mapping == NULL) {
        brokenithm_card_overlay.initialized = true;
        return;
    }

    error = GetLastError();
    brokenithm_card_overlay.shared = (struct card_overlay_ipc_shared *) MapViewOfFile(
            brokenithm_card_overlay.mapping,
            FILE_MAP_ALL_ACCESS,
            0,
            0,
            sizeof(*brokenithm_card_overlay.shared));

    if (brokenithm_card_overlay.shared == NULL) {
        CloseHandle(brokenithm_card_overlay.mapping);
        brokenithm_card_overlay.mapping = NULL;
        brokenithm_card_overlay.initialized = true;
        return;
    }

    if (error != ERROR_ALREADY_EXISTS) {
        memset(brokenithm_card_overlay.shared, 0, sizeof(*brokenithm_card_overlay.shared));
    }

    brokenithm_card_overlay.initialized = true;
}

static void brokenithm_reader_led_init(void)
{
    char key_path[MAX_PATH];
    char mapping_name[64];
    DWORD error;

    brokenithm_get_current_dir_key_path(key_path, sizeof(key_path));
    reader_led_ipc_format_name(mapping_name, sizeof(mapping_name), key_path);

    if (brokenithm_reader_led.shared != NULL
            && strcmp(brokenithm_reader_led.mapping_name, mapping_name) == 0) {
        return;
    }

    if (brokenithm_reader_led.shared != NULL) {
        UnmapViewOfFile(brokenithm_reader_led.shared);
        brokenithm_reader_led.shared = NULL;
    }

    if (brokenithm_reader_led.mapping != NULL) {
        CloseHandle(brokenithm_reader_led.mapping);
        brokenithm_reader_led.mapping = NULL;
    }

    brokenithm_reader_led.mapping = CreateFileMappingA(
            INVALID_HANDLE_VALUE,
            NULL,
            PAGE_READWRITE,
            0,
            sizeof(*brokenithm_reader_led.shared),
            mapping_name);

    strncpy(
            brokenithm_reader_led.mapping_name,
            mapping_name,
            sizeof(brokenithm_reader_led.mapping_name) - 1);
    brokenithm_reader_led.mapping_name[
            sizeof(brokenithm_reader_led.mapping_name) - 1] = '\0';

    if (brokenithm_reader_led.mapping == NULL) {
        brokenithm_reader_led.initialized = true;
        return;
    }

    error = GetLastError();
    brokenithm_reader_led.shared = (struct reader_led_ipc_shared *) MapViewOfFile(
            brokenithm_reader_led.mapping,
            FILE_MAP_ALL_ACCESS,
            0,
            0,
            sizeof(*brokenithm_reader_led.shared));

    if (brokenithm_reader_led.shared == NULL) {
        CloseHandle(brokenithm_reader_led.mapping);
        brokenithm_reader_led.mapping = NULL;
        brokenithm_reader_led.initialized = true;
        return;
    }

    if (error != ERROR_ALREADY_EXISTS) {
        memset(brokenithm_reader_led.shared, 0, sizeof(*brokenithm_reader_led.shared));
    }

    brokenithm_reader_led.initialized = true;
}

static void brokenithm_cab_led_init(void)
{
    char key_path[MAX_PATH];
    char mapping_name[64];
    DWORD error;

    brokenithm_get_current_dir_key_path(key_path, sizeof(key_path));
    cab_led_ipc_format_name(mapping_name, sizeof(mapping_name), key_path);

    if (brokenithm_cab_led.shared != NULL
            && strcmp(brokenithm_cab_led.mapping_name, mapping_name) == 0) {
        return;
    }

    if (brokenithm_cab_led.shared != NULL) {
        UnmapViewOfFile(brokenithm_cab_led.shared);
        brokenithm_cab_led.shared = NULL;
    }

    if (brokenithm_cab_led.mapping != NULL) {
        CloseHandle(brokenithm_cab_led.mapping);
        brokenithm_cab_led.mapping = NULL;
    }

    brokenithm_cab_led.mapping = CreateFileMappingA(
            INVALID_HANDLE_VALUE,
            NULL,
            PAGE_READWRITE,
            0,
            sizeof(*brokenithm_cab_led.shared),
            mapping_name);

    strncpy(
            brokenithm_cab_led.mapping_name,
            mapping_name,
            sizeof(brokenithm_cab_led.mapping_name) - 1);
    brokenithm_cab_led.mapping_name[
            sizeof(brokenithm_cab_led.mapping_name) - 1] = '\0';

    if (brokenithm_cab_led.mapping == NULL) {
        brokenithm_cab_led.initialized = true;
        return;
    }

    error = GetLastError();
    brokenithm_cab_led.shared = (struct cab_led_ipc_shared *) MapViewOfFile(
            brokenithm_cab_led.mapping,
            FILE_MAP_ALL_ACCESS,
            0,
            0,
            sizeof(*brokenithm_cab_led.shared));

    if (brokenithm_cab_led.shared == NULL) {
        CloseHandle(brokenithm_cab_led.mapping);
        brokenithm_cab_led.mapping = NULL;
        brokenithm_cab_led.initialized = true;
        return;
    }

    if (error != ERROR_ALREADY_EXISTS) {
        memset(brokenithm_cab_led.shared, 0, sizeof(*brokenithm_cab_led.shared));
    }

    brokenithm_cab_led.initialized = true;
}

static void brokenithm_screen_resize_init(void)
{
    char key_path[MAX_PATH];
    char mapping_name[64];

    brokenithm_get_current_dir_key_path(key_path, sizeof(key_path));
    screen_resize_ipc_format_name(mapping_name, sizeof(mapping_name), key_path);

    if (brokenithm_screen_resize.shared != NULL
            && strcmp(brokenithm_screen_resize.mapping_name, mapping_name) == 0) {
        return;
    }

    if (brokenithm_screen_resize.shared != NULL) {
        UnmapViewOfFile(brokenithm_screen_resize.shared);
        brokenithm_screen_resize.shared = NULL;
    }

    if (brokenithm_screen_resize.mapping != NULL) {
        CloseHandle(brokenithm_screen_resize.mapping);
        brokenithm_screen_resize.mapping = NULL;
    }

    brokenithm_screen_resize.mapping = OpenFileMappingA(
            FILE_MAP_ALL_ACCESS,
            FALSE,
            mapping_name);

    strncpy(
            brokenithm_screen_resize.mapping_name,
            mapping_name,
            sizeof(brokenithm_screen_resize.mapping_name) - 1);
    brokenithm_screen_resize.mapping_name[
            sizeof(brokenithm_screen_resize.mapping_name) - 1] = '\0';

    if (brokenithm_screen_resize.mapping == NULL) {
        brokenithm_screen_resize.initialized = true;
        return;
    }

    brokenithm_screen_resize.shared = (struct screen_resize_ipc_shared *) MapViewOfFile(
            brokenithm_screen_resize.mapping,
            FILE_MAP_ALL_ACCESS,
            0,
            0,
            sizeof(*brokenithm_screen_resize.shared));

    if (brokenithm_screen_resize.shared == NULL) {
        CloseHandle(brokenithm_screen_resize.mapping);
        brokenithm_screen_resize.mapping = NULL;
    }

    brokenithm_screen_resize.initialized = true;
}

static void brokenithm_logs_init(void)
{
    char key_path[MAX_PATH];
    char mapping_name[64];

    brokenithm_get_current_dir_key_path(key_path, sizeof(key_path));
    inject_log_ipc_format_name(mapping_name, sizeof(mapping_name), key_path);

    if (brokenithm_logs.shared != NULL
            && strcmp(brokenithm_logs.mapping_name, mapping_name) == 0) {
        return;
    }

    if (brokenithm_logs.shared != NULL) {
        UnmapViewOfFile(brokenithm_logs.shared);
        brokenithm_logs.shared = NULL;
    }

    if (brokenithm_logs.mapping != NULL) {
        CloseHandle(brokenithm_logs.mapping);
        brokenithm_logs.mapping = NULL;
    }

    brokenithm_logs.initialized = false;

    brokenithm_logs.mapping = OpenFileMappingA(
            FILE_MAP_ALL_ACCESS,
            FALSE,
            mapping_name);

    strncpy(
            brokenithm_logs.mapping_name,
            mapping_name,
            sizeof(brokenithm_logs.mapping_name) - 1);
    brokenithm_logs.mapping_name[
            sizeof(brokenithm_logs.mapping_name) - 1] = '\0';

    if (brokenithm_logs.mapping == NULL) {
        brokenithm_logs.initialized = true;
        return;
    }

    brokenithm_logs.shared = (struct inject_log_ipc_shared *) MapViewOfFile(
            brokenithm_logs.mapping,
            FILE_MAP_ALL_ACCESS,
            0,
            0,
            sizeof(*brokenithm_logs.shared));

    if (brokenithm_logs.shared == NULL) {
        CloseHandle(brokenithm_logs.mapping);
        brokenithm_logs.mapping = NULL;
    }

    brokenithm_logs.initialized = true;
}

static void brokenithm_plugin_controls_close(void)
{
    if (brokenithm_plugin_controls.shared != NULL) {
        UnmapViewOfFile(brokenithm_plugin_controls.shared);
        brokenithm_plugin_controls.shared = NULL;
    }

    if (brokenithm_plugin_controls.mapping != NULL) {
        CloseHandle(brokenithm_plugin_controls.mapping);
        brokenithm_plugin_controls.mapping = NULL;
    }

    brokenithm_plugin_controls.mapping_name[0] = '\0';
}

static bool brokenithm_plugin_controls_try_open(const char *mapping_name)
{
    if (mapping_name == NULL || mapping_name[0] == '\0') {
        return false;
    }

    brokenithm_plugin_controls_close();
    brokenithm_plugin_controls.mapping = OpenFileMappingA(
            FILE_MAP_ALL_ACCESS,
            FALSE,
            mapping_name);

    if (brokenithm_plugin_controls.mapping == NULL) {
        return false;
    }

    brokenithm_plugin_controls.shared = (struct overlay_controls_ipc_shared *) MapViewOfFile(
            brokenithm_plugin_controls.mapping,
            FILE_MAP_ALL_ACCESS,
            0,
            0,
            sizeof(*brokenithm_plugin_controls.shared));

    if (brokenithm_plugin_controls.shared == NULL) {
        CloseHandle(brokenithm_plugin_controls.mapping);
        brokenithm_plugin_controls.mapping = NULL;
        return false;
    }

    strncpy(
            brokenithm_plugin_controls.mapping_name,
            mapping_name,
            sizeof(brokenithm_plugin_controls.mapping_name) - 1);
    brokenithm_plugin_controls.mapping_name[
            sizeof(brokenithm_plugin_controls.mapping_name) - 1] = '\0';
    return true;
}

static void brokenithm_plugin_controls_refresh(void)
{
    char cwd[MAX_PATH];
    wchar_t self_path[MAX_PATH];
    char mapping_name[64];
    char dll_path[MAX_PATH];
    static const char *candidate_names[] = {
        "chuniio-mux.dll",
        "chuniio.dll",
        "brokenithm.dll",
        "chunicontroller.dll",
    };

    if (brokenithm_plugin_controls.shared != NULL
            && brokenithm_plugin_controls.shared->provider[0] != '\0'
            && strcmp(brokenithm_plugin_controls.shared->provider, "brokenithm") != 0) {
        return;
    }

    brokenithm_get_current_dir_key_path(cwd, sizeof(cwd));

    for (size_t i = 0; i < _countof(candidate_names); i++) {
        if (_snprintf(
                    dll_path,
                    sizeof(dll_path),
                    "%s\\%s",
                    cwd,
                    candidate_names[i]) < 0) {
            continue;
        }

        overlay_controls_ipc_format_name(mapping_name, sizeof(mapping_name), dll_path);

        if (brokenithm_plugin_controls_try_open(mapping_name)) {
            return;
        }
    }

    brokenithm_overlay_get_key_path(self_path, _countof(self_path));
    overlay_controls_ipc_format_name_w(mapping_name, sizeof(mapping_name), self_path);
    brokenithm_plugin_controls_try_open(mapping_name);
}

static void brokenithm_update_momentary_buttons(void)
{
    DWORD now;
    bool changed;

    if (FileMapping == NULL) {
        brokenithm_test_release_tick = 0;
        brokenithm_service_release_tick = 0;
        return;
    }

    now = GetTickCount();
    changed = false;

    if (brokenithm_test_release_tick != 0
            && (LONG) (now - brokenithm_test_release_tick) >= 0) {
        web_test = 0;
        brokenithm_test_release_tick = 0;
        changed = true;
    }

    if (brokenithm_service_release_tick != 0
            && (LONG) (now - brokenithm_service_release_tick) >= 0) {
        web_service = 0;
        brokenithm_service_release_tick = 0;
        changed = true;
    }

    if (changed) {
        update_merged_inputs();
    }
}

static const char *brokenithm_card_type_name(LONG type)
{
    switch (type) {
    case CARD_OVERLAY_CARD_AIME:
        return "Aime";
    case CARD_OVERLAY_CARD_FELICA:
        return "FeliCa";
    case CARD_OVERLAY_CARD_MIFARE:
        return "Mifare";
    default:
        return "None";
    }
}

static const char *brokenithm_card_source_name(LONG source)
{
    switch (source) {
    case CARD_OVERLAY_SOURCE_FILE:
        return "file";
    case CARD_OVERLAY_SOURCE_REMOTE:
        return "remote";
    case CARD_OVERLAY_SOURCE_MANUAL:
        return "manual";
    case CARD_OVERLAY_SOURCE_GENERATED:
        return "generated";
    default:
        return "idle";
    }
}

static const char *brokenithm_active_card_label(LONG type, LONG source)
{
    static char buf[64];

    if (type == CARD_OVERLAY_CARD_NONE) {
        return "None";
    }

    _snprintf(
            buf,
            sizeof(buf),
            "%s / %s",
            brokenithm_card_type_name(type),
            brokenithm_card_source_name(source));
    buf[sizeof(buf) - 1] = '\0';
    return buf;
}

static void brokenithm_send_card_overlay_command(LONG command_type, const char *text)
{
    LONG seq;

    brokenithm_card_overlay_init();

    if (brokenithm_card_overlay.shared == NULL) {
        return;
    }

    brokenithm_card_overlay.shared->command_type = command_type;

    if (text != NULL) {
        strncpy(
                brokenithm_card_overlay.shared->command_text,
                text,
                sizeof(brokenithm_card_overlay.shared->command_text) - 1);
        brokenithm_card_overlay.shared->command_text[
                sizeof(brokenithm_card_overlay.shared->command_text) - 1] = '\0';
    } else {
        brokenithm_card_overlay.shared->command_text[0] = '\0';
    }

    seq = InterlockedIncrement(&brokenithm_card_overlay.shared->command_seq);
    InterlockedExchange(&brokenithm_card_overlay.shared->command_ack, seq - 1);
}

static void brokenithm_send_reader_control_command(LONG id, LONG value, const char *text)
{
    LONG seq;

    brokenithm_card_overlay_init();

    if (brokenithm_card_overlay.shared == NULL) {
        return;
    }

    brokenithm_card_overlay.shared->reader_control_command_id = id;
    brokenithm_card_overlay.shared->reader_control_command_value = value;

    if (text != NULL) {
        strncpy(
                brokenithm_card_overlay.shared->reader_control_command_text,
                text,
                sizeof(brokenithm_card_overlay.shared->reader_control_command_text) - 1);
        brokenithm_card_overlay.shared->reader_control_command_text[
                sizeof(brokenithm_card_overlay.shared->reader_control_command_text) - 1] = '\0';
    } else {
        brokenithm_card_overlay.shared->reader_control_command_text[0] = '\0';
    }

    seq = InterlockedIncrement(&brokenithm_card_overlay.shared->reader_control_command_seq);
    InterlockedExchange(&brokenithm_card_overlay.shared->reader_control_command_ack, seq - 1);
}

static void brokenithm_send_screen_resize_command(
        LONG enable,
        float scale_x,
        float scale_y,
        LONG offset_x,
        LONG offset_y,
        LONG linear_filter,
        LONG keep_aspect_ratio,
        LONG reset)
{
    LONG seq;

    brokenithm_screen_resize_init();

    if (brokenithm_screen_resize.shared == NULL) {
        return;
    }

    brokenithm_screen_resize.shared->enable = enable;
    brokenithm_screen_resize.shared->scale_x = scale_x;
    brokenithm_screen_resize.shared->scale_y = scale_y;
    brokenithm_screen_resize.shared->offset_x = offset_x;
    brokenithm_screen_resize.shared->offset_y = offset_y;
    brokenithm_screen_resize.shared->linear_filter = linear_filter;
    brokenithm_screen_resize.shared->keep_aspect_ratio = keep_aspect_ratio;
    brokenithm_screen_resize.shared->reset = reset;
    seq = InterlockedIncrement(&brokenithm_screen_resize.shared->command_seq);
    InterlockedExchange(&brokenithm_screen_resize.shared->command_ack, seq - 1);
}

static bool brokenithm_plugin_controls_send_command(
        LONG id,
        LONG value,
        const char *text)
{
    LONG seq;

    brokenithm_plugin_controls_refresh();

    if (brokenithm_plugin_controls.shared != NULL) {
        brokenithm_plugin_controls.shared->command_id = id;
        brokenithm_plugin_controls.shared->command_value = value;
        if (text != NULL) {
            strncpy(
                    brokenithm_plugin_controls.shared->command_text,
                    text,
                    sizeof(brokenithm_plugin_controls.shared->command_text) - 1);
            brokenithm_plugin_controls.shared->command_text[
                    sizeof(brokenithm_plugin_controls.shared->command_text) - 1] = '\0';
        } else {
            brokenithm_plugin_controls.shared->command_text[0] = '\0';
        }
        seq = InterlockedIncrement(&brokenithm_plugin_controls.shared->command_seq);
        InterlockedExchange(&brokenithm_plugin_controls.shared->command_ack, seq - 1);
        return true;
    }

    brokenithm_overlay_controls_init();

    if (brokenithm_overlay_controls.shared == NULL) {
        return false;
    }

    brokenithm_overlay_controls.shared->command_id = id;
    brokenithm_overlay_controls.shared->command_value = value;
    if (text != NULL) {
        strncpy(
                brokenithm_overlay_controls.shared->command_text,
                text,
                sizeof(brokenithm_overlay_controls.shared->command_text) - 1);
        brokenithm_overlay_controls.shared->command_text[
                sizeof(brokenithm_overlay_controls.shared->command_text) - 1] = '\0';
    } else {
        brokenithm_overlay_controls.shared->command_text[0] = '\0';
    }
    seq = InterlockedIncrement(&brokenithm_overlay_controls.shared->command_seq);
    InterlockedExchange(&brokenithm_overlay_controls.shared->command_ack, seq - 1);
    return true;
}

static bool brokenithm_restart_via_start_bat(void)
{
    wchar_t cwd[MAX_PATH];
    wchar_t batch_path[MAX_PATH];
    wchar_t command[1024];
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    DWORD attrs;
    BOOL ok;

    if (GetCurrentDirectoryW(_countof(cwd), cwd) == 0) {
        return false;
    }

    if (_snwprintf_s(
                batch_path,
                _countof(batch_path),
                _TRUNCATE,
                L"%s\\start.bat",
                cwd) < 0) {
        return false;
    }

    attrs = GetFileAttributesW(batch_path);

    if (attrs == INVALID_FILE_ATTRIBUTES || (attrs & FILE_ATTRIBUTE_DIRECTORY) != 0) {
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
        return false;
    }

    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}

static void brokenithm_exit_game(void)
{
    ExitProcess(0);
}

static void brokenithm_json_init(
        struct brokenithm_json_writer *writer,
        char *buf,
        size_t cap)
{
    if (writer == NULL || buf == NULL || cap == 0) {
        return;
    }

    writer->buf = buf;
    writer->cap = cap;
    writer->len = 0;
    writer->buf[0] = '\0';
}

static void brokenithm_json_append(
        struct brokenithm_json_writer *writer,
        const char *fmt,
        ...)
{
    int written;
    va_list ap;

    if (writer == NULL || writer->buf == NULL || writer->len >= writer->cap) {
        return;
    }

    va_start(ap, fmt);
    written = _vsnprintf(
            writer->buf + writer->len,
            writer->cap - writer->len,
            fmt,
            ap);
    va_end(ap);

    if (written < 0) {
        writer->len = writer->cap - 1;
        writer->buf[writer->cap - 1] = '\0';
        return;
    }

    writer->len += (size_t) written;
    if (writer->len >= writer->cap) {
        writer->len = writer->cap - 1;
        writer->buf[writer->cap - 1] = '\0';
    }
}

static void brokenithm_json_append_escaped(
        struct brokenithm_json_writer *writer,
        const char *text)
{
    const unsigned char *p;

    brokenithm_json_append(writer, "\"");

    if (text == NULL) {
        brokenithm_json_append(writer, "\"");
        return;
    }

    for (p = (const unsigned char *) text; *p != '\0'; p++) {
        switch (*p) {
        case '\\':
            brokenithm_json_append(writer, "\\\\");
            break;
        case '"':
            brokenithm_json_append(writer, "\\\"");
            break;
        case '\r':
            brokenithm_json_append(writer, "\\r");
            break;
        case '\n':
            brokenithm_json_append(writer, "\\n");
            break;
        case '\t':
            brokenithm_json_append(writer, "\\t");
            break;
        default:
            if (*p < 0x20) {
                brokenithm_json_append(writer, "\\u%04x", (unsigned int) *p);
            } else {
                brokenithm_json_append(writer, "%c", *p);
            }
            break;
        }
    }

    brokenithm_json_append(writer, "\"");
}

static void brokenithm_json_append_control_items(
        struct brokenithm_json_writer *writer,
        const struct overlay_control_item *items,
        LONG count)
{
    bool first = true;

    brokenithm_json_append(writer, "[");

    for (LONG i = 0; i < count; i++) {
        const struct overlay_control_item *item;

        item = &items[i];

        if (item->id == 0
                || item->kind == OVERLAY_CONTROL_KIND_NONE
                || item->label[0] == '\0') {
            continue;
        }

        if (!first) {
            brokenithm_json_append(writer, ",");
        }

        first = false;
        brokenithm_json_append(
                writer,
                "{\"id\":%ld,\"kind\":%ld,\"value\":%ld,\"minValue\":%ld,"
                "\"maxValue\":%ld,\"stepValue\":%ld,\"flags\":%ld,\"group\":",
                item->id,
                item->kind,
                item->value,
                item->min_value,
                item->max_value,
                item->step_value,
                item->flags);
        brokenithm_json_append_escaped(writer, item->group);
        brokenithm_json_append(writer, ",\"label\":");
        brokenithm_json_append_escaped(writer, item->label);
        brokenithm_json_append(writer, ",\"help\":");
        brokenithm_json_append_escaped(writer, item->help);
        brokenithm_json_append(writer, ",\"text\":");
        brokenithm_json_append_escaped(writer, item->text);
        brokenithm_json_append(writer, "}");
    }

    brokenithm_json_append(writer, "]");
}

static void brokenithm_build_remote_state_json(char *out, size_t out_len)
{
    struct brokenithm_json_writer writer;
    char reader_led[7];
    const struct card_overlay_ipc_shared *card;
    const struct overlay_controls_ipc_shared *plugin;
    const char *felica_minime_code;
    const char *felica_real_code;
    LONG reader_control_count;
    LONG plugin_count;
    const char *network_status;
    const char *game_status;
    bool plugin_is_self = false;

    reader_led[0] = '\0';
    brokenithm_update_momentary_buttons();
    brokenithm_card_overlay_init();
    brokenithm_reader_led_init();
    brokenithm_screen_resize_init();
    brokenithm_plugin_controls_refresh();

    card = brokenithm_card_overlay.shared;
    plugin = brokenithm_plugin_controls.shared;

    if (plugin == NULL) {
        brokenithm_overlay_controls_init();
        plugin = brokenithm_overlay_controls.shared;
        plugin_is_self = plugin != NULL;
    }

    if (brokenithm_reader_led.shared != NULL) {
        _snprintf(
                reader_led,
                sizeof(reader_led),
                "%02X%02X%02X",
                brokenithm_reader_led.shared->rgb[0],
                brokenithm_reader_led.shared->rgb[1],
                brokenithm_reader_led.shared->rgb[2]);
    } else if (FileMapping != NULL) {
        _snprintf(
                reader_led,
                sizeof(reader_led),
                "%02X%02X%02X",
                FileMapping->aimeLedRgbData[0],
                FileMapping->aimeLedRgbData[1],
                FileMapping->aimeLedRgbData[2]);
    } else {
        strncpy(reader_led, "000000", sizeof(reader_led) - 1);
        reader_led[sizeof(reader_led) - 1] = '\0';
    }

    network_status = brokenithm_network_dirty
            ? "Pending apply"
            : "Running";
    game_status = FileMapping != NULL
            ? "Shared memory connected"
            : "Shared memory unavailable";

    brokenithm_json_init(&writer, out, out_len);
    brokenithm_json_append(&writer, "{");
    brokenithm_json_append(
            &writer,
            "\"network\":{\"udpEnabled\":%s,\"udpPort\":%u,\"iosEnabled\":%s,\"webEnabled\":%s,\"webPort\":%u,\"dirty\":%s,\"status\":",
            brokenithm_udp_enabled ? "true" : "false",
            (unsigned int) brokenithm_udp_port,
            brokenithm_ios_enabled ? "true" : "false",
            brokenithm_web_enabled ? "true" : "false",
            (unsigned int) brokenithm_web_port,
            brokenithm_network_dirty ? "true" : "false");
    brokenithm_json_append_escaped(&writer, network_status);
    brokenithm_json_append(&writer, "},\"gameStatus\":");
    brokenithm_json_append_escaped(&writer, game_status);
    brokenithm_json_append(&writer, ",\"versionText\":");
    brokenithm_json_append_escaped(&writer, SEGATOOLS_VERSION_TEXT);
    brokenithm_json_append(&writer, ",\"reader\":{");

    if (card != NULL) {
        reader_control_count = card->reader_control_item_count;
        if (reader_control_count > OVERLAY_CONTROLS_MAX_ITEMS) {
            reader_control_count = OVERLAY_CONTROLS_MAX_ITEMS;
        }

        brokenithm_json_append(
                &writer,
                "\"available\":true,\"statusSeq\":%ld,\"actions\":%ld,\"commandPending\":%s,"
                "\"readerControlSeq\":%ld,\"readerControlPending\":%s,\"activeType\":%ld,"
                "\"activeSource\":%ld,\"activePresent\":%s,\"activeLabel\":",
                card->status_seq,
                card->actions,
                card->command_seq != card->command_ack ? "true" : "false",
                card->reader_control_publish_seq,
                card->reader_control_command_seq != card->reader_control_command_ack ? "true" : "false",
                card->active_type,
                card->active_source,
                card->active_present ? "true" : "false");
        brokenithm_json_append_escaped(
                &writer,
                brokenithm_active_card_label(card->active_type, card->active_source));
        brokenithm_json_append(&writer, ",\"activePrimary\":");
        brokenithm_json_append_escaped(&writer, card->active_primary);
        brokenithm_json_append(&writer, ",\"activeSecondary\":");
        brokenithm_json_append_escaped(&writer, card->active_secondary);

        if (card->active_type == CARD_OVERLAY_CARD_FELICA
                && card->active_primary[0] != '\0'
                && card->active_secondary[0] != '\0') {
            felica_minime_code = card->felica_minime_access_code;
            felica_real_code = card->felica_real_access_code;
        } else {
            felica_minime_code = "";
            felica_real_code = "";
        }

        brokenithm_json_append(&writer, ",\"felicaMinimeAccessCode\":");
        brokenithm_json_append_escaped(&writer, felica_minime_code);
        brokenithm_json_append(&writer, ",\"felicaRealAccessCode\":");
        brokenithm_json_append_escaped(&writer, felica_real_code);
        brokenithm_json_append(&writer, ",\"message\":");
        brokenithm_json_append_escaped(&writer, card->message);
        brokenithm_json_append(
                &writer,
                ",\"readerLed\":");
        brokenithm_json_append_escaped(&writer, reader_led);
        brokenithm_json_append(
                &writer,
                ",\"aimeRadioOn\":%s,\"showInput\":%s,\"readerInputHex\":%s,\"readerInputLabel\":",
                card->aime_radio_on ? "true" : "false",
                (card->reader_control_input_flags != 0
                        || card->reader_control_input_label[0] != '\0'
                        || card->reader_control_input_help[0] != '\0')
                        ? "true"
                        : "false",
                (card->reader_control_input_flags & CARD_OVERLAY_READER_INPUT_FLAG_HEX) != 0
                        ? "true"
                        : "false");
        brokenithm_json_append_escaped(&writer, card->reader_control_input_label);
        brokenithm_json_append(&writer, ",\"readerInputHelp\":");
        brokenithm_json_append_escaped(&writer, card->reader_control_input_help);
        brokenithm_json_append(&writer, ",\"readerTitle\":");
        brokenithm_json_append_escaped(&writer, card->reader_control_title);
        brokenithm_json_append(&writer, ",\"statusText\":");
        brokenithm_json_append_escaped(
                &writer,
                card->reader_control_status[0] != '\0'
                        ? card->reader_control_status
                        : card->message);
        brokenithm_json_append(&writer, ",\"lastHex\":");
        brokenithm_json_append_escaped(&writer, card->aime_last_hex);
        brokenithm_json_append(
                &writer,
                ",\"hexStatus\":%ld",
                card->aime_hex_status);
        brokenithm_json_append(&writer, ",\"controls\":");
        brokenithm_json_append_control_items(
                &writer,
                card->reader_controls,
                reader_control_count);
    } else {
        brokenithm_json_append(
                &writer,
                "\"available\":false,\"statusSeq\":0,\"actions\":0,\"commandPending\":false,"
                "\"readerControlSeq\":0,\"readerControlPending\":false,\"activeType\":0,"
                "\"activeSource\":0,\"activePresent\":false,\"activeLabel\":\"None\","
                "\"activePrimary\":\"\",\"activeSecondary\":\"\","
                "\"felicaMinimeAccessCode\":\"\",\"felicaRealAccessCode\":\"\","
                "\"message\":\"\","
                "\"readerLed\":\"000000\",\"aimeRadioOn\":false,\"showInput\":false,"
                "\"readerInputHex\":false,\"readerInputLabel\":\"\",\"readerInputHelp\":\"\","
                "\"readerTitle\":\"\",\"statusText\":\"Reader overlay unavailable\","
                "\"lastHex\":\"\",\"hexStatus\":0,\"controls\":[]");
    }

    brokenithm_json_append(&writer, "},\"screenResize\":{");

    if (brokenithm_screen_resize.shared != NULL) {
        brokenithm_json_append(
                &writer,
                "\"available\":true,\"publishSeq\":%ld,\"commandPending\":%s,"
                "\"enable\":%s,\"scaleX\":%.3f,\"scaleY\":%.3f,\"offsetX\":%ld,"
                "\"offsetY\":%ld,\"linearFilter\":%s,\"keepAspect\":%s,"
                "\"statusValid\":%s,\"backbufferWidth\":%ld,\"backbufferHeight\":%ld,"
                "\"displayWidth\":%ld,\"displayHeight\":%ld,\"contentLeft\":%ld,"
                "\"contentTop\":%ld,\"contentWidth\":%ld,\"contentHeight\":%ld,"
                "\"autoFitActive\":%s",
                brokenithm_screen_resize.shared->publish_seq,
                brokenithm_screen_resize.shared->command_seq != brokenithm_screen_resize.shared->command_ack
                        ? "true"
                        : "false",
                brokenithm_screen_resize.shared->enable ? "true" : "false",
                brokenithm_screen_resize.shared->scale_x,
                brokenithm_screen_resize.shared->scale_y,
                brokenithm_screen_resize.shared->offset_x,
                brokenithm_screen_resize.shared->offset_y,
                brokenithm_screen_resize.shared->linear_filter ? "true" : "false",
                brokenithm_screen_resize.shared->keep_aspect_ratio ? "true" : "false",
                brokenithm_screen_resize.shared->status_valid ? "true" : "false",
                brokenithm_screen_resize.shared->backbuffer_width,
                brokenithm_screen_resize.shared->backbuffer_height,
                brokenithm_screen_resize.shared->display_width,
                brokenithm_screen_resize.shared->display_height,
                brokenithm_screen_resize.shared->content_left,
                brokenithm_screen_resize.shared->content_top,
                brokenithm_screen_resize.shared->content_width,
                brokenithm_screen_resize.shared->content_height,
                brokenithm_screen_resize.shared->auto_fit_active ? "true" : "false");
    } else {
        brokenithm_json_append(
                &writer,
                "\"available\":false,\"publishSeq\":0,\"commandPending\":false,"
                "\"enable\":false,\"scaleX\":1.0,\"scaleY\":1.0,\"offsetX\":0,"
                "\"offsetY\":0,\"linearFilter\":true,\"keepAspect\":false,"
                "\"statusValid\":false,\"backbufferWidth\":0,\"backbufferHeight\":0,"
                "\"displayWidth\":0,\"displayHeight\":0,\"contentLeft\":0,"
                "\"contentTop\":0,\"contentWidth\":0,\"contentHeight\":0,"
                "\"autoFitActive\":false");
    }

    brokenithm_json_append(&writer, "},\"plugin\":{");

    if (plugin != NULL) {
        plugin_count = plugin->item_count;
        if (plugin_count > OVERLAY_CONTROLS_MAX_ITEMS) {
            plugin_count = OVERLAY_CONTROLS_MAX_ITEMS;
        }

        brokenithm_json_append(
                &writer,
                "\"available\":true,\"publishSeq\":%ld,\"commandPending\":%s,\"provider\":",
                plugin->publish_seq,
                plugin->command_seq != plugin->command_ack ? "true" : "false");
        brokenithm_json_append_escaped(&writer, plugin->provider);
        brokenithm_json_append(&writer, ",\"title\":");
        brokenithm_json_append_escaped(&writer, plugin->title);
        brokenithm_json_append(&writer, ",\"status\":");
        brokenithm_json_append_escaped(
                &writer,
                plugin_is_self && plugin->status[0] == '\0'
                        ? "Brokenithm controls ready"
                        : plugin->status);
        brokenithm_json_append(&writer, ",\"items\":");
        brokenithm_json_append_control_items(&writer, plugin->items, plugin_count);
    } else {
        brokenithm_json_append(
                &writer,
                "\"available\":false,\"publishSeq\":0,\"commandPending\":false,"
                "\"provider\":\"\",\"title\":\"\",\"status\":\"\",\"items\":[]");
    }

    brokenithm_json_append(&writer, "}}");
}

static void brokenithm_build_billboard_state_json(char *out, size_t out_len)
{
    struct brokenithm_json_writer writer;
    char reader_led[7];
    size_t i;

    brokenithm_update_momentary_buttons();
    brokenithm_reader_led_init();
    brokenithm_cab_led_init();

    if (brokenithm_reader_led.shared != NULL) {
        _snprintf(
                reader_led,
                sizeof(reader_led),
                "%02X%02X%02X",
                brokenithm_reader_led.shared->rgb[0],
                brokenithm_reader_led.shared->rgb[1],
                brokenithm_reader_led.shared->rgb[2]);
    } else if (FileMapping != NULL) {
        _snprintf(
                reader_led,
                sizeof(reader_led),
                "%02X%02X%02X",
                FileMapping->aimeLedRgbData[0],
                FileMapping->aimeLedRgbData[1],
                FileMapping->aimeLedRgbData[2]);
    } else {
        strncpy(reader_led, "000000", sizeof(reader_led) - 1);
        reader_led[sizeof(reader_led) - 1] = '\0';
    }

    brokenithm_json_init(&writer, out, out_len);
    brokenithm_json_append(&writer, "{\"readerLed\":");
    brokenithm_json_append_escaped(&writer, reader_led);
    brokenithm_json_append(&writer, ",\"slider\":[");

    for (i = 0; i < 32; i++) {
        char color[7];

        if (i != 0) {
            brokenithm_json_append(&writer, ",");
        }

        if (FileMapping != NULL && i < 31) {
            /* Slider LEDs are right-to-left (0..30) in BRG order; emit left-to-right RGB. */
            size_t src = 30 - i;
            _snprintf(
                    color,
                    sizeof(color),
                    "%02X%02X%02X",
                    FileMapping->ledRgbData[src * 3 + 1],
                    FileMapping->ledRgbData[src * 3 + 2],
                    FileMapping->ledRgbData[src * 3 + 0]);
        } else {
            strncpy(color, "000000", sizeof(color) - 1);
            color[sizeof(color) - 1] = '\0';
        }

        brokenithm_json_append_escaped(&writer, color);
    }

    brokenithm_json_append(&writer, "],\"touch\":[");

    for (i = 0; i < 16; i++) {
        uint8_t pressure = 0;

        if (i != 0) {
            brokenithm_json_append(&writer, ",");
        }

        if (FileMapping != NULL) {
            /* Cells 0..31 are right-to-left (2 cells per lane); emit 16 lanes left-to-right. */
            size_t base = (15 - i) * 2;
            uint8_t a = FileMapping->sliderIoStatus[base];
            uint8_t b = FileMapping->sliderIoStatus[base + 1];
            pressure = a > b ? a : b;
        }

        brokenithm_json_append(&writer, "%u", (unsigned int) pressure);
    }

    brokenithm_json_append(&writer, "],\"air\":[");

    for (i = 0; i < 6; i++) {
        uint8_t beam = (FileMapping != NULL && FileMapping->airIoStatus[i] != 0) ? 1 : 0;

        if (i != 0) {
            brokenithm_json_append(&writer, ",");
        }

        brokenithm_json_append(&writer, "%u", (unsigned int) beam);
    }

    brokenithm_json_append(
            &writer,
            "],\"cab\":{\"available\":%s,\"left\":[",
            brokenithm_cab_led.shared != NULL
                    && brokenithm_cab_led.shared->status_seq != 0
                    ? "true"
                    : "false");

    for (i = 0; i < CAB_LED_IPC_COLOR_BYTES / 3; i++) {
        char color[7];

        if (i != 0) {
            brokenithm_json_append(&writer, ",");
        }

        if (brokenithm_cab_led.shared != NULL) {
            _snprintf(
                    color,
                    sizeof(color),
                    "%02X%02X%02X",
                    brokenithm_cab_led.shared->left[i * 3 + 0],
                    brokenithm_cab_led.shared->left[i * 3 + 1],
                    brokenithm_cab_led.shared->left[i * 3 + 2]);
        } else {
            strncpy(color, "000000", sizeof(color) - 1);
            color[sizeof(color) - 1] = '\0';
        }

        brokenithm_json_append_escaped(&writer, color);
    }

    brokenithm_json_append(&writer, "],\"right\":[");

    for (i = 0; i < CAB_LED_IPC_COLOR_BYTES / 3; i++) {
        char color[7];

        if (i != 0) {
            brokenithm_json_append(&writer, ",");
        }

        if (brokenithm_cab_led.shared != NULL) {
            _snprintf(
                    color,
                    sizeof(color),
                    "%02X%02X%02X",
                    brokenithm_cab_led.shared->right[i * 3 + 0],
                    brokenithm_cab_led.shared->right[i * 3 + 1],
                    brokenithm_cab_led.shared->right[i * 3 + 2]);
        } else {
            strncpy(color, "000000", sizeof(color) - 1);
            color[sizeof(color) - 1] = '\0';
        }

        brokenithm_json_append_escaped(&writer, color);
    }

    brokenithm_json_append(&writer, "]}}");
}

static bool brokenithm_judgement_is_readable_region(
        const MEMORY_BASIC_INFORMATION *mbi)
{
    DWORD protect;

    if (mbi == NULL ||
            mbi->State != MEM_COMMIT ||
            mbi->RegionSize == 0 ||
            ((uintptr_t) mbi->BaseAddress) < BROKENITHM_JUDGE_SCAN_MIN_ADDR ||
            (mbi->Protect & PAGE_GUARD) != 0 ||
            (mbi->Protect & PAGE_NOACCESS) != 0) {
        return false;
    }

    protect = mbi->Protect & 0xff;

    return protect == PAGE_READONLY ||
            protect == PAGE_READWRITE ||
            protect == PAGE_WRITECOPY ||
            protect == PAGE_EXECUTE_READ ||
            protect == PAGE_EXECUTE_READWRITE ||
            protect == PAGE_EXECUTE_WRITECOPY;
}

static bool brokenithm_judgement_read_u16(uintptr_t addr, uint16_t *out)
{
    SIZE_T read_len;

    if (out == NULL) {
        return false;
    }

    return ReadProcessMemory(
            GetCurrentProcess(),
            (const void *) addr,
            out,
            sizeof(*out),
            &read_len) &&
            read_len == sizeof(*out);
}

static bool brokenithm_judgement_find_fields(uintptr_t fields[4])
{
    static const uint8_t marker[4] = {0x03, 0x00, 0x00, 0x00};
    static const struct brokenithm_judgement_signature sigs[4] = {
        {"critical", "NUM_jctirical", sizeof("NUM_jctirical")},
        {"justice", "NUM_ctirical", sizeof("NUM_ctirical")},
        {"attack", "NUM_attack", sizeof("NUM_attack")},
        {"miss", "NUM_miss", sizeof("NUM_miss")},
    };
    uintptr_t best[4] = {0, 0, 0, 0};
    uintptr_t addr = 0;

    while (addr < (uintptr_t) 0xffff0000u) {
        MEMORY_BASIC_INFORMATION mbi;
        uintptr_t base;
        uintptr_t next;
        size_t region_size;

        if (VirtualQuery((const void *) addr, &mbi, sizeof(mbi)) == 0) {
            addr += 0x1000;
            continue;
        }

        base = (uintptr_t) mbi.BaseAddress;
        region_size = mbi.RegionSize;
        next = region_size > 0 ? base + region_size : addr + 0x1000;

        if (brokenithm_judgement_is_readable_region(&mbi) &&
                region_size <= BROKENITHM_JUDGE_SCAN_MAX_REGION) {
            uint8_t *buf;
            SIZE_T read_len = 0;

            buf = (uint8_t *) malloc(region_size);
            if (buf != NULL &&
                    ReadProcessMemory(
                            GetCurrentProcess(),
                            (const void *) base,
                            buf,
                            region_size,
                            &read_len)) {
                size_t si;

                for (si = 0; si < _countof(sigs); si++) {
                    size_t pos;

                    for (pos = 0;
                            pos + sigs[si].sig_len <= read_len;
                            pos++) {
                        uintptr_t value_addr;
                        size_t marker_pos;

                        if (buf[pos] != (uint8_t) sigs[si].sig[0] ||
                                memcmp(buf + pos, sigs[si].sig, sigs[si].sig_len) != 0) {
                            continue;
                        }

                        marker_pos = pos + BROKENITHM_JUDGE_MARKER_OFFSET;
                        if (marker_pos + sizeof(marker) > read_len ||
                                memcmp(buf + marker_pos, marker, sizeof(marker)) != 0) {
                            continue;
                        }

                        value_addr = base + pos + BROKENITHM_JUDGE_VALUE_OFFSET;
                        if (value_addr > best[si]) {
                            best[si] = value_addr;
                        }
                    }
                }
            }

            free(buf);
        }

        addr = next > addr ? next : addr + 0x1000;
    }

    if (best[0] == 0 || best[1] == 0 || best[2] == 0 || best[3] == 0) {
        return false;
    }

    memcpy(fields, best, sizeof(best));

    return true;
}

static void brokenithm_judgement_set_status(const char *status)
{
    if (!brokenithm_judgement.initialized) {
        return;
    }

    EnterCriticalSection(&brokenithm_judgement.lock);
    strncpy(
            brokenithm_judgement.status,
            status != NULL ? status : "",
            sizeof(brokenithm_judgement.status) - 1);
    brokenithm_judgement.status[sizeof(brokenithm_judgement.status) - 1] = '\0';
    LeaveCriticalSection(&brokenithm_judgement.lock);
}

static void brokenithm_judgement_set_values(
        LONG critical,
        LONG justice,
        LONG attack,
        LONG miss,
        const char *status)
{
    if (!brokenithm_judgement.initialized) {
        return;
    }

    EnterCriticalSection(&brokenithm_judgement.lock);
    brokenithm_judgement.critical = critical;
    brokenithm_judgement.justice = justice;
    brokenithm_judgement.attack = attack;
    brokenithm_judgement.miss = miss;
    strncpy(
            brokenithm_judgement.status,
            status != NULL ? status : "",
            sizeof(brokenithm_judgement.status) - 1);
    brokenithm_judgement.status[sizeof(brokenithm_judgement.status) - 1] = '\0';
    LeaveCriticalSection(&brokenithm_judgement.lock);
}

static void brokenithm_build_judgement_json(char *out, size_t out_len)
{
    LONG critical;
    LONG justice;
    LONG attack;
    LONG miss;
    char status[32];

    if (out == NULL || out_len == 0) {
        return;
    }

    if (!brokenithm_judgement.initialized) {
        snprintf(
                out,
                out_len,
                "{\"critical\":0,\"justice\":0,\"attack\":0,\"miss\":0,\"status\":\"disabled\"}");
        return;
    }

    EnterCriticalSection(&brokenithm_judgement.lock);
    critical = brokenithm_judgement.critical;
    justice = brokenithm_judgement.justice;
    attack = brokenithm_judgement.attack;
    miss = brokenithm_judgement.miss;
    strncpy(status, brokenithm_judgement.status, sizeof(status) - 1);
    status[sizeof(status) - 1] = '\0';
    LeaveCriticalSection(&brokenithm_judgement.lock);

    snprintf(
            out,
            out_len,
            "{\"critical\":%ld,\"justice\":%ld,\"attack\":%ld,\"miss\":%ld,\"status\":\"%s\"}",
            critical,
            justice,
            attack,
            miss,
            status);
}

static void brokenithm_send_all(SOCKET client, const char *buf, int len)
{
    int sent = 0;

    while (sent < len) {
        int chunk = send(client, buf + sent, len - sent, 0);

        if (chunk <= 0) {
            break;
        }

        sent += chunk;
    }
}

#define BROKENITHM_MAX_SSE_CLIENTS 16
static volatile LONG brokenithm_sse_client_count = 0;

static void brokenithm_configure_sse_socket(SOCKET client)
{
    BOOL nodelay = TRUE;
    DWORD send_timeout = 2000;

    setsockopt(client, IPPROTO_TCP, TCP_NODELAY, (const char *) &nodelay, sizeof(nodelay));
    setsockopt(client, SOL_SOCKET, SO_SNDTIMEO, (const char *) &send_timeout, sizeof(send_timeout));
}

static void brokenithm_send_judgement_sse(SOCKET client)
{
    static const char header[] =
            "HTTP/1.1 200 OK\r\n"
            "Content-Type: text/event-stream; charset=utf-8\r\n"
            "Cache-Control: no-store\r\n"
            "Connection: keep-alive\r\n"
            "Access-Control-Allow-Origin: *\r\n\r\n";
    char last_json[256] = {0};
    DWORD last_send = 0;

    brokenithm_configure_sse_socket(client);
    brokenithm_send_all(client, header, (int) strlen(header));

    while (!brokenithm_web_stop_flag) {
        char json[256];
        char event[320];
        DWORD now = GetTickCount();

        brokenithm_build_judgement_json(json, sizeof(json));
        if (last_send == 0 || strcmp(json, last_json) != 0 || (DWORD) (now - last_send) >= 250) {
            int event_len = snprintf(event, sizeof(event), "data: %s\n\n", json);

            if (event_len <= 0 || send(client, event, event_len, 0) <= 0) {
                break;
            }

            strncpy(last_json, json, sizeof(last_json) - 1);
            last_json[sizeof(last_json) - 1] = '\0';
            last_send = now;
        }

        Sleep(8);
    }
}

static unsigned int __stdcall brokenithm_billboard_sse_thread_proc(void *ctx)
{
    static const char header[] =
            "HTTP/1.1 200 OK\r\n"
            "Content-Type: text/event-stream; charset=utf-8\r\n"
            "Cache-Control: no-store\r\n"
            "Connection: keep-alive\r\n"
            "Access-Control-Allow-Origin: *\r\n\r\n";
    SOCKET client = (SOCKET) (uintptr_t) ctx;
    char *json = (char *) malloc(32768);
    char *last_json = (char *) malloc(32768);
    char *event = (char *) malloc(32800);
    DWORD last_send = 0;

    if (json != NULL && last_json != NULL && event != NULL) {
        last_json[0] = '\0';
        brokenithm_configure_sse_socket(client);
        brokenithm_send_all(client, header, (int) strlen(header));

        while (!brokenithm_web_stop_flag) {
            DWORD now = GetTickCount();

            brokenithm_build_billboard_state_json(json, 32768);
            if (last_send == 0 || strcmp(json, last_json) != 0 || (DWORD) (now - last_send) >= 250) {
                int event_len = snprintf(event, 32800, "data: %s\n\n", json);
                int sent = 0;

                if (event_len <= 0) {
                    break;
                }

                while (sent < event_len) {
                    int chunk = send(client, event + sent, event_len - sent, 0);
                    if (chunk <= 0) {
                        sent = -1;
                        break;
                    }
                    sent += chunk;
                }

                if (sent < 0) {
                    break;
                }

                memcpy(last_json, json, strlen(json) + 1);
                last_send = now;
            }

            Sleep(8);
        }
    }

    free(event);
    free(last_json);
    free(json);
    closesocket(client);
    InterlockedDecrement(&brokenithm_sse_client_count);
    return 0;
}

static void brokenithm_start_billboard_sse(SOCKET client)
{
    HANDLE thread;

    if (InterlockedIncrement(&brokenithm_sse_client_count) > BROKENITHM_MAX_SSE_CLIENTS) {
        InterlockedDecrement(&brokenithm_sse_client_count);
        brokenithm_send_http_response(
                client,
                503,
                "Service Unavailable",
                "text/plain; charset=utf-8",
                "Too many SSE clients");
        closesocket(client);
        return;
    }

    thread = (HANDLE) _beginthreadex(
            NULL,
            0,
            brokenithm_billboard_sse_thread_proc,
            (void *) (uintptr_t) client,
            0,
            NULL);

    if (thread == NULL) {
        InterlockedDecrement(&brokenithm_sse_client_count);
        brokenithm_send_http_response(
                client,
                500,
                "Internal Server Error",
                "text/plain; charset=utf-8",
                "Could not start billboard SSE thread");
        closesocket(client);
        return;
    }

    CloseHandle(thread);
}

static unsigned int __stdcall brokenithm_judgement_sse_thread_proc(void *ctx)
{
    SOCKET client = (SOCKET) (uintptr_t) ctx;

    brokenithm_send_judgement_sse(client);
    closesocket(client);
    InterlockedDecrement(&brokenithm_sse_client_count);

    return 0;
}

static void brokenithm_start_judgement_sse(SOCKET client)
{
    HANDLE thread;

    if (InterlockedIncrement(&brokenithm_sse_client_count) > BROKENITHM_MAX_SSE_CLIENTS) {
        InterlockedDecrement(&brokenithm_sse_client_count);
        brokenithm_send_http_response(
                client,
                503,
                "Service Unavailable",
                "text/plain; charset=utf-8",
                "Too many SSE clients");
        closesocket(client);
        return;
    }

    thread = (HANDLE) _beginthreadex(
            NULL,
            0,
            brokenithm_judgement_sse_thread_proc,
            (void *) (uintptr_t) client,
            0,
            NULL);

    if (thread == NULL) {
        InterlockedDecrement(&brokenithm_sse_client_count);
        brokenithm_send_http_response(
                client,
                500,
                "Internal Server Error",
                "text/plain; charset=utf-8",
                "Could not start SSE thread");
        closesocket(client);
        return;
    }

    CloseHandle(thread);
}

static unsigned int __stdcall brokenithm_judgement_thread_proc(void *ctx)
{
    (void) ctx;

    Sleep(5000);

    while (!brokenithm_judgement.stop_flag) {
        uintptr_t fields[4] = {0, 0, 0, 0};

        brokenithm_judgement_set_status("scanning...");

        while (!brokenithm_judgement.stop_flag &&
                !brokenithm_judgement_find_fields(fields)) {
            Sleep(1500);
        }

        while (!brokenithm_judgement.stop_flag) {
            uint16_t raw[4];
            LONG critical;
            LONG justice;
            LONG attack;
            LONG miss;
            const char *status;

            if (!brokenithm_judgement_read_u16(fields[0], &raw[0]) ||
                    !brokenithm_judgement_read_u16(fields[1], &raw[1]) ||
                    !brokenithm_judgement_read_u16(fields[2], &raw[2]) ||
                    !brokenithm_judgement_read_u16(fields[3], &raw[3])) {
                brokenithm_judgement_set_status("scanning...");
                break;
            }

            critical = raw[0] > 30000 ? 0 : raw[0];
            justice = raw[1] > 30000 ? 0 : raw[1];
            attack = raw[2] > 30000 ? 0 : raw[2];
            miss = raw[3] > 30000 ? 0 : raw[3];
            status = critical == justice &&
                    justice == attack &&
                    attack == miss ? "IN MENU" : "PLAYING";

            brokenithm_judgement_set_values(
                    critical,
                    justice,
                    attack,
                    miss,
                    status);
            Sleep(50);
        }
    }

    return 0;
}

static void brokenithm_judgement_init(void)
{
    if (brokenithm_judgement.initialized) {
        return;
    }

    InitializeCriticalSection(&brokenithm_judgement.lock);
    brokenithm_judgement.initialized = true;
    brokenithm_judgement_set_values(0, 0, 0, 0, "init");

    brokenithm_judgement.thread = (HANDLE) _beginthreadex(
            NULL,
            0,
            brokenithm_judgement_thread_proc,
            NULL,
            0,
            NULL);

    if (brokenithm_judgement.thread == NULL) {
        brokenithm_judgement_set_status("thread failed");
    }
}

static void brokenithm_build_log_state_json(char *out, size_t out_len)
{
    struct brokenithm_json_writer writer;
    LONG next_seq;
    LONG start_seq;
    LONG end_seq;
    bool first;

    brokenithm_logs_init();
    brokenithm_json_init(&writer, out, out_len);

    if (brokenithm_logs.shared == NULL) {
        brokenithm_json_append(&writer, "{\"available\":false,\"nextSeq\":0,\"lines\":[]}");
        return;
    }

    next_seq = brokenithm_logs.shared->next_seq;
    end_seq = next_seq;
    start_seq = end_seq - 40;

    if (start_seq < 0) {
        start_seq = 0;
    }

    brokenithm_json_append(
            &writer,
            "{\"available\":true,\"nextSeq\":%ld,\"lines\":[",
            next_seq);

    first = true;

    for (LONG seq = start_seq; seq < end_seq; seq++) {
        const struct inject_log_ipc_entry *entry;

        entry = &brokenithm_logs.shared->entries[seq % INJECT_LOG_IPC_MAX_LINES];

        if (entry->seq != seq + 1 || entry->text[0] == '\0') {
            continue;
        }

        if (!first) {
            brokenithm_json_append(&writer, ",");
        }

        first = false;
        brokenithm_json_append(&writer, "{\"seq\":%ld,\"text\":", seq);
        brokenithm_json_append_escaped(&writer, entry->text);
        brokenithm_json_append(&writer, "}");
    }

    brokenithm_json_append(&writer, "]}");
}

static void brokenithm_url_decode(char *text)
{
    char *src = text;
    char *dst = text;

    while (*src != '\0') {
        if (*src == '%' &&
                isxdigit((unsigned char) src[1]) &&
                isxdigit((unsigned char) src[2])) {
            char hex[3] = {src[1], src[2], '\0'};
            *dst++ = (char) strtoul(hex, NULL, 16);
            src += 3;
        } else if (*src == '+') {
            *dst++ = ' ';
            src++;
        } else {
            *dst++ = *src++;
        }
    }

    *dst = '\0';
}

static void brokenithm_get_query_value(
        const char *query,
        const char *key,
        char *out,
        size_t out_len)
{
    const char *cursor;
    size_t key_len;

    if (out == NULL || out_len == 0) {
        return;
    }

    out[0] = '\0';

    if (query == NULL || key == NULL || *key == '\0') {
        return;
    }

    key_len = strlen(key);
    cursor = query;

    while (*cursor != '\0') {
        const char *next = strchr(cursor, '&');
        size_t pair_len = next != NULL ? (size_t) (next - cursor) : strlen(cursor);

        if (pair_len > key_len + 1 &&
                memcmp(cursor, key, key_len) == 0 &&
                cursor[key_len] == '=') {
            size_t value_len = pair_len - key_len - 1;
            if (value_len >= out_len) {
                value_len = out_len - 1;
            }

            memcpy(out, cursor + key_len + 1, value_len);
            out[value_len] = '\0';
            brokenithm_url_decode(out);
            return;
        }

        if (next == NULL) {
            break;
        }

        cursor = next + 1;
    }
}

static void brokenithm_parse_bits(
        const char *value,
        uint8_t *out,
        size_t count,
        uint8_t on_value)
{
    size_t i;

    memset(out, 0, count);

    if (value == NULL) {
        return;
    }

    for (i = 0; i < count && value[i] != '\0'; i++) {
        out[i] = value[i] == '1' ? on_value : 0;
    }
}

static void brokenithm_update_web_keys(const char *kf_str)
{
    size_t i;

    memset(web_air, 0, sizeof(web_air));
    memset(web_slider, 0, sizeof(web_slider));
    web_test = 0;
    web_service = 0;

    if (kf_str != NULL) {
        for (i = 0; i < _countof(web_air) && kf_str[i] != '\0'; i++) {
            web_air[i] = kf_str[i] == '1' ? 0x80 : 0;
        }

        for (i = 0; i < _countof(web_slider) && kf_str[i + _countof(web_air)] != '\0'; i++) {
            web_slider[i] =
                    kf_str[i + _countof(web_air)] == '1' ? 0x80 : 0;
        }
    }

    web_last_input_tick = GetTickCount();
    update_merged_inputs();
}

static bool brokenithm_http_has_header_value(
        const char *request,
        const char *header_name,
        const char *expected_value)
{
    const char *line = strstr(request, "\r\n");
    size_t name_len = strlen(header_name);
    size_t expected_len = strlen(expected_value);

    while (line != NULL) {
        const char *next;
        const char *val;
        size_t val_len;

        line += 2;
        if (line[0] == '\r' && line[1] == '\n') {
            break;
        }
        if (line[0] == '\0') {
            break;
        }

        next = strstr(line, "\r\n");
        if (_strnicmp(line, header_name, name_len) == 0 && line[name_len] == ':') {
            val = line + name_len + 1;
            while (*val == ' ' || *val == '\t') {
                val++;
            }
            val_len = next != NULL ? (size_t) (next - val) : strlen(val);
            while (val_len > 0 && (val[val_len - 1] == ' ' || val[val_len - 1] == '\t')) {
                val_len--;
            }
            if (val_len == expected_len && _strnicmp(val, expected_value, val_len) == 0) {
                return true;
            }
        }

        line = next;
    }

    return false;
}

static void brokenithm_send_http_bytes_ex(
        SOCKET client,
        int status,
        const char *status_text,
        const char *content_type,
        const void *body,
        size_t body_len,
        bool allow_cors)
{
    char header[256];
    int header_len;

    header_len = snprintf(
            header,
            sizeof(header),
            "HTTP/1.1 %d %s\r\n"
            "Content-Type: %s\r\n"
            "Content-Length: %u\r\n"
            "Cache-Control: no-store\r\n"
            "%s"
            "Connection: close\r\n\r\n",
            status,
            status_text,
            content_type != NULL ? content_type : "text/plain; charset=utf-8",
            (unsigned int) body_len,
            allow_cors ? "Access-Control-Allow-Origin: *\r\n" : "");

    send(client, header, header_len, 0);

    if (body != NULL && body_len > 0) {
        send(client, body, (int) body_len, 0);
    }
}

static void brokenithm_send_http_bytes(
        SOCKET client,
        int status,
        const char *status_text,
        const char *content_type,
        const void *body,
        size_t body_len)
{
    brokenithm_send_http_bytes_ex(
            client,
            status,
            status_text,
            content_type,
            body,
            body_len,
            true);
}

static void brokenithm_send_http_response(
        SOCKET client,
        int status,
        const char *status_text,
        const char *content_type,
        const char *body)
{
    if (body == NULL) {
        body = "";
    }

    brokenithm_send_http_bytes_ex(
            client,
            status,
            status_text,
            content_type,
            body,
            strlen(body),
            true);
}

static void brokenithm_send_http_response_no_cors(
        SOCKET client,
        int status,
        const char *status_text,
        const char *content_type,
        const char *body)
{
    if (body == NULL) {
        body = "";
    }

    brokenithm_send_http_bytes_ex(
            client,
            status,
            status_text,
            content_type,
            body,
            strlen(body),
            false);
}

static bool brokenithm_send_http_file(
        SOCKET client,
        const char *path,
        const char *content_type)
{
    FILE *fp;
    long size;
    void *data;
    size_t read_len;

    fp = fopen(path, "rb");

    if (fp == NULL) {
        return false;
    }

    if (fseek(fp, 0, SEEK_END) != 0) {
        fclose(fp);
        return false;
    }

    size = ftell(fp);

    if (size < 0 || fseek(fp, 0, SEEK_SET) != 0) {
        fclose(fp);
        return false;
    }

    data = NULL;

    if (size > 0) {
        data = malloc((size_t) size);

        if (data == NULL) {
            fclose(fp);
            return false;
        }

        read_len = fread(data, 1, (size_t) size, fp);

        if (read_len != (size_t) size) {
            free(data);
            fclose(fp);
            return false;
        }
    }

    fclose(fp);
    brokenithm_send_http_bytes(
            client,
            200,
            "OK",
            content_type,
            data,
            size > 0 ? (size_t) size : 0);
    free(data);

    return true;
}

static void brokenithm_build_led_json(char *out, size_t out_len)
{
    size_t i;
    int written;
    int total = 0;

    if (out == NULL || out_len == 0) {
        return;
    }

    if (FileMapping == NULL) {
        snprintf(out, out_len, "{\"aime\":\"000000\",\"slider\":[]}");
        return;
    }

    written = snprintf(
            out,
            out_len,
            "{\"aime\":\"%02X%02X%02X\",\"slider\":[",
            FileMapping->aimeLedRgbData[0],
            FileMapping->aimeLedRgbData[1],
            FileMapping->aimeLedRgbData[2]);
    if (written < 0) {
        out[0] = '\0';
        return;
    }

    total = written;

    for (i = 0; i < 32 && (size_t) total < out_len; i++) {
        written = snprintf(
                out + total,
                out_len - (size_t) total,
                "%s\"%02X%02X%02X\"",
                i == 0 ? "" : ",",
                FileMapping->ledRgbData[i * 3 + 0],
                FileMapping->ledRgbData[i * 3 + 1],
                FileMapping->ledRgbData[i * 3 + 2]);
        if (written < 0) {
            break;
        }
        total += written;
    }

    if ((size_t) total < out_len) {
        snprintf(out + total, out_len - (size_t) total, "]}");
    } else {
        out[out_len - 1] = '\0';
    }
}

static bool brokenithm_parse_long_value(const char *text, LONG *out)
{
    char *end;
    long value;

    if (text == NULL || text[0] == '\0' || out == NULL) {
        return false;
    }

    value = strtol(text, &end, 10);

    if (end == text || *end != '\0') {
        return false;
    }

    *out = (LONG) value;
    return true;
}

static bool brokenithm_parse_float_value(const char *text, float *out)
{
    char *end;
    float value;

    if (text == NULL || text[0] == '\0' || out == NULL) {
        return false;
    }

    value = (float) strtod(text, &end);

    if (end == text || *end != '\0') {
        return false;
    }

    *out = value;
    return true;
}

static void brokenithm_handle_system_action(const char *action)
{
    if (action == NULL || action[0] == '\0') {
        return;
    }

    if (_stricmp(action, "restart") == 0) {
        brokenithm_restart_via_start_bat();
        return;
    } else if (_stricmp(action, "exit") == 0) {
        brokenithm_exit_game();
        return;
    }

    if (FileMapping == NULL) {
        return;
    }

    if (_stricmp(action, "coin") == 0) {
        FileMapping->coinInsertion = 1;
    } else if (_stricmp(action, "card") == 0) {
        FileMapping->cardRead = 1;
    } else if (_stricmp(action, "test") == 0) {
        web_test = 0x80;
        update_merged_inputs();
        brokenithm_test_release_tick = GetTickCount() + 120;
    } else if (_stricmp(action, "testservice") == 0) {
        web_test = 0x80;
        web_service = 0x80;
        update_merged_inputs();
        brokenithm_test_release_tick = GetTickCount() + 120;
        brokenithm_service_release_tick = GetTickCount() + 120;
    } else if (_stricmp(action, "service") == 0) {
        web_service = 0x80;
        update_merged_inputs();
        brokenithm_service_release_tick = GetTickCount() + 120;
    }
}

static void brokenithm_handle_network_action(const char *query)
{
    char value_text[32];
    char toggle_name[32];
    LONG value;

    brokenithm_get_query_value(query, "toggle", toggle_name, sizeof(toggle_name));
    brokenithm_get_query_value(query, "value", value_text, sizeof(value_text));

    if (toggle_name[0] != '\0' && brokenithm_parse_long_value(value_text, &value)) {
        if (_stricmp(toggle_name, "udp") == 0) {
            brokenithm_udp_enabled = value != 0;
            brokenithm_network_dirty = true;
        } else if (_stricmp(toggle_name, "ios") == 0) {
            brokenithm_ios_enabled = value != 0;
#ifdef HAVE_IMOBILEDEVICE
            if (brokenithm_ios_enabled && !brokenithm_ios_thread_started) {
                brokenithm_ios_thread_started = true;
                _beginthreadex(
                        NULL,
                        0,
                        (unsigned int(__stdcall*)(void*)) chuni_io_idevice_thread_proc,
                        NULL,
                        0,
                        NULL);
            }
#endif
        } else if (_stricmp(toggle_name, "web") == 0) {
            brokenithm_web_enabled = value != 0;
            brokenithm_network_dirty = true;
        }
    }

    brokenithm_get_query_value(query, "udpPort", value_text, sizeof(value_text));
    if (brokenithm_parse_long_value(value_text, &value) && value >= 1 && value <= 65535) {
        brokenithm_udp_port = (uint16_t) value;
        brokenithm_network_dirty = true;
    }

    brokenithm_get_query_value(query, "webPort", value_text, sizeof(value_text));
    if (brokenithm_parse_long_value(value_text, &value) && value >= 1 && value <= 65535) {
        brokenithm_web_port = (uint16_t) value;
        brokenithm_network_dirty = true;
    }

    brokenithm_get_query_value(query, "apply", value_text, sizeof(value_text));
    if (value_text[0] == '1') {
        brokenithm_network_request_apply();
    }

    brokenithm_overlay_controls_publish("Network updated");
}

static void brokenithm_handle_card_command_request(const char *query)
{
    char type_text[32];
    char text[160];
    LONG command_type;

    brokenithm_get_query_value(query, "type", type_text, sizeof(type_text));
    brokenithm_get_query_value(query, "text", text, sizeof(text));

    if (!brokenithm_parse_long_value(type_text, &command_type)) {
        return;
    }

    brokenithm_send_card_overlay_command(command_type, text[0] != '\0' ? text : NULL);
}

static void brokenithm_handle_reader_command_request(const char *query)
{
    char id_text[32];
    char value_text[32];
    char text[160];
    LONG id;
    LONG value;

    brokenithm_get_query_value(query, "id", id_text, sizeof(id_text));
    brokenithm_get_query_value(query, "value", value_text, sizeof(value_text));
    brokenithm_get_query_value(query, "text", text, sizeof(text));

    if (!brokenithm_parse_long_value(id_text, &id)) {
        return;
    }

    if (!brokenithm_parse_long_value(value_text, &value)) {
        value = 1;
    }

    brokenithm_send_reader_control_command(id, value, text[0] != '\0' ? text : NULL);
}

static void brokenithm_handle_plugin_command_request(const char *query)
{
    char id_text[32];
    char value_text[32];
    char text[OVERLAY_CONTROLS_TEXT_LEN];
    LONG id;
    LONG value;

    brokenithm_get_query_value(query, "id", id_text, sizeof(id_text));
    brokenithm_get_query_value(query, "value", value_text, sizeof(value_text));
    brokenithm_get_query_value(query, "text", text, sizeof(text));

    if (!brokenithm_parse_long_value(id_text, &id)) {
        return;
    }

    if (!brokenithm_parse_long_value(value_text, &value)) {
        value = 1;
    }

    brokenithm_plugin_controls_send_command(id, value, text[0] != '\0' ? text : NULL);
}

static void brokenithm_handle_screen_resize_request(const char *query)
{
    char text[64];
    LONG enable = 0;
    LONG offset_x = 0;
    LONG offset_y = 0;
    LONG linear_filter = 1;
    LONG keep_aspect_ratio = 0;
    LONG reset = 0;
    float scale_x = 1.0f;
    float scale_y = 1.0f;

    brokenithm_screen_resize_init();

    if (brokenithm_screen_resize.shared == NULL) {
        return;
    }

    enable = brokenithm_screen_resize.shared->enable;
    scale_x = brokenithm_screen_resize.shared->scale_x;
    scale_y = brokenithm_screen_resize.shared->scale_y;
    offset_x = brokenithm_screen_resize.shared->offset_x;
    offset_y = brokenithm_screen_resize.shared->offset_y;
    linear_filter = brokenithm_screen_resize.shared->linear_filter;
    keep_aspect_ratio = brokenithm_screen_resize.shared->keep_aspect_ratio;

    brokenithm_get_query_value(query, "enable", text, sizeof(text));
    brokenithm_parse_long_value(text, &enable);
    brokenithm_get_query_value(query, "scaleX", text, sizeof(text));
    brokenithm_parse_float_value(text, &scale_x);
    brokenithm_get_query_value(query, "scaleY", text, sizeof(text));
    brokenithm_parse_float_value(text, &scale_y);
    brokenithm_get_query_value(query, "offsetX", text, sizeof(text));
    brokenithm_parse_long_value(text, &offset_x);
    brokenithm_get_query_value(query, "offsetY", text, sizeof(text));
    brokenithm_parse_long_value(text, &offset_y);
    brokenithm_get_query_value(query, "linearFilter", text, sizeof(text));
    brokenithm_parse_long_value(text, &linear_filter);
    brokenithm_get_query_value(query, "keepAspect", text, sizeof(text));
    brokenithm_parse_long_value(text, &keep_aspect_ratio);
    brokenithm_get_query_value(query, "reset", text, sizeof(text));
    brokenithm_parse_long_value(text, &reset);

    if (scale_x < (1.0f / 3.0f)) {
        scale_x = 1.0f / 3.0f;
    } else if (scale_x > 3.0f) {
        scale_x = 3.0f;
    }

    if (scale_y < (1.0f / 3.0f)) {
        scale_y = 1.0f / 3.0f;
    } else if (scale_y > 3.0f) {
        scale_y = 3.0f;
    }

    if (keep_aspect_ratio != 0) {
        scale_y = scale_x;
    }

    if (offset_x < -2048) {
        offset_x = -2048;
    } else if (offset_x > 2048) {
        offset_x = 2048;
    }

    if (offset_y < -2048) {
        offset_y = -2048;
    } else if (offset_y > 2048) {
        offset_y = 2048;
    }

    brokenithm_send_screen_resize_command(
            enable,
            scale_x,
            scale_y,
            offset_x,
            offset_y,
            linear_filter != 0,
            keep_aspect_ratio != 0,
            reset != 0);
}

static void brokenithm_network_request_apply(void)
{
    InterlockedExchange(&brokenithm_network_apply_pending, 1);
}

static void brokenithm_network_pump(void)
{
    if (InterlockedCompareExchange(&brokenithm_network_apply_pending, 0, 1) == 1) {
        brokenithm_network_apply();
        brokenithm_overlay_controls_publish("Network listeners restarted");
    }
}

static void brokenithm_format_web_remote_url(
        char *out,
        size_t out_len,
        uint16_t port)
{
    char host[256];
    char port_text[16];
    struct addrinfo hints;
    struct addrinfo *result;
    struct addrinfo *entry;
    const char *fallback = "127.0.0.1";

    if (out == NULL || out_len == 0) {
        return;
    }

    snprintf(out, out_len, "http://%s:%u/remote", fallback, port);
    out[out_len - 1] = '\0';

    if (gethostname(host, sizeof(host)) != 0) {
        return;
    }

    snprintf(port_text, sizeof(port_text), "%u", port);
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;

    if (getaddrinfo(host, port_text, &hints, &result) != 0) {
        return;
    }

    for (entry = result; entry != NULL; entry = entry->ai_next) {
        char ip[INET_ADDRSTRLEN];
        struct sockaddr_in *addr = (struct sockaddr_in *) entry->ai_addr;

        if (inet_ntop(AF_INET, &addr->sin_addr, ip, sizeof(ip)) == NULL) {
            continue;
        }

        if (strncmp(ip, "127.", 4) == 0) {
            continue;
        }

        snprintf(out, out_len, "http://%s:%u/remote", ip, port);
        out[out_len - 1] = '\0';
        break;
    }

    freeaddrinfo(result);
}

static void brokenithm_log_web_urls(uint16_t port)
{
    char host[256];
    char port_text[16];
    struct addrinfo hints;
    struct addrinfo *result;
    struct addrinfo *entry;

    dprintf("Brokenithm Web: panel listening on http://127.0.0.1:%u/\n", port);
    dprintf("Brokenithm Web: touch page http://127.0.0.1:%u/brokenithm\n", port);
    dprintf("Brokenithm Web: remote page http://127.0.0.1:%u/remote\n", port);

    if (gethostname(host, sizeof(host)) != 0) {
        return;
    }

    snprintf(port_text, sizeof(port_text), "%u", port);
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;

    if (getaddrinfo(host, port_text, &hints, &result) != 0) {
        return;
    }

    for (entry = result; entry != NULL; entry = entry->ai_next) {
        char ip[INET_ADDRSTRLEN];
        struct sockaddr_in *addr = (struct sockaddr_in *) entry->ai_addr;

        if (inet_ntop(AF_INET, &addr->sin_addr, ip, sizeof(ip)) != NULL) {
            dprintf("Brokenithm Web: available at http://%s:%u/\n", ip, port);
        }
    }

    freeaddrinfo(result);
}

static void brokenithm_overlay_get_key_path(wchar_t *path, size_t count)
{
    HMODULE module;

    if (path == NULL || count == 0) {
        return;
    }

    path[0] = L'\0';

    module = NULL;

    if (!GetModuleHandleExW(
            GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            (LPCWSTR) brokenithm_overlay_get_key_path,
            &module)) {
        return;
    }

    if (GetModuleFileNameW(module, path, (DWORD) count) == 0) {
        path[0] = L'\0';
    }
}

static void brokenithm_overlay_controls_init(void)
{
    wchar_t key_path[MAX_PATH];
    char mapping_name[64];
    DWORD error;

    if (brokenithm_overlay_controls.initialized) {
        return;
    }

    memset(&brokenithm_overlay_controls, 0, sizeof(brokenithm_overlay_controls));
    brokenithm_overlay_get_key_path(key_path, sizeof(key_path));
    overlay_controls_ipc_format_name_w(mapping_name, sizeof(mapping_name), key_path);

    brokenithm_overlay_controls.mapping = CreateFileMappingA(
            INVALID_HANDLE_VALUE,
            NULL,
            PAGE_READWRITE,
            0,
            sizeof(*brokenithm_overlay_controls.shared),
            mapping_name);
    if (brokenithm_overlay_controls.mapping == NULL) {
        brokenithm_overlay_controls.initialized = true;
        return;
    }

    error = GetLastError();
    brokenithm_overlay_controls.shared =
            (struct overlay_controls_ipc_shared *) MapViewOfFile(
                    brokenithm_overlay_controls.mapping,
                    FILE_MAP_ALL_ACCESS,
                    0,
                    0,
                    sizeof(*brokenithm_overlay_controls.shared));
    if (brokenithm_overlay_controls.shared == NULL) {
        CloseHandle(brokenithm_overlay_controls.mapping);
        brokenithm_overlay_controls.mapping = NULL;
        brokenithm_overlay_controls.initialized = true;
        return;
    }

    if (error != ERROR_ALREADY_EXISTS) {
        memset(
                brokenithm_overlay_controls.shared,
                0,
                sizeof(*brokenithm_overlay_controls.shared));
    }

    brokenithm_overlay_controls.last_command_seq =
            brokenithm_overlay_controls.shared->command_seq;
    brokenithm_overlay_controls.initialized = true;
}

static void brokenithm_network_apply(void);

static void brokenithm_overlay_controls_publish(const char *message)
{
    char status[OVERLAY_CONTROLS_STATUS_LEN];
    char web_url[80];
    struct overlay_control_item *item;

    brokenithm_overlay_controls_init();

    if (brokenithm_overlay_controls.shared == NULL) {
        return;
    }

    brokenithm_overlay_controls.shared->api_version = OVERLAY_CONTROLS_API_VERSION;
    strncpy(
            brokenithm_overlay_controls.shared->provider,
            "brokenithm",
            sizeof(brokenithm_overlay_controls.shared->provider) - 1);
    brokenithm_overlay_controls.shared->provider[
            sizeof(brokenithm_overlay_controls.shared->provider) - 1] = '\0';
    strncpy(
            brokenithm_overlay_controls.shared->title,
            "Brokenithm Controls",
            sizeof(brokenithm_overlay_controls.shared->title) - 1);
    brokenithm_overlay_controls.shared->title[
            sizeof(brokenithm_overlay_controls.shared->title) - 1] = '\0';

    memset(
            brokenithm_overlay_controls.shared->items,
            0,
            sizeof(brokenithm_overlay_controls.shared->items));
    brokenithm_overlay_controls.shared->item_count = 8;

    item = &brokenithm_overlay_controls.shared->items[0];
    item->id = BROKENITHM_CMD_UDP_TOGGLE;
    item->kind = OVERLAY_CONTROL_KIND_TOGGLE;
    item->value = brokenithm_udp_enabled ? 1 : 0;
    strncpy(item->label, "UDP Input", sizeof(item->label) - 1);
    strncpy(item->help, "Brokenithm Android and other UDP bridges", sizeof(item->help) - 1);

    item = &brokenithm_overlay_controls.shared->items[1];
    item->id = BROKENITHM_CMD_IOS_TOGGLE;
    item->kind = OVERLAY_CONTROL_KIND_TOGGLE;
    item->value = brokenithm_ios_enabled ? 1 : 0;
    strncpy(item->label, "iOS USB", sizeof(item->label) - 1);
    strncpy(item->help, "Brokenithm Panel over USB, no port setting", sizeof(item->help) - 1);

    item = &brokenithm_overlay_controls.shared->items[2];
    item->id = BROKENITHM_CMD_WEB_TOGGLE;
    item->kind = OVERLAY_CONTROL_KIND_TOGGLE;
    item->value = brokenithm_web_enabled ? 1 : 0;
    strncpy(item->label, "Web Panel", sizeof(item->label) - 1);
    strncpy(item->help, "Built-in browser panel served by brokenithm.dll", sizeof(item->help) - 1);

    item = &brokenithm_overlay_controls.shared->items[3];
    item->id = BROKENITHM_CMD_UDP_PORT_DEC;
    item->kind = OVERLAY_CONTROL_KIND_BUTTON;
    _snprintf(item->label, sizeof(item->label), "UDP Port - (%u)", brokenithm_udp_port);
    strncpy(item->help, "Decrease UDP port by 1, then apply network", sizeof(item->help) - 1);

    item = &brokenithm_overlay_controls.shared->items[4];
    item->id = BROKENITHM_CMD_UDP_PORT_INC;
    item->kind = OVERLAY_CONTROL_KIND_BUTTON;
    _snprintf(item->label, sizeof(item->label), "UDP Port + (%u)", brokenithm_udp_port);
    strncpy(item->help, "Increase UDP port by 1, then apply network", sizeof(item->help) - 1);

    item = &brokenithm_overlay_controls.shared->items[5];
    item->id = BROKENITHM_CMD_WEB_PORT_DEC;
    item->kind = OVERLAY_CONTROL_KIND_BUTTON;
    _snprintf(item->label, sizeof(item->label), "Web Port - (%u)", brokenithm_web_port);
    strncpy(item->help, "Decrease web panel port by 1, then apply network", sizeof(item->help) - 1);

    item = &brokenithm_overlay_controls.shared->items[6];
    item->id = BROKENITHM_CMD_WEB_PORT_INC;
    item->kind = OVERLAY_CONTROL_KIND_BUTTON;
    _snprintf(item->label, sizeof(item->label), "Web Port + (%u)", brokenithm_web_port);
    strncpy(item->help, "Increase web panel port by 1, then apply network", sizeof(item->help) - 1);

    item = &brokenithm_overlay_controls.shared->items[7];
    item->id = BROKENITHM_CMD_APPLY_NETWORK;
    item->kind = OVERLAY_CONTROL_KIND_BUTTON;
    strncpy(item->label, "Apply Network", sizeof(item->label) - 1);
    strncpy(item->help, "Restart UDP/Web listeners using the current toggles and ports", sizeof(item->help) - 1);

    if (brokenithm_web_enabled) {
        brokenithm_format_web_remote_url(
                web_url,
                sizeof(web_url),
                brokenithm_web_port != 0 ? brokenithm_web_port : 4420);
        _snprintf(
                status,
                sizeof(status),
                "UDP %s @ %u | iOS %s | Web %s%s%s",
                brokenithm_udp_enabled ? "on" : "off",
                brokenithm_udp_port,
                brokenithm_ios_enabled ? "on" : "off",
                web_url,
                brokenithm_network_dirty ? " | pending apply" : "",
                message != NULL ? " | " : "");
    } else {
        _snprintf(
                status,
                sizeof(status),
                "UDP %s @ %u | iOS %s | Web off @ %u%s%s",
                brokenithm_udp_enabled ? "on" : "off",
                brokenithm_udp_port,
                brokenithm_ios_enabled ? "on" : "off",
                brokenithm_web_port,
                brokenithm_network_dirty ? " | pending apply" : "",
                message != NULL ? " | " : "");
    }
    status[sizeof(status) - 1] = '\0';

    if (message != NULL) {
        strncat(
                status,
                message,
                sizeof(status) - strlen(status) - 1);
    }

    strncpy(
            brokenithm_overlay_controls.shared->status,
            status,
            sizeof(brokenithm_overlay_controls.shared->status) - 1);
    brokenithm_overlay_controls.shared->status[
            sizeof(brokenithm_overlay_controls.shared->status) - 1] = '\0';

    InterlockedIncrement(&brokenithm_overlay_controls.shared->publish_seq);
}

static void brokenithm_overlay_controls_handle_command(void)
{
    LONG seq;
    LONG command_id;

    if (InterlockedCompareExchange(
                &brokenithm_overlay_controls.command_busy,
                1,
                0) != 0) {
        return;
    }

    brokenithm_overlay_controls_init();

    if (brokenithm_overlay_controls.shared == NULL) {
        goto done;
    }

    seq = brokenithm_overlay_controls.shared->command_seq;
    if (seq == brokenithm_overlay_controls.last_command_seq) {
        goto done;
    }

    command_id = brokenithm_overlay_controls.shared->command_id;

    switch (command_id) {
    case BROKENITHM_CMD_UDP_TOGGLE:
        brokenithm_udp_enabled =
                brokenithm_overlay_controls.shared->command_value != 0;
        brokenithm_network_dirty = true;
        brokenithm_overlay_controls_publish("UDP toggled");
        break;
    case BROKENITHM_CMD_IOS_TOGGLE:
        brokenithm_ios_enabled =
                brokenithm_overlay_controls.shared->command_value != 0;
#ifdef HAVE_IMOBILEDEVICE
        if (brokenithm_ios_enabled && !brokenithm_ios_thread_started) {
            brokenithm_ios_thread_started = true;
            _beginthreadex(
                    NULL,
                    0,
                    (unsigned int(__stdcall*)(void*)) chuni_io_idevice_thread_proc,
                    NULL,
                    0,
                    NULL);
        }
#endif
        brokenithm_overlay_controls_publish("iOS USB toggled");
        break;
    case BROKENITHM_CMD_WEB_TOGGLE:
        brokenithm_web_enabled =
                brokenithm_overlay_controls.shared->command_value != 0;
        brokenithm_network_dirty = true;
        brokenithm_overlay_controls_publish("Web panel toggled");
        break;
    case BROKENITHM_CMD_UDP_PORT_DEC:
        if (brokenithm_udp_port > 1) {
            brokenithm_udp_port--;
            brokenithm_network_dirty = true;
        }
        brokenithm_overlay_controls_publish("UDP port changed");
        break;
    case BROKENITHM_CMD_UDP_PORT_INC:
        if (brokenithm_udp_port < 65535) {
            brokenithm_udp_port++;
            brokenithm_network_dirty = true;
        }
        brokenithm_overlay_controls_publish("UDP port changed");
        break;
    case BROKENITHM_CMD_WEB_PORT_DEC:
        if (brokenithm_web_port > 1) {
            brokenithm_web_port--;
            brokenithm_network_dirty = true;
        }
        brokenithm_overlay_controls_publish("Web port changed");
        break;
    case BROKENITHM_CMD_WEB_PORT_INC:
        if (brokenithm_web_port < 65535) {
            brokenithm_web_port++;
            brokenithm_network_dirty = true;
        }
        brokenithm_overlay_controls_publish("Web port changed");
        break;
    case BROKENITHM_CMD_APPLY_NETWORK:
        brokenithm_network_request_apply();
        brokenithm_overlay_controls_publish("Network apply queued");
        break;
    default:
        break;
    }

    brokenithm_overlay_controls.last_command_seq = seq;
    InterlockedExchange(&brokenithm_overlay_controls.shared->command_ack, seq);

done:
    InterlockedExchange(&brokenithm_overlay_controls.command_busy, 0);
}

static unsigned int __stdcall chuni_io_web_thread_proc(void *ctx)
{
    struct sockaddr_in addr;
    uint16_t port = brokenithm_web_port != 0 ? brokenithm_web_port : 4420;

    (void) ctx;

    brokenithm_web_socket = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (brokenithm_web_socket == INVALID_SOCKET) {
        dprintf("Brokenithm Web: socket failed: %d\n", WSAGetLastError());
        return 1;
    }

    {
        BOOL reuse = TRUE;
        setsockopt(
                brokenithm_web_socket,
                SOL_SOCKET,
                SO_REUSEADDR,
                (const char *) &reuse,
                sizeof(reuse));
    }

    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(brokenithm_bind_local_only ? INADDR_LOOPBACK : INADDR_ANY);
    addr.sin_port = htons(port);

    if (bind(
            brokenithm_web_socket,
            (struct sockaddr *) &addr,
            sizeof(addr)) == SOCKET_ERROR) {
        dprintf("Brokenithm Web: bind failed on port %u: %d\n", port, WSAGetLastError());
        closesocket(brokenithm_web_socket);
        brokenithm_web_socket = INVALID_SOCKET;
        return 1;
    }

    if (listen(brokenithm_web_socket, 4) == SOCKET_ERROR) {
        dprintf("Brokenithm Web: listen failed: %d\n", WSAGetLastError());
        closesocket(brokenithm_web_socket);
        brokenithm_web_socket = INVALID_SOCKET;
        return 1;
    }

    brokenithm_log_web_urls(port);

    while (!brokenithm_web_stop_flag) {
        SOCKET client;
        char request[4096];
        int recv_len;
        fd_set readfds;
        struct timeval timeout;

        FD_ZERO(&readfds);
        FD_SET(brokenithm_web_socket, &readfds);
        timeout.tv_sec = 0;
        timeout.tv_usec = 250000;

        if (select(0, &readfds, NULL, NULL, &timeout) <= 0) {
            continue;
        }

        client = accept(brokenithm_web_socket, NULL, NULL);
        if (client == INVALID_SOCKET) {
            continue;
        }

        {
            DWORD recv_timeout = 2000;
            setsockopt(
                    client,
                    SOL_SOCKET,
                    SO_RCVTIMEO,
                    (const char *) &recv_timeout,
                    sizeof(recv_timeout));
        }

        recv_len = recv(client, request, sizeof(request) - 1, 0);
        if (recv_len <= 0) {
            closesocket(client);
            continue;
        }

        request[recv_len] = '\0';

        {
            char method[8] = {0};
            char uri[1024] = {0};
            char *query;

            sscanf(request, "%7s %1023s", method, uri);
            query = strchr(uri, '?');
            if (query != NULL) {
                *query++ = '\0';
            }

            if (strcmp(method, "GET") != 0) {
                brokenithm_send_http_response(client, 405, "Method Not Allowed", "text/plain; charset=utf-8", "GET only");
            } else if (strcmp(uri, "/") == 0 || strcmp(uri, "/index.html") == 0) {
                brokenithm_send_http_response(
                        client,
                        200,
                        "OK",
                        "text/html; charset=utf-8",
                        brokenithm_web_entry_page);
            } else if (strcmp(uri, "/brokenithm") == 0 || strcmp(uri, "/brokenithm/") == 0) {
                brokenithm_send_http_response(
                        client,
                        200,
                        "OK",
                        "text/html; charset=utf-8",
                        brokenithm_web_page);
            } else if (strcmp(uri, "/remote") == 0 || strcmp(uri, "/remote/") == 0) {
                brokenithm_send_http_response(
                        client,
                        200,
                        "OK",
                        "text/html; charset=utf-8",
                        brokenithm_web_remote_page);
            } else if (strcmp(uri, "/reader") == 0 || strcmp(uri, "/reader/") == 0) {
                brokenithm_send_http_response(
                        client,
                        200,
                        "OK",
                        "text/html; charset=utf-8",
                        brokenithm_web_remote_page);
            } else if (strcmp(uri, "/billboard") == 0 || strcmp(uri, "/billboard/") == 0) {
                brokenithm_send_http_response(
                        client,
                        200,
                        "OK",
                        "text/html; charset=utf-8",
                        brokenithm_web_billboard_page);
            } else if (strcmp(uri, "/obs") == 0 || strcmp(uri, "/obs/") == 0) {
                brokenithm_send_http_response(
                        client,
                        200,
                        "OK",
                        "text/html; charset=utf-8",
                        brokenithm_web_obs_page);
            } else if (strcmp(uri, "/json5.js") == 0) {
                brokenithm_send_http_response(
                        client,
                        200,
                        "OK",
                        "text/javascript; charset=utf-8",
                        brokenithm_json5_js);
            } else if (strcmp(uri, "/layout.json5") == 0) {
                if (!brokenithm_send_http_file(
                        client,
                        "layout.json5",
                        "text/plain; charset=utf-8")) {
                    brokenithm_send_http_response(
                            client,
                            200,
                            "OK",
                            "text/plain; charset=utf-8",
                            brokenithm_default_layout);
                }
            } else if (strcmp(uri, "/bg.jpg") == 0) {
                if (!brokenithm_send_http_file(client, "bg.jpg", "image/jpeg")) {
                    brokenithm_send_http_response(
                            client,
                            404,
                            "Not Found",
                            "text/plain; charset=utf-8",
                            "Could not load bg.jpg");
                }
            } else if (strcmp(uri, "/sync_method") == 0) {
                char body[64];

                snprintf(
                        body,
                        sizeof(body),
                        "{\"method\":\"http\",\"led\":%s}",
                        FileMapping != NULL ? "true" : "false");
                brokenithm_send_http_response(
                        client,
                        200,
                        "OK",
                        "text/plain; charset=utf-8",
                        body);
            } else if (strcmp(uri, "/kf") == 0) {
                char key_flags[64] = {0};

                brokenithm_get_query_value(query, "k", key_flags, sizeof(key_flags));
                brokenithm_update_web_keys(key_flags);
                brokenithm_send_http_response(
                        client,
                        200,
                        "OK",
                        "text/plain; charset=utf-8",
                        "");
            } else if (strcmp(uri, "/ledstatus") == 0) {
                if (FileMapping == NULL) {
                    brokenithm_send_http_response(
                            client,
                            404,
                            "Not Found",
                            "text/plain; charset=utf-8",
                            "");
                } else {
                    brokenithm_send_http_bytes(
                            client,
                            200,
                            "OK",
                            "application/octet-stream",
                            FileMapping->ledRgbData,
                            sizeof(FileMapping->ledRgbData));
                }
            } else if (strcmp(uri, "/state") == 0) {
                char slider_bits[64] = {0};
                char air_bits[16] = {0};
                char test_value[8] = {0};
                char service_value[8] = {0};

                brokenithm_get_query_value(query, "slider", slider_bits, sizeof(slider_bits));
                brokenithm_get_query_value(query, "air", air_bits, sizeof(air_bits));
                brokenithm_get_query_value(query, "test", test_value, sizeof(test_value));
                brokenithm_get_query_value(query, "service", service_value, sizeof(service_value));

                brokenithm_parse_bits(slider_bits, web_slider, 32, 0x80);
                brokenithm_parse_bits(air_bits, web_air, 6, 0x80);
                web_test = test_value[0] == '1';
                web_service = service_value[0] == '1';
                web_last_input_tick = GetTickCount();
                update_merged_inputs();

                brokenithm_send_http_response(client, 200, "OK", "text/plain; charset=utf-8", "OK");
            } else if (strcmp(uri, "/func") == 0) {
                char button[16] = {0};

                brokenithm_get_query_value(query, "btn", button, sizeof(button));

                if (FileMapping != NULL) {
                    if (_stricmp(button, "coin") == 0) {
                        FileMapping->coinInsertion = 1;
                    } else if (_stricmp(button, "card") == 0) {
                        FileMapping->cardRead = 1;
                    }
                }

                brokenithm_send_http_response(client, 200, "OK", "text/plain; charset=utf-8", "OK");
            } else if (strcmp(uri, "/led") == 0) {
                char body[1024];
                brokenithm_build_led_json(body, sizeof(body));
                brokenithm_send_http_response(client, 200, "OK", "application/json; charset=utf-8", body);
            } else if (strcmp(uri, "/data") == 0 || strcmp(uri, "/api/judgement/data") == 0) {
                char body[256];

                brokenithm_build_judgement_json(body, sizeof(body));
                brokenithm_send_http_response(
                        client,
                        200,
                        "OK",
                        "application/json; charset=utf-8",
                        body);
            } else if (strcmp(uri, "/events") == 0 || strcmp(uri, "/api/judgement/events") == 0) {
                brokenithm_start_judgement_sse(client);
                client = INVALID_SOCKET;
            } else if (strcmp(uri, "/api/remote/state") == 0) {
                static char body[32768];

                brokenithm_build_remote_state_json(body, sizeof(body));
                brokenithm_send_http_response_no_cors(
                        client,
                        200,
                        "OK",
                        "application/json; charset=utf-8",
                        body);
            } else if (strcmp(uri, "/api/remote/system") == 0) {
                if (!brokenithm_http_has_header_value(request, "X-Brokenithm-Remote", "1")) {
                    brokenithm_send_http_response_no_cors(
                            client,
                            403,
                            "Forbidden",
                            "text/plain; charset=utf-8",
                            "Missing X-Brokenithm-Remote header");
                } else {
                    char action[32] = {0};

                    brokenithm_get_query_value(query, "action", action, sizeof(action));
                    brokenithm_handle_system_action(action);
                    brokenithm_send_http_response_no_cors(
                            client,
                            200,
                            "OK",
                            "text/plain; charset=utf-8",
                            "OK");
                }
            } else if (strcmp(uri, "/api/remote/network") == 0) {
                if (!brokenithm_http_has_header_value(request, "X-Brokenithm-Remote", "1")) {
                    brokenithm_send_http_response_no_cors(
                            client,
                            403,
                            "Forbidden",
                            "text/plain; charset=utf-8",
                            "Missing X-Brokenithm-Remote header");
                } else {
                    brokenithm_handle_network_action(query);
                    brokenithm_send_http_response_no_cors(
                            client,
                            200,
                            "OK",
                            "text/plain; charset=utf-8",
                            "OK");
                }
            } else if (strcmp(uri, "/api/remote/screen-resize") == 0) {
                brokenithm_handle_screen_resize_request(query);
                brokenithm_send_http_response_no_cors(
                        client,
                        200,
                        "OK",
                        "text/plain; charset=utf-8",
                        "OK");
            } else if (strcmp(uri, "/api/remote/card-command") == 0) {
                brokenithm_handle_card_command_request(query);
                brokenithm_send_http_response_no_cors(
                        client,
                        200,
                        "OK",
                        "text/plain; charset=utf-8",
                        "OK");
            } else if (strcmp(uri, "/api/remote/reader-command") == 0) {
                brokenithm_handle_reader_command_request(query);
                brokenithm_send_http_response_no_cors(
                        client,
                        200,
                        "OK",
                        "text/plain; charset=utf-8",
                        "OK");
            } else if (strcmp(uri, "/api/remote/plugin-command") == 0) {
                brokenithm_handle_plugin_command_request(query);
                brokenithm_send_http_response_no_cors(
                        client,
                        200,
                        "OK",
                        "text/plain; charset=utf-8",
                        "OK");
            } else if (strcmp(uri, "/api/remote/logs") == 0) {
                static char body[32768];

                brokenithm_build_log_state_json(body, sizeof(body));
                brokenithm_send_http_response_no_cors(
                        client,
                        200,
                        "OK",
                        "application/json; charset=utf-8",
                        body);
            } else if (strcmp(uri, "/api/billboard/state") == 0) {
                static char body[32768];

                brokenithm_build_billboard_state_json(body, sizeof(body));
                brokenithm_send_http_response(
                        client,
                        200,
                        "OK",
                        "application/json; charset=utf-8",
                        body);
            } else if (strcmp(uri, "/api/billboard/events") == 0) {
                brokenithm_start_billboard_sse(client);
                client = INVALID_SOCKET;
            } else {
                brokenithm_send_http_response(client, 404, "Not Found", "text/plain; charset=utf-8", "Not found");
            }
        }

        if (client != INVALID_SOCKET) {
            closesocket(client);
        }
    }

    if (brokenithm_web_socket != INVALID_SOCKET) {
        closesocket(brokenithm_web_socket);
        brokenithm_web_socket = INVALID_SOCKET;
    }

    return 0;
}

static void brokenithm_network_stop_udp(void)
{
    if (brokenithm_udp_thread == NULL) {
        return;
    }

    brokenithm_udp_stop_flag = true;
    WaitForSingleObject(brokenithm_udp_thread, INFINITE);
    CloseHandle(brokenithm_udp_thread);
    brokenithm_udp_thread = NULL;
    brokenithm_udp_stop_flag = false;

    memset(android_slider, 0, sizeof(android_slider));
    memset(android_air, 0, sizeof(android_air));
    android_test = 0;
    android_service = 0;
    update_merged_inputs();
}

static void brokenithm_network_start_udp(void)
{
    if (!brokenithm_udp_enabled || brokenithm_udp_thread != NULL) {
        return;
    }

    brokenithm_udp_thread = (HANDLE) _beginthreadex(
            NULL,
            0,
            chuni_io_android_thread_proc,
            NULL,
            0,
            NULL);
}

static void brokenithm_network_stop_web(void)
{
    if (chuni_io_web_thread == NULL) {
        return;
    }

    brokenithm_web_stop_flag = true;
    WaitForSingleObject(chuni_io_web_thread, INFINITE);
    CloseHandle(chuni_io_web_thread);
    chuni_io_web_thread = NULL;
    brokenithm_web_stop_flag = false;

    memset(web_slider, 0, sizeof(web_slider));
    memset(web_air, 0, sizeof(web_air));
    web_test = 0;
    web_service = 0;
    web_last_input_tick = 0;
    update_merged_inputs();
}

static void brokenithm_network_start_web(void)
{
    if (!brokenithm_web_enabled || chuni_io_web_thread != NULL) {
        return;
    }

    chuni_io_web_thread = (HANDLE) _beginthreadex(
            NULL,
            0,
            chuni_io_web_thread_proc,
            NULL,
            0,
            NULL);
}

static void brokenithm_network_apply(void)
{
    brokenithm_network_stop_udp();
    brokenithm_network_stop_web();
    brokenithm_network_start_udp();
    brokenithm_network_start_web();
    brokenithm_network_dirty = false;
}

void initSharedMemory()
{
    if (FileMapping)
    {
        return;
    }
    if ((FileMappingHandle = CreateFileMapping(INVALID_HANDLE_VALUE, 0, PAGE_READWRITE, 0, sizeof(IPCMemoryInfo), BROKENITHM_SHM_NAME)) == 0)
    {
        return;
    }

    if ((FileMapping = (IPCMemoryInfo *)MapViewOfFile(FileMappingHandle, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(IPCMemoryInfo))) == 0)

    {
        return;
    }

    memset(FileMapping, 0, sizeof(IPCMemoryInfo));
    SetThreadExecutionState(ES_DISPLAY_REQUIRED | ES_CONTINUOUS);
}

HRESULT chuni_io_jvs_init(void)
{
    chuni_io_config_load(&chuni_io_cfg, get_config_path());
    brokenithm_udp_enabled = chuni_io_cfg.brokenithm_udp;
    brokenithm_udp_port = chuni_io_cfg.brokenithm_udp_port;
    brokenithm_ios_enabled = chuni_io_cfg.brokenithm_ios;
    brokenithm_web_enabled = chuni_io_cfg.brokenithm_web_server;
    brokenithm_web_port = chuni_io_cfg.brokenithm_web_port;
    brokenithm_bind_local_only = chuni_io_cfg.brokenithm_bind_local_only;
    brokenithm_network_dirty = false;

    initSharedMemory();
    brokenithm_judgement_init();

    WSADATA wsaData;
    if (WSAStartup(MAKEWORD(2, 2), &wsaData) == 0) {
        dprintf("%s", "Brokenithm: WSAStartup success\n");
        brokenithm_network_apply();
    } else {
        dprintf("Brokenithm: WSAStartup failed: %d\n", WSAGetLastError());
    }

#ifdef HAVE_IMOBILEDEVICE
    if (brokenithm_ios_enabled) {
        brokenithm_ios_thread_started = true;
        _beginthreadex(NULL, 0, (unsigned int(__stdcall*)(void*))chuni_io_idevice_thread_proc, NULL, 0, NULL);
    }
#endif

    brokenithm_overlay_controls_publish("Brokenithm controls ready");

    return S_OK;
}

void chuni_io_jvs_read_coin_counter(uint16_t *out)
{
    if (out == NULL)
    {
        return;
    }

    if (FileMapping && FileMapping->coinInsertion)
    {
        chuni_io_coins++;
        FileMapping->coinInsertion = 0;
    }
    else
    {
        if (check_keys(chuni_io_cfg.vk_coin, 8))
        {
            if (!chuni_io_coin)
            {
                chuni_io_coin = true;
                chuni_io_coins++;
            }
        }
        else
        {
            chuni_io_coin = false;
        }
    }

    *out = chuni_io_coins;
}

void chuni_io_jvs_poll(uint8_t *opbtn, uint8_t *beams)
{
    size_t i;

    brokenithm_overlay_controls_handle_command();
    brokenithm_network_pump();
    brokenithm_update_momentary_buttons();
    update_merged_inputs();

    if ((FileMapping && FileMapping->testBtn) || check_keys(chuni_io_cfg.vk_test, 8))
    {
        *opbtn |= 0x01; /* Test */
    }

    if ((FileMapping && FileMapping->serviceBtn) || check_keys(chuni_io_cfg.vk_service, 8))
    {
        *opbtn |= 0x02; /* Service */
    }

    for (i = 0; i < 6; i++)
    {
        if (FileMapping && FileMapping->airIoStatus[i])
        {
            *beams |= (1 << i);
        }
    }
}

void chuni_io_jvs_set_coin_blocker(bool open)
{
}

HRESULT chuni_io_slider_init(void)
{
    return S_OK;
}

void chuni_io_slider_start(chuni_io_slider_callback_t callback)
{
    if (chuni_io_slider_thread != NULL)
    {
        return;
    }

    chuni_io_slider_thread = (HANDLE)_beginthreadex(
        NULL,
        0,
        chuni_io_slider_thread_proc,
        callback,
        0,
        NULL);
}

void chuni_io_slider_stop(void)
{
    if (chuni_io_slider_thread == NULL)
    {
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
    if (FileMapping)
    {
        memcpy(FileMapping->ledRgbData, rgb, 32 * 3);
    }
}

static unsigned int __stdcall chuni_io_slider_thread_proc(void *ctx)
{
    chuni_io_slider_callback_t callback;
    uint8_t pressure[32] = {0};

    callback = (chuni_io_slider_callback_t)ctx;

    while (!chuni_io_slider_stop_flag)
    {
        brokenithm_overlay_controls_handle_command();
        brokenithm_network_pump();
        update_merged_inputs();

        if (FileMapping)
        {
            memcpy(pressure, FileMapping->sliderIoStatus, 32);
        }

        callback(pressure);
        Sleep(1);
    }

    return 0;
}

uint16_t chuni_io_get_api_version(void)
{
    return 0x0100;
}

HRESULT chuni_io_led_init(uint8_t nth)
{
    return S_OK;
}

void chuni_io_led_set_colors(uint8_t nth, const uint8_t *rgb)
{

}

static uint8_t ios_slider[32];
static uint8_t ios_air[6];
static uint8_t ios_test;
static uint8_t ios_service;

static void update_merged_inputs() {
    if (!FileMapping) return;

    brokenithm_update_momentary_buttons();
    brokenithm_web_refresh_timeout();

    for (int i=0; i<32; i++) {
        FileMapping->sliderIoStatus[i] =
                (brokenithm_ios_enabled ? ios_slider[i] : 0)
                | (brokenithm_udp_enabled ? android_slider[i] : 0)
                | (brokenithm_web_enabled ? web_slider[i] : 0);
    }
    for (int i=0; i<6; i++) {
        FileMapping->airIoStatus[i] =
                (brokenithm_ios_enabled ? ios_air[i] : 0)
                | (brokenithm_udp_enabled ? android_air[i] : 0)
                | (brokenithm_web_enabled ? web_air[i] : 0);
    }
    FileMapping->testBtn =
            (brokenithm_ios_enabled ? ios_test : 0)
            | (brokenithm_udp_enabled ? android_test : 0)
            | (brokenithm_web_enabled ? web_test : 0);
    FileMapping->serviceBtn =
            (brokenithm_ios_enabled ? ios_service : 0)
            | (brokenithm_udp_enabled ? android_service : 0)
            | (brokenithm_web_enabled ? web_service : 0);
}

#ifdef HAVE_IMOBILEDEVICE
static idevice_t device = NULL;
static idevice_connection_t connection = NULL;
static bool idevice_exiting = false;

static void idevice_connection_handler(void *ctx)
{
    char *udid = (char *)ctx;
    idevice_error_t status;
    dprintf("Brokenithm USB: Starting connection handler for device %s\n", udid);

    // Retry connecting to the iOS app — it may not be ready yet
    int max_retries = 30;
    for (int attempt = 1; attempt <= max_retries; attempt++) {
        status = idevice_connect(device, 24864, &connection);
        if (status == IDEVICE_E_SUCCESS) {
            break;
        }
        dprintf("Brokenithm USB: idevice_connect attempt %d/%d failed: %d (Port 24864)\n", attempt, max_retries, status);
        if (attempt == max_retries) {
            dprintf("Brokenithm USB: Giving up after %d attempts. Make sure Brokenithm iOS app is running!\n", max_retries);
            goto cleanup;
        }
        if (!device || idevice_exiting) goto cleanup;
        Sleep(2000);
    }

    dprintf("Brokenithm USB: TCP connection established to port 24864\n");

    char buf[256];
    uint32_t read = 0;
    status = idevice_connection_receive(connection, buf, 4, &read);
    if (status != IDEVICE_E_SUCCESS) {
        dprintf("Brokenithm USB: Failed to receive WELCOME: %d\n", status);
        idevice_disconnect(connection);
        connection = NULL;
        return;
    }

    if (buf[0] != 3 || buf[1] != 'W' || buf[2] != 'E' || buf[3] != 'L') {
        dprintf("Brokenithm USB: Invalid WELCOME header: %02x %c %c %c\n", (uint8_t)buf[0], buf[1], buf[2], buf[3]);
        idevice_disconnect(connection);
        connection = NULL;
        return;
    }

    dprintf("Brokenithm USB: Client WELCOME received, starting data loop\n");

    bool airEnabled = true;

    while (!idevice_exiting) {
        status = idevice_connection_receive_timeout(connection, buf, 1, &read, 5);
        if (status != IDEVICE_E_SUCCESS) {
            if (status == IDEVICE_E_TIMEOUT) continue;
            break;
        }

        uint8_t len = buf[0];
        uint32_t total_read = 0;
        bool recv_failed = false;

        while (total_read < len && !idevice_exiting) {
            uint32_t this_read = 0;
            status = idevice_connection_receive_timeout(connection, buf + total_read, len - total_read, &this_read, 5);
            if (status == IDEVICE_E_TIMEOUT) {
                // If we've started reading a packet but it times out midway, we should probably break or just continue?
                // Let's just retry a few times or continue
                continue;
            }
            if (status != IDEVICE_E_SUCCESS) {
                recv_failed = true;
                break;
            }
            total_read += this_read;
        }

        if (recv_failed) break;

        if (len >= 3+6+32+2 && buf[0] == 'I' && buf[1] == 'N' && buf[2] == 'P') {
            if (FileMapping) {
                // Always copy slider data
                memcpy(ios_slider, buf + 3 + 6, 32);
                // Conditionally copy air data
                if (airEnabled) {
                    memcpy(ios_air, buf + 3, 6);
                }
                // Extract test and service buttons
                ios_test = buf[3 + 6 + 32];
                ios_service = buf[3 + 6 + 32 + 1];
                update_merged_inputs();
            }
        }
        else if (len >= 4 && buf[0] == 'A' && buf[1] == 'I' && buf[2] == 'R') {
            airEnabled = buf[3] != 0;
        }
        else if (len >= 4 && buf[0] == 'F' && buf[1] == 'N' && buf[2] == 'C') {
            if (FileMapping) {
                if (buf[3] == COIN) {
                    FileMapping->coinInsertion = 1;
                } else if (buf[3] == CARD) {
                    FileMapping->cardRead = 1;
                }
            }
        }
        else if (buf[0] == 'C' && buf[1] == 'R' && buf[2] == 'D' && len >= 5) {
            if (FileMapping) {
                FileMapping->remoteCardRead = buf[3];
                FileMapping->remoteCardType = buf[4];
                memcpy(FileMapping->remoteCardId, buf + 5, 10);
                if (len >= 23) {
                    memcpy(FileMapping->remoteCardPmm, buf + 15, 8);
                } else if (buf[4] == 1) { // FeliCa
                    uint8_t generic_pmm[8] = {0x00, 0xf1, 0x00, 0x00, 0x00, 0x01, 0x43, 0x00};
                    memcpy(FileMapping->remoteCardPmm, generic_pmm, 8);
                } else {
                    memset(FileMapping->remoteCardPmm, 0, 8);
                }
                if (FileMapping->remoteCardRead) {
                    dprintf("Brokenithm USB: Received CRD - Read: %d, Type: %d, ID: %02X%02X%02X%02X%02X%02X%02X%02X%02X%02X\n",
                            FileMapping->remoteCardRead, FileMapping->remoteCardType,
                            FileMapping->remoteCardId[0], FileMapping->remoteCardId[1], FileMapping->remoteCardId[2], FileMapping->remoteCardId[3],
                            FileMapping->remoteCardId[4], FileMapping->remoteCardId[5], FileMapping->remoteCardId[6], FileMapping->remoteCardId[7],
                            FileMapping->remoteCardId[8], FileMapping->remoteCardId[9]);
                }
            }
        }
    }
cleanup:
    if (connection) {
        idevice_disconnect(connection);
        connection = NULL;
    }
    if (device) {
        idevice_free(device);
        device = NULL;
    }
    free(udid);
    memset(ios_slider, 0, 32);
    memset(ios_air, 0, 6);
    ios_test = 0;
    ios_service = 0;
    update_merged_inputs();
}

static void idevice_event_callback(const idevice_event_t *event, void *user_data)
{
    if (event->event == IDEVICE_DEVICE_ADD) {
        dprintf("Brokenithm USB: Device added: %s\n", event->udid);
        if (!device) {
            idevice_new(&device, event->udid);
            char *udid_copy = _strdup(event->udid);
            _beginthreadex(NULL, 0, (unsigned int(__stdcall*)(void*))idevice_connection_handler, udid_copy, 0, NULL);
        }
    }
    else if (event->event == IDEVICE_DEVICE_REMOVE) {
        if (device) {
            idevice_free(device);
            device = NULL;
        }
    }
}

static unsigned int __stdcall chuni_io_idevice_thread_proc(void *ctx)
{
    dprintf("Brokenithm USB: idevice thread started, subscribing to events...\n");

    idevice_error_t ret = idevice_event_subscribe(idevice_event_callback, NULL);
    if (ret != IDEVICE_E_SUCCESS) {
        dprintf("Brokenithm USB: idevice_event_subscribe FAILED: %d\n", ret);
        dprintf("Brokenithm USB: Make sure Apple Mobile Device Service / usbmuxd is running!\n");
        return 1;
    }
    dprintf("Brokenithm USB: idevice_event_subscribe OK, waiting for devices...\n");

    // Also enumerate any already-connected devices
    char **dev_list = NULL;
    int dev_count = 0;
    idevice_get_device_list(&dev_list, &dev_count);
    dprintf("Brokenithm USB: Currently connected devices: %d\n", dev_count);
    if (dev_count > 0 && dev_list) {
        for (int i = 0; i < dev_count; i++) {
            dprintf("Brokenithm USB:   Device[%d]: %s\n", i, dev_list[i]);
        }
        idevice_device_list_free(dev_list);
    }

    // Broadcast LED status loop
    uint8_t prevLedRgb[32 * 3] = {0};
    int skipCount = 0;

    uint8_t prevAimeLedRgb[3] = {0};
    int aimeSkipCount = 0;

    while (!idevice_exiting) {
        if (FileMapping && connection) {
            uint8_t ledRgb[32 * 3];
            memcpy(ledRgb, FileMapping->ledRgbData, sizeof(ledRgb));

            bool same = true;
            for (int i = 0; i < sizeof(ledRgb); i++) {
                if (ledRgb[i] != prevLedRgb[i]) {
                    same = false;
                    break;
                }
            }

            uint8_t aimeLedRgb[3];
            memcpy(aimeLedRgb, FileMapping->aimeLedRgbData, sizeof(aimeLedRgb));

            if (!same || ++skipCount > 50) {
                uint32_t sent = 0;
                char head[] = { 99, 'L', 'E', 'D' }; // 96 payload bytes + 3 for 'LED' prefix
                idevice_connection_send(connection, head, 4, &sent);
                idevice_connection_send(connection, (char*)ledRgb, 96, &sent);

                memcpy(prevLedRgb, ledRgb, sizeof(ledRgb));
                skipCount = 0;
            }

            bool aime_same = memcmp(prevAimeLedRgb, aimeLedRgb, 3) == 0;
            if (!aime_same || ++aimeSkipCount > 50) {
                uint32_t sent = 0;
                char head_aime[] = { 6, 'A', 'M', 'D' };
                idevice_connection_send(connection, head_aime, 4, &sent);
                idevice_connection_send(connection, (char*)aimeLedRgb, 3, &sent);

                memcpy(prevAimeLedRgb, aimeLedRgb, sizeof(aimeLedRgb));
                aimeSkipCount = 0;
            }
        }
        Sleep(10);
    }
    return 0;
}
#endif

#pragma pack(push)
#pragma pack(1)
struct AndroidPacketInput {
    uint8_t packetSize;
    uint8_t packetName[3];
    uint32_t packetId;
    uint8_t airIoStatus[6];
    uint8_t sliderIoStatus[32];
    uint8_t testBtn;
    uint8_t serviceBtn;
};

struct PacketInputNoAir {
    uint8_t packetSize;
    uint8_t packetName[3];
    uint32_t packetId;
    uint8_t sliderIoStatus[32];
    uint8_t testBtn;
    uint8_t serviceBtn;
};

struct PacketConnect {
    uint8_t packetSize;
    uint8_t packetName[3];
    uint8_t addrType;
    uint16_t port;
    union {
        struct {
            uint8_t addr[4];
            uint8_t padding[12];
        } addr4;
        uint8_t addr6[16];
    } addr;
};

struct PacketCard {
    uint8_t packetSize;
    uint8_t packetName[3];
    uint8_t remoteCardRead;
    uint8_t remoteCardType;
    uint8_t remoteCardId[10];
    uint8_t remoteCardPmm[8];
};

struct PacketPing {
    uint8_t packetSize;
    uint8_t packetName[3];
    uint64_t remotePingTime;
};
struct PacketFunction {
    uint8_t packetSize;
    uint8_t packetName[3];
    uint8_t funcBtn;
};
#pragma pack(pop)

static unsigned int __stdcall chuni_io_android_thread_proc(void *ctx)
{
    struct sockaddr_in srcaddr = {0};
    struct sockaddr_in client_addr = {0};
    int client_addr_len = sizeof(client_addr);
    uint8_t buffer[96];
    uint8_t prev_led_status[3 * 32] = {0};
    int led_skip_count = 0;
    bool has_client = false;

    (void) ctx;

    brokenithm_udp_socket = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (brokenithm_udp_socket == INVALID_SOCKET) return 1;

    {
        int timeout = 200;
        setsockopt(brokenithm_udp_socket, SOL_SOCKET, SO_SNDTIMEO, (char *)&timeout, sizeof(int));
        setsockopt(brokenithm_udp_socket, SOL_SOCKET, SO_RCVTIMEO, (char *)&timeout, sizeof(int));
    }

    srcaddr.sin_family = AF_INET;
    srcaddr.sin_addr.s_addr = htonl(brokenithm_bind_local_only ? INADDR_LOOPBACK : INADDR_ANY);
    srcaddr.sin_port = htons(brokenithm_udp_port != 0 ? brokenithm_udp_port : 52468);
    if (bind(brokenithm_udp_socket, (struct sockaddr *)&srcaddr, sizeof(srcaddr)) == SOCKET_ERROR) {
        dprintf("Brokenithm UDP: bind failed on port %u: %d\n", brokenithm_udp_port, WSAGetLastError());
        closesocket(brokenithm_udp_socket);
        brokenithm_udp_socket = INVALID_SOCKET;
        return 1;
    }
    dprintf("Brokenithm UDP: server listening on port %u\n", brokenithm_udp_port);

    while (!brokenithm_udp_stop_flag) {
        client_addr_len = sizeof(client_addr);
        int recv_len = recvfrom(
                brokenithm_udp_socket,
                (char *) buffer,
                sizeof(buffer),
                0,
                (struct sockaddr*)&client_addr,
                &client_addr_len);

        if (recv_len > 0) {
            size_t packet_len = (size_t) buffer[0] + 1;

            if (packet_len <= sizeof(buffer) && (size_t) recv_len >= packet_len) {
            if (!has_client) {
                char remote_ip[INET_ADDRSTRLEN];
                inet_ntop(AF_INET, &client_addr.sin_addr, remote_ip, INET_ADDRSTRLEN);
                dprintf("Brokenithm UDP: New client connected: %s\n", remote_ip);
                has_client = true;
            }

            if (packet_len >= sizeof(struct AndroidPacketInput) && memcmp(buffer + 1, "INP", 3) == 0) {
                const struct AndroidPacketInput *pkt = (struct AndroidPacketInput *)buffer;
                if (FileMapping && brokenithm_udp_enabled) {
                    memcpy(android_air, pkt->airIoStatus, 6);
                    memcpy(android_slider, pkt->sliderIoStatus, 32);
                    android_test = pkt->testBtn;
                    android_service = pkt->serviceBtn;
                    update_merged_inputs();
                }
            } else if (packet_len >= sizeof(struct PacketInputNoAir) && memcmp(buffer + 1, "IPT", 3) == 0) {
                const struct PacketInputNoAir *pkt = (struct PacketInputNoAir *)buffer;
                if (FileMapping && brokenithm_udp_enabled) {
                    memcpy(android_slider, pkt->sliderIoStatus, 32);
                    android_test = pkt->testBtn;
                    android_service = pkt->serviceBtn;
                    update_merged_inputs();
                }
            } else if (packet_len >= sizeof(struct PacketFunction) && memcmp(buffer + 1, "FNC", 3) == 0) {
                const struct PacketFunction *pkt = (struct PacketFunction *)buffer;
                if (FileMapping && brokenithm_udp_enabled) {
                    if (pkt->funcBtn == 1) { // COIN
                        FileMapping->coinInsertion = 1;
                    } else if (pkt->funcBtn == 2) { // CARD
                        FileMapping->cardRead = 1;
                    }
                }
            } else if (packet_len >= sizeof(struct PacketConnect) && memcmp(buffer + 1, "CON", 3) == 0) {
                // Handled implicitly by saving client_addr from recvfrom
            } else if (packet_len >= 4 && memcmp(buffer + 1, "DIS", 3) == 0) {
                has_client = false;
                memset(android_slider, 0, 32);
                memset(android_air, 0, 6);
                android_test = 0;
                android_service = 0;
                update_merged_inputs();
            } else if (packet_len >= sizeof(struct PacketPing) && memcmp(buffer + 1, "PIN", 3) == 0) {
                char response[13];
                memcpy(response, buffer, 12);
                response[2] = 'O'; // "PON"
                sendto(
                        brokenithm_udp_socket,
                        response,
                        13,
                        0,
                        (struct sockaddr*)&client_addr,
                        client_addr_len);
            } else if (memcmp(buffer + 1, "CRD", 3) == 0 && packet_len >= 6) {
                const struct PacketCard *pkt = (struct PacketCard *)buffer;
                if (pkt->remoteCardRead) {
                    dprintf("Brokenithm: Received CRD - Read: %d, Type: %d, ID: %02X%02X%02X%02X%02X%02X%02X%02X%02X%02X\n",
                            pkt->remoteCardRead, pkt->remoteCardType,
                            pkt->remoteCardId[0], pkt->remoteCardId[1], pkt->remoteCardId[2], pkt->remoteCardId[3],
                            pkt->remoteCardId[4], pkt->remoteCardId[5], pkt->remoteCardId[6], pkt->remoteCardId[7],
                            pkt->remoteCardId[8], pkt->remoteCardId[9]);
                }
                if (FileMapping && brokenithm_udp_enabled) {
                    FileMapping->remoteCardRead = pkt->remoteCardRead;
                    FileMapping->remoteCardType = pkt->remoteCardType;
                    memcpy(FileMapping->remoteCardId, pkt->remoteCardId, 10);
                    if (packet_len >= 24) {
                        memcpy(FileMapping->remoteCardPmm, pkt->remoteCardPmm, 8);
                    } else if (pkt->remoteCardType == 1) { // FeliCa
                        uint8_t generic_pmm[8] = {0x00, 0xf1, 0x00, 0x00, 0x00, 0x01, 0x43, 0x00};
                        memcpy(FileMapping->remoteCardPmm, generic_pmm, 8);
                    } else {
                        memset(FileMapping->remoteCardPmm, 0, 8);
                    }
                }
            }
            }
        }

        if (has_client && FileMapping && brokenithm_udp_enabled) {
            bool same = memcmp(prev_led_status, FileMapping->ledRgbData, 3 * 32) == 0;
            if (!same || ++led_skip_count > 50) {
                char send_buffer[4 + (3 * 32)];
                send_buffer[0] = 99; // 3 bytes 'LED' + 96 bytes RGB
                send_buffer[1] = 'L';
                send_buffer[2] = 'E';
                send_buffer[3] = 'D';
                memcpy(send_buffer + 4, FileMapping->ledRgbData, 3 * 32);
                sendto(
                        brokenithm_udp_socket,
                        send_buffer,
                        100,
                        0,
                        (struct sockaddr*)&client_addr,
                        client_addr_len);

                memcpy(prev_led_status, FileMapping->ledRgbData, sizeof(prev_led_status));
                led_skip_count = 0;
            }
        } else {
            Sleep(10);
        }
    }

    if (brokenithm_udp_socket != INVALID_SOCKET) {
        closesocket(brokenithm_udp_socket);
        brokenithm_udp_socket = INVALID_SOCKET;
    }

    return 0;
}
